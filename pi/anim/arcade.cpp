#include "arcade.h"
#include "gameaxes.h"
#include "textfont.h"
#include "pad.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace cube {

namespace {

inline float sclamp(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }

// Steine in der 4x4-Box (x nach rechts, y nach unten), Drehung 0
const int8_t kBase[7][4][2] = {
    {{0, 1}, {1, 1}, {2, 1}, {3, 1}},   // I
    {{1, 0}, {2, 0}, {1, 1}, {2, 1}},   // O
    {{1, 0}, {0, 1}, {1, 1}, {2, 1}},   // T
    {{1, 0}, {2, 0}, {0, 1}, {1, 1}},   // S
    {{0, 0}, {1, 0}, {1, 1}, {2, 1}},   // Z
    {{0, 0}, {0, 1}, {1, 1}, {2, 1}},   // J
    {{2, 0}, {0, 1}, {1, 1}, {2, 1}},   // L
};
struct Shapes {
  int8_t s[7][4][4][2];
  Shapes() {
    for (int t = 0; t < 7; t++)
      for (int c = 0; c < 4; c++) { s[t][0][c][0] = kBase[t][c][0]; s[t][0][c][1] = kBase[t][c][1]; }
    for (int t = 0; t < 7; t++)
      for (int r = 1; r < 4; r++)
        for (int c = 0; c < 4; c++) {
          const int x = s[t][r - 1][c][0], y = s[t][r - 1][c][1];
          s[t][r][c][0] = (int8_t)(3 - y);   // eine Vierteldrehung im Uhrzeigersinn in der 4x4-Box
          s[t][r][c][1] = (int8_t)x;
        }
  }
};
const Shapes &shapes() {
  static const Shapes s;
  return s;
}

const uint8_t kPieceRgb[7][3] = {{0, 215, 230}, {240, 215, 0}, {185, 50, 220}, {60, 215, 60}, {230, 40, 40}, {50, 85, 240}, {250, 140, 20}};

}  // namespace

// ------------------------------------------------------------------ Tetris

const int8_t (*Tetris::shape(int type, int rot))[2] { return shapes().s[type][rot & 3]; }

bool Tetris::fits(const uint8_t b[kRows][kCols], int type, int rot, int px, int py) {
  const int8_t(*s)[2] = shape(type, rot);
  for (int c = 0; c < 4; c++) {
    const int x = px + s[c][0], y = py + s[c][1];
    if (x < 0 || x >= kCols || y >= kRows) return false;
    if (y >= 0 && b[y][x]) return false;
  }
  return true;
}

Tetris::Tetris(const CubeLayout &layout, uint32_t seed) {
  make_panel_maps(layout, pm_);
  for (int i = 0; i < 6; i++) {
    g_[i].rng = seed * 2654435761U + 1013U * (i + 1);
    if (!g_[i].rng) g_[i].rng = 1;
    g_[i].tick = 0.01f * i;
  }
}

void Tetris::spawn(Game &g) {
  if (g.bag_i >= 7) {
    for (int i = 0; i < 7; i++) g.bag[i] = i;
    for (int i = 6; i > 0; i--) std::swap(g.bag[i], g.bag[rb(g) % (uint32_t)(i + 1)]);
    g.bag_i = 0;
  }
  g.type = g.bag[g.bag_i++];
  g.rot = 0;
  g.px = 3;
  int miny = 3;
  const int8_t(*s)[2] = shape(g.type, 0);
  for (int c = 0; c < 4; c++) miny = std::min<int>(miny, s[c][1]);
  g.py = -miny;
  g.pieces++;
  if (!fits(g.b, g.type, g.rot, g.px, g.py)) { g.state = 2; g.state_t = 0; g.active = false; return; }
  g.active = true;
  choose(g);
}

// Computerspieler: alle Drehungen und Spalten bewerten (Hoehe, Zeilen, Luecken, Unebenheit), gelegentlich der zweitbeste Zug
void Tetris::choose(Game &g) {
  struct Cand { float score; int rot, px; };
  Cand best[2] = {{-1e9f, 0, 3}, {-1e9f, 0, 3}};
  for (int rot = 0; rot < 4; rot++) {
    const int8_t(*s)[2] = shape(g.type, rot);
    int minx = 3, maxx = 0, miny = 3;
    for (int c = 0; c < 4; c++) { minx = std::min<int>(minx, s[c][0]); maxx = std::max<int>(maxx, s[c][0]); miny = std::min<int>(miny, s[c][1]); }
    for (int px = -minx; px + maxx < kCols; px++) {
      int py = -miny;
      if (!fits(g.b, g.type, rot, px, py)) continue;
      while (fits(g.b, g.type, rot, px, py + 1)) py++;
      uint8_t t[kRows][kCols];
      std::memcpy(t, g.b, sizeof t);
      bool over = false;
      for (int c = 0; c < 4; c++) {
        const int x = px + s[c][0], y = py + s[c][1];
        if (y < 0) over = true; else t[y][x] = 1;
      }
      int lines = 0;
      for (int y = 0; y < kRows; y++) {
        bool full = true;
        for (int x = 0; x < kCols; x++) if (!t[y][x]) { full = false; break; }
        if (full) lines++;
      }
      int agg = 0, holes = 0, bump = 0, prev = -1;
      for (int x = 0; x < kCols; x++) {
        int h = 0;
        bool seen = false;
        for (int y = 0; y < kRows; y++) {
          if (t[y][x]) { if (!seen) { h = kRows - y; seen = true; } }
          else if (seen) holes++;
        }
        agg += h;
        if (prev >= 0) bump += std::abs(h - prev);
        prev = h;
      }
      float sc = -0.51f * agg + 0.76f * lines - 0.36f * holes - 0.18f * bump;
      if (over) sc -= 50;
      if (sc > best[0].score) { best[1] = best[0]; best[0] = {sc, rot, px}; }
      else if (sc > best[1].score) best[1] = {sc, rot, px};
    }
  }
  const bool mistake = (rb(g) % 100) < 12 && best[1].score > -1e8f;
  const Cand &c = mistake ? best[1] : best[0];
  g.tgt_rot = c.rot;
  g.tgt_px = c.px;
}

void Tetris::lock(Game &g) {
  const int8_t(*s)[2] = shape(g.type, g.rot);
  bool above = false;
  for (int c = 0; c < 4; c++) {
    const int x = g.px + s[c][0], y = g.py + s[c][1];
    if (y < 0) above = true; else g.b[y][x] = (uint8_t)(g.type + 1);
  }
  g.active = false;
  if (above) { g.state = 2; g.state_t = 0; return; }
  g.full = 0;
  for (int y = 0; y < kRows; y++) {
    bool full = true;
    for (int x = 0; x < kCols; x++) if (!g.b[y][x]) { full = false; break; }
    if (full) g.full |= (1u << y);
  }
  if (g.full) { g.state = 1; g.state_t = 0; }
}

void Tetris::step(Game &g) {
  if (!g.active) { spawn(g); if (g.state != 0 || !g.active) return; }
  // eine Anpassung (drehen oder verschieben) je Takt, dazu faellt der Stein eine Zeile
  if (g.rot != g.tgt_rot) {
    const int nr = (g.rot + 1) & 3;
    if (fits(g.b, g.type, nr, g.px, g.py)) g.rot = nr;
  } else if (g.px != g.tgt_px) {
    const int nx = g.px + (g.tgt_px > g.px ? 1 : -1);
    if (fits(g.b, g.type, g.rot, nx, g.py)) g.px = nx;
  }
  if (fits(g.b, g.type, g.rot, g.px, g.py + 1)) g.py++;
  else lock(g);
}

namespace {
// Ziffern 3 x 5, Zeile oben zuerst, Bit 2 = links
const uint8_t kDigit[10][5] = {{7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7}, {7, 1, 7, 1, 7}, {5, 5, 7, 1, 1},
                               {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 1, 1, 1}, {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7}};
// Deckung der Ziffer d am Punkt (x, y) relativ zu ihrer Mitte, Punktgroesse s
bool digit_on(int d, float x, float y, float s) {
  const float fx = x / s + 1.5f, fy = y / s + 2.5f;
  if (fx < 0 || fx >= 3 || fy < 0 || fy >= 5) return false;
  return (kDigit[d][(int)fy] >> (2 - (int)fx)) & 1;
}
// Grossbuchstaben fuer die Beschriftung (3 x 5, wie die Ziffern)
bool letter_on(char ch, float x, float y, float s) {
  static const uint8_t L[5] = {4, 4, 4, 4, 7}, V[5] = {5, 5, 5, 5, 2}, S[5] = {7, 4, 7, 1, 7}, C[5] = {7, 4, 4, 4, 7};
  const uint8_t *g = ch == 'L' ? L : (ch == 'V' ? V : (ch == 'S' ? S : C));
  const float fx = x / s + 1.5f, fy = y / s + 2.5f;
  if (fx < 0 || fx >= 3 || fy < 0 || fy >= 5) return false;
  return (g[(int)fy] >> (2 - (int)fx)) & 1;
}
// Zahl linksbuendig ab x0, vertikal um yc; Ziffernabstand 4 * s
bool number_on(int v, float x, float y, float x0, float yc, float s) {
  if (v < 0) v = 0;
  if (v > 999999) v = 999999;
  int d[7], n = 0;
  do { d[n++] = v % 10; v /= 10; } while (v && n < 7);
  const float pitch = 4.0f * s;
  const float k = (x - x0) / pitch;
  if (k < 0 || k >= n) return false;
  const int i = (int)k;   // von links
  return digit_on(d[n - 1 - i], x - (x0 + (i + 0.5f) * pitch), y - yc, s);
}
}  // namespace

// Spielerflaeche: Steuerkreuz schiebt (gehalten wiederholt es), unten laesst schneller fallen, Haupttaste oder oben dreht, Zweittaste laesst fallen.
// Die Fallgeschwindigkeit steigt mit den geloeschten Zeilen.
void Tetris::human_step(Game &g, float dt) {
  if (!g.active) {
    spawn(g);
    if (g.state != 0 || !g.active) return;
    grav_ = 0;
  }
  auto move = [&](int dx) { if (fits(g.b, g.type, g.rot, g.px + dx, g.py)) g.px += dx; };
  const uint32_t pr = in_.pad_press, held = in_.pad_held;
  if (pr & kPadLeft) { move(-1); das_dir_ = -1; das_ = 0; }
  else if (pr & kPadRight) { move(1); das_dir_ = 1; das_ = 0; }
  else {
    const int dir = (held & kPadLeft) ? -1 : ((held & kPadRight) ? 1 : 0);
    if (dir != das_dir_) { das_dir_ = dir; das_ = 0; }
    else if (dir) {
      das_ += dt;
      if (das_ >= 0.17f) { move(dir); das_ -= 0.06f; }
    }
  }
  if (pr & (kPadMain | kPadUp)) {
    const int nr = (g.rot + 1) & 3;
    for (int k : {0, -1, 1, -2, 2})
      if (fits(g.b, g.type, nr, g.px + k, g.py)) { g.rot = nr; g.px += k; break; }
  }
  if (pr & kPadSide) {   // sofort fallen lassen: 2 Punkte je Zeile
    while (fits(g.b, g.type, g.rot, g.px, g.py + 1)) { g.py++; g.score += 2; }
    lock(g);
    return;
  }
  const bool soft = (held & kPadDown) != 0;
  const float interval = soft ? 0.04f : std::max(0.07f, 0.55f - 0.045f * (float)(level(g) - 1));
  grav_ += dt;
  int guard = 0;
  while (grav_ >= interval && guard++ < 6 && g.state == 0 && g.active) {
    grav_ -= interval;
    if (fits(g.b, g.type, g.rot, g.px, g.py + 1)) { g.py++; if (soft) g.score++; }   // schneller fallen: 1 Punkt je Zeile
    else { lock(g); break; }
  }
}

void Tetris::update(uint32_t dt_ms) {
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  t_ += dt;
  // Spielerflaeche waehlen (L/R) und nach dem Abziehen des Controllers dem Computerspieler zurueckgeben
  if (in_.pad_on) {
    int d = 0;
    if (in_.pad_press & kPadR) d = 2;   // Spielflaechen sind 0, 2, 4
    if (in_.pad_press & kPadL) d = 4;
    if (d) {
      Game &old = g_[human_];
      if (old.active && old.state == 0) choose(old);
      human_ = (human_ + d) % 6;
      grav_ = das_ = 0;
      das_dir_ = 0;
    }
  } else if (hum_prev_) {
    Game &old = g_[human_];
    if (old.active && old.state == 0) choose(old);
  }
  hum_prev_ = in_.pad_on;
  for (int fc = 0; fc < 6; fc += 2) {
    Game &g = g_[fc];
    const bool human = in_.pad_on && fc == human_;
    if (g.state == 0) {
      if (human) { human_step(g, dt); continue; }
      g.tick += dt;
      int guard = 0;
      const float tk = std::max(0.025f, kTick * (1.0f - 0.07f * (float)(level(g) - 1)));   // Computerspieler wird mit dem Level schneller
      while (g.tick >= tk && guard++ < 4 && g.state == 0) { g.tick -= tk; step(g); }
    } else if (g.state == 1) {
      g.state_t += dt;
      if (g.state_t >= kFlashS) {
        int dst = kRows - 1, n = 0;
        for (int y = kRows - 1; y >= 0; y--) {
          if (g.full & (1u << y)) { n++; continue; }
          if (dst != y) std::memcpy(g.b[dst], g.b[y], kCols);
          dst--;
        }
        for (int y = dst; y >= 0; y--) std::memset(g.b[y], 0, kCols);
        g.score += points_for(n, level(g));
        g.lines += n;
        g.game_lines += n;
        g.full = 0;
        g.state = 0;
        g.tick = 0;
      }
    } else {
      g.state_t += dt;
      if (g.state_t >= kOverS) {
        std::memset(g.b, 0, sizeof g.b);
        g.score = g.game_lines = 0;
        g.games++;
        g.state = 0;
        g.active = false;
        g.tick = 0;
      }
    }
  }
}

void Tetris::render(Frame &f) {
  uint8_t *out = f.raw();
  const int blink = ((int)(t_ * 14.0f)) & 1;
  for (int fc = 0; fc < 6; fc++) {
    const bool info = fc & 1;                   // ungerade Flaechen zeigen Level und Punkte des Spiels links daneben
    const Game &g = g_[info ? fc - 1 : fc];
    // Spielfeld mit fallendem Stein zusammensetzen
    uint8_t grid[kRows][kCols];
    std::memcpy(grid, g.b, sizeof grid);
    if (!info && g.active && g.state == 0) {
      const int8_t(*s)[2] = shape(g.type, g.rot);
      for (int c = 0; c < 4; c++) {
        const int x = g.px + s[c][0], y = g.py + s[c][1];
        if (x >= 0 && x < kCols && y >= 0 && y < kRows) grid[y][x] = (uint8_t)(g.type + 1);
      }
    }
    const PanelMap &m = pm_[fc];
    const float ox = ff_.ox[fc], ax = ff_.ax[fc], bx = ff_.bx[fc], oy = ff_.oy[fc], ay = ff_.ay[fc], by = ff_.by[fc];
    const float hw = kCols * kCell * 0.5f, hh = kRows * kCell * 0.5f;    // Halbbreite/-hoehe des Feldes in Pixeln
    const int lv = level(g), sc = g.score;
    const bool mine = in_.pad_on && (info ? fc - 1 : fc) == human_;
    float gx[2], gy[2];
    game_axes(ff_, fc, gx, gy);   // Spielfeld an den Panelachsen ausgerichtet (um 45 Grad gedreht): fuellt das 64 x 64 Panel
    SKIN_FACE_LOOP(m, {
      const float X = ox + ax * u + bx * v, Y = oy + ay * u + by * v;
      const float XG = X * gx[0] + Y * gx[1], YG = X * gy[0] + Y * gy[1];
      int r = 3 + (int)((Y + 45.0f) * 0.05f), gg = 4 + (int)((Y + 45.0f) * 0.07f), b = 10 + (int)((Y + 45.0f) * 0.12f);
      if (info) {
        if (font::text_on("LEVEL", X, Y + 19.0f, 1.3f)) { r = 120; gg = 135; b = 175; }
        if (font::number_on(lv, X, Y + 8.0f, 2.6f)) { r = 110; gg = 225; b = 255; }
        if (font::text_on("SCORE", X, Y - 5.0f, 1.3f)) { r = 120; gg = 135; b = 175; }
        if (font::number_on(sc, X, Y - 16.0f, sc > 99999 ? 1.6f : 2.0f)) { r = 255; gg = 205; b = 90; }
        if (mine && std::fabs(X) + std::fabs(Y) > 41.0f && std::fabs(X) + std::fabs(Y) < 44.0f) { r = 255; gg = 190; b = 60; }
        p[0] = clamp8i(r); p[1] = clamp8i(gg); p[2] = clamp8i(b);
        continue;
      }
      const float fx = XG + hw, fy = YG + hh;
      if (fx >= 0 && fx < kCols * kCell && fy >= 0 && fy < kRows * kCell) {
        const int cx = (int)(fx / kCell), cy = (int)(fy / kCell);
        const float lx = fx - cx * kCell, ly = fy - cy * kCell;
        const uint8_t cell = grid[cy][cx];
        if (cell == 0) {
          r = 6; gg = 8; b = 18;
          if (lx < 0.5f || ly < 0.5f) { r = 11; gg = 15; b = 30; }
        } else {
          const uint8_t *c = kPieceRgb[cell - 1];
          r = c[0]; gg = c[1]; b = c[2];
          if (g.state == 1 && (g.full & (1u << cy))) { if (blink) { r = gg = b = 255; } else { r >>= 2; gg >>= 2; b >>= 2; } }
          else if (g.state == 2) { r = std::min(255, r * 5 / 4); gg = gg * 2 / 5; b = b * 2 / 5; if (blink) { r >>= 1; } }
          else if (lx < 0.8f || ly < 0.8f) { r = std::min(255, r * 5 / 4 + 30); gg = std::min(255, gg * 5 / 4 + 30); b = std::min(255, b * 5 / 4 + 30); }
          else if (lx >= kCell - 0.6f || ly >= kCell - 0.6f) { r = r * 7 / 10; gg = gg * 7 / 10; b = b * 7 / 10; }
        }
      } else if (fx > -0.9f && fx < kCols * kCell + 0.9f && fy > -0.9f && fy < kRows * kCell + 0.9f) {
        r = 85; gg = 95; b = 130;   // Rahmen
        if (mine) { r = 255; gg = 190; b = 60; }   // Spielerflaeche: goldener Rahmen
      }
      p[0] = clamp8i(r); p[1] = clamp8i(gg); p[2] = clamp8i(b);
    });
  }
}

// ------------------------------------------------------------------ Pong


Pong::Pong(const CubeLayout &layout, uint32_t seed) {
  make_panel_maps(layout, pm_);
  for (int i = 0; i < 6; i++) {
    Game &g = g_[i];
    g.rng = seed * 2654435761U + 2087U * (i + 1);
    if (!g.rng) g.rng = 1;
    g.serve_dir = (i & 1) ? 1 : -1;
    g.serve_t = 0.5f + 0.15f * i;
  }
}

void Pong::serve(Game &g) {
  g.bx = 0;
  g.by = (rf(g) - 0.5f) * 14.0f;
  const float ang = (rf(g) - 0.5f) * 1.1f;
  const float sp = 30.0f;
  g.vx = g.serve_dir * sp * std::cos(ang);
  g.vy = sp * std::sin(ang);
  g.skill_l = 0.30f + 0.6f * rf(g);
  g.skill_r = 0.30f + 0.6f * rf(g);
  g.off_l = (rf(g) - 0.5f) * 2.0f * 12.0f * (1.0f - g.skill_l);
  g.off_r = (rf(g) - 0.5f) * 2.0f * 12.0f * (1.0f - g.skill_r);
}

void Pong::step(Game &g, float dt, bool human) {
  // Schlaeger folgen dem Ball (mit Fehlern, abhaengig von Koennen und Reaktionszeit)
  auto move = [&](float &p, float skill, float off, bool toward) {
    const float target = toward ? g.by + off : g.by * 0.25f;
    const float maxv = 8.0f + 24.0f * skill;
    const float d = sclamp(target - p, -maxv * dt, maxv * dt);
    p = sclamp(p + d, -kHalfH + kPadHalf - 1.0f, kHalfH - kPadHalf + 1.0f);
  };
  move(g.pl, g.skill_l, g.off_l, g.serve_t <= 0 && g.vx < 0);
  if (human) {   // Spieler: rechter Schlaeger mit oben/unten (auch schraeg)
    g.pr = sclamp(g.pr + (float)in_.pad_dy * 46.0f * dt, -kHalfH + kPadHalf - 1.0f, kHalfH - kPadHalf + 1.0f);
  } else {
    move(g.pr, g.skill_r, g.off_r, g.serve_t <= 0 && g.vx > 0);
  }
  if (g.serve_t > 0) {
    g.serve_t -= dt;
    if (g.serve_t <= 0) serve(g);
    return;
  }
  g.bx += g.vx * dt;
  g.by += g.vy * dt;
  if (g.by > kHalfH) { g.by = kHalfH; g.vy = -std::fabs(g.vy); }
  if (g.by < -kHalfH) { g.by = -kHalfH; g.vy = std::fabs(g.vy); }
  const float face_x = kPadX - 2.2f;   // Vorderkante des Schlaegers minus halbe Ballbreite
  if (g.vx > 0 && g.bx >= face_x && g.bx < kPadX + 1.0f && std::fabs(g.by - g.pr) <= kPadHalf + 1.0f) {
    g.bx = face_x;
    g.vx = -std::min(62.0f, std::fabs(g.vx) * 1.05f);
    g.vy = sclamp(g.vy + (g.by - g.pr) * 3.2f, -38.0f, 38.0f);
    g.hits++;
    g.off_l = (rf(g) - 0.5f) * 2.0f * 12.0f * (1.0f - g.skill_l);
  } else if (g.vx < 0 && g.bx <= -face_x && g.bx > -kPadX - 1.0f && std::fabs(g.by - g.pl) <= kPadHalf + 1.0f) {
    g.bx = -face_x;
    g.vx = std::min(62.0f, std::fabs(g.vx) * 1.05f);
    g.vy = sclamp(g.vy + (g.by - g.pl) * 3.2f, -38.0f, 38.0f);
    g.hits++;
    g.off_r = (rf(g) - 0.5f) * 2.0f * 12.0f * (1.0f - g.skill_r);
  }
  if (g.bx > kHalfW || g.bx < -kHalfW) {
    if (g.bx > 0) g.sl++; else g.sr++;
    g.points++;
    g.serve_dir = g.bx > 0 ? 1 : -1;   // Aufschlag zum Verlierer
    if (g.sl >= 9 || g.sr >= 9) g.sl = g.sr = 0;
    g.serve_t = 0.9f;
    g.bx = 0; g.by = 0; g.vx = g.vy = 0;
  }
}

void Pong::update(uint32_t dt_ms) {
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  const int n = std::max(1, (int)(dt / 0.01f));
  if (in_.pad_on) {   // Spielerflaeche waehlen (L/R)
    if (in_.pad_press & kPadR) human_ = (human_ + 1) % 6;
    if (in_.pad_press & kPadL) human_ = (human_ + 5) % 6;
  }
  for (int fc = 0; fc < 6; fc++)
    for (int i = 0; i < n; i++) step(g_[fc], dt / n, in_.pad_on && fc == human_);
}

void Pong::render(Frame &f) {
  uint8_t *out = f.raw();
  for (int fc = 0; fc < 6; fc++) {
    const Game &g = g_[fc];
    const PanelMap &m = pm_[fc];
    const float ox = ff_.ox[fc], ax = ff_.ax[fc], bx = ff_.bx[fc], oy = ff_.oy[fc], ay = ff_.ay[fc], by = ff_.by[fc];
    const bool live = g.serve_t <= 0;
    SKIN_FACE_LOOP(m, {
      const float X = ox + ax * u + bx * v, Y = oy + ay * u + by * v;
      int r = 3 + (int)((Y + 45.0f) * 0.04f), gg = 5 + (int)((Y + 45.0f) * 0.06f), b = 12 + (int)((Y + 45.0f) * 0.10f);
      const float aX = std::fabs(X), aY = std::fabs(Y);
      // Spielfeldrand oben und unten, Mittellinie gestrichelt
      if (aX < kHalfW + 1.0f && aY > kHalfH + 1.6f && aY < kHalfH + 2.8f) { r = 60; gg = 72; b = 110; }
      if (aX < 0.9f && aY < kHalfH + 1.0f && (((int)std::floor((Y + 20.0f) / 2.0f)) & 1) == 0) { r = 45; gg = 55; b = 85; }
      // Stand
      const float dy = Y + 11.5f;
      if (dy > -4.0f && dy < 4.0f) {
        if (digit_on(std::min(9, g.sl), X + 9.5f, dy, 1.4f)) { r = 150; gg = 190; b = 255; }
        if (digit_on(std::min(9, g.sr), X - 9.5f, dy, 1.4f)) { r = 255; gg = 190; b = 150; }
      }
      // Schlaeger
      if (aX > kPadX - 1.2f && aX < kPadX + 1.2f) {
        const float pc = X < 0 ? g.pl : g.pr;
        if (std::fabs(Y - pc) < kPadHalf) { r = 225; gg = 232; b = 255; if (X > 0 && in_.pad_on && fc == human_) { r = 255; gg = 195; b = 50; } }   // Schlaeger des Spielers: gold
      }
      // Ball mit weichem Schein
      if (live || ((int)(g.serve_t * 6.0f) & 1)) {
        const float dx = X - g.bx, dyb = Y - g.by;
        const float d2 = dx * dx + dyb * dyb;
        if (std::fabs(dx) < 1.3f && std::fabs(dyb) < 1.3f) { r = 255; gg = 240; b = 130; }
        else if (d2 < 20.0f) { const float k = (20.0f - d2) * 0.012f; r += (int)(160 * k); gg += (int)(140 * k); b += (int)(40 * k); }
      }
      p[0] = clamp8i(r); p[1] = clamp8i(gg); p[2] = clamp8i(b);
    });
  }
}

}  // namespace cube
