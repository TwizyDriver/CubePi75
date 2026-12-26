#include "pacman.h"
#include "gameaxes.h"
#include "pad.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace cube {

const char *const Pacman::kMaze[Pacman::kH] = {
    "###################",
    "#........#........#",
    "#o##.###.#.###.##o#",
    "#.................#",
    "#.##.#.#####.#.##.#",
    "#....#...#...#....#",
    "####.###.#.###.####",
    "####.#.......#.####",
    "####.#.##-##.#.####",
    "    ...#   #...    ",
    "####.#.#####.#.####",
    "####.#.......#.####",
    "####.###.#.###.####",
    "#........#........#",
    "#o##.###.#.###.##o#",
    "#..#.....P.....#..#",
    "##.#.#.#####.#.#.##",
    "#....#...#...#....#",
    "#.######.#.######.#",
    "#.................#",
    "###################",
};

namespace {

const int kDX[4] = {1, 0, -1, 0}, kDY[4] = {0, 1, 0, -1};
constexpr int kTunnelRow = 9;
constexpr float kPi = 3.14159265f;

const uint8_t kGhostRgb[4][3] = {{255, 0, 0}, {255, 184, 255}, {0, 255, 255}, {255, 184, 82}};   // Blinky, Pinky, Inky, Clyde
const int kFruitPts[8] = {100, 300, 500, 700, 1000, 2000, 3000, 5000};

// Schrift 3 x 5 (Zeile oben zuerst, Bit 2 = links)
const uint8_t kDigit[10][5] = {{7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7}, {7, 1, 7, 1, 7}, {5, 5, 7, 1, 1},
                               {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 1, 1, 1}, {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7}};
const uint8_t *glyph(char c) {
  static const uint8_t R[5] = {6, 5, 6, 5, 5}, E[5] = {7, 4, 6, 4, 7}, A[5] = {2, 5, 7, 5, 5}, D[5] = {6, 5, 5, 5, 6}, Y[5] = {5, 5, 2, 2, 2},
                       X[5] = {2, 2, 2, 0, 2}, G[5] = {3, 4, 5, 5, 3}, M[5] = {5, 7, 7, 5, 5}, O[5] = {2, 5, 5, 5, 2}, V[5] = {5, 5, 5, 5, 2},
                       B[5] = {0, 0, 0, 0, 0};
  switch (c) {
    case 'R': return R; case 'E': return E; case 'A': return A; case 'D': return D; case 'Y': return Y; case '!': return X;
    case 'G': return G; case 'M': return M; case 'O': return O; case 'V': return V;
    default:
      if (c >= '0' && c <= '9') return kDigit[c - '0'];
      return B;
  }
}
// Zeichenkette, Mitte bei (0,0), Zeichenabstand 4 * s; Deckung am Punkt (x, y)
bool text_on(const char *t, float x, float y, float s) {
  const int n = (int)std::strlen(t);
  const float pitch = 4.0f * s, w = n * pitch - s;
  const float fx = (x + w * 0.5f) / pitch, fy = y / s + 2.5f;
  if (fx < 0 || fx >= n || fy < 0 || fy >= 5) return false;
  const int i = (int)fx;
  const float cx = (fx - i) * pitch / s;   // 0..4 innerhalb der Zelle (3 Spalten + 1 Luecke)
  if (cx >= 3.0f) return false;
  return (glyph(t[i])[(int)fy] >> (2 - (int)cx)) & 1;
}

inline float wrap_pi(float a) {
  while (a > kPi) a -= 2 * kPi;
  while (a < -kPi) a += 2 * kPi;
  return a;
}

}  // namespace

// Randkachel: Wand mit mindestens einem Nachbarn (auch schraeg), der keine Wand ist
static bool rim(int x, int y) {
  if (!Pacman::wall(x, y)) return false;
  for (int dy = -1; dy <= 1; dy++)
    for (int dx = -1; dx <= 1; dx++)
      if ((dx || dy) && x + dx >= 0 && x + dx < Pacman::kW && y + dy >= 0 && y + dy < Pacman::kH && !Pacman::wall(x + dx, y + dy)) return true;
  return false;
}

// ------------------------------------------------------------------ Hilfen

bool Pacman::wall(int x, int y) {
  if (y == kTunnelRow && (x < 0 || x >= kW)) return false;   // Tunnel: hinten kommt man vorne wieder heraus
  if (x < 0 || x >= kW || y < 0 || y >= kH) return true;
  return kMaze[y][x] == '#';
}

bool Pacman::open_tile(int x, int y, bool door_ok) {
  if (y == kTunnelRow) x = (x % kW + kW) % kW;
  if (wall(x, y)) return false;
  if (door(x, y)) return door_ok;
  return true;
}

void Pacman::step_dir(int dir, int &x, int &y) {
  x += kDX[dir];
  y += kDY[dir];
  if (y == kTunnelRow) x = (x % kW + kW) % kW;
}

void Pacman::bfs(int sx, int sy, bool door_ok, Dist &out) {
  for (int y = 0; y < kH; y++)
    for (int x = 0; x < kW; x++) out.d[y][x] = 9999;
  int qx[kW * kH], qy[kW * kH], h = 0, t = 0;
  if (!open_tile(sx, sy, true)) return;
  out.d[sy][sx] = 0;
  qx[t] = sx; qy[t++] = sy;
  while (h < t) {
    const int x = qx[h], y = qy[h++];
    for (int d = 0; d < 4; d++) {
      int nx = x, ny = y;
      step_dir(d, nx, ny);
      if (!open_tile(nx, ny, door_ok) || out.d[ny][nx] != 9999) continue;
      out.d[ny][nx] = (int16_t)(out.d[y][x] + 1);
      qx[t] = nx; qy[t++] = ny;
    }
  }
}

float Pacman::speed_scale() const { return std::min(1.3f, 1.0f + 0.04f * (float)(level_ - 1)); }
float Pacman::fright_len() const { return std::max(1.2f, 7.0f - 0.6f * (float)(level_ - 1)); }

template <class F> void Pacman::move_ent(Ent &e, float dist, F decide) {
  int guard = 0;
  while (guard++ < 64) {
    if (e.x < 0) e.x += kW;
    if (e.x >= kW) e.x -= kW;
    const int tx = (int)std::floor(e.x), ty = (int)std::floor(e.y);
    const float cx = tx + 0.5f, cy = ty + 0.5f;
    const float offx = e.x - cx, offy = e.y - cy;
    const bool at_center = std::fabs(offx) < 0.01f && std::fabs(offy) < 0.01f;
    if (at_center) {
      if (e.dtx != tx || e.dty != ty) {   // an jeder Kachelmitte genau einmal entscheiden
        e.x = cx; e.y = cy;
        e.dtx = tx; e.dty = ty;
        decide(e);
        if (e.dir < 0) return;
        continue;
      }
    } else if (std::fabs(offx) > 0.05f || std::fabs(offy) > 0.05f) {
      e.dtx = e.dty = -1;
    }
    if (e.dir < 0) {
      decide(e);
      if (e.dir < 0) return;
    }
    if (dist <= 1e-6f) return;
    const int dx = kDX[e.dir], dy = kDY[e.dir];
    const float rel = dx ? offx * dx : offy * dy;   // < 0: die naechste Kachelmitte liegt noch voraus
    const float ahead = rel < -0.01f ? -rel : 1.0f - rel;
    const float step = std::min(dist, ahead);
    e.x += dx * step;
    e.y += dy * step;
    dist -= step;
    if (step >= ahead - 1e-6f) {   // genau auf die Kachelmitte setzen
      if (dx) e.x = std::floor(e.x) + 0.5f;
      else e.y = std::floor(e.y) + 0.5f;
    }
  }
}

// ------------------------------------------------------------------ Spielzustand

Pacman::Pacman(const CubeLayout &layout, uint32_t seed) {
  make_panel_maps(layout, pm_);
  rng_ = seed * 2654435761U + 977U;
  if (!rng_) rng_ = 1;
  bfs(9, 9, true, home_);
  new_game();
}

void Pacman::new_game() {
  score_ = 0;
  lives_ = 3;
  level_ = 0;
  extra_life_ = false;
  new_level();
}

void Pacman::new_level() {
  level_++;
  dots_left_ = dots_total_ = dots_eaten_ = 0;
  for (int y = 0; y < kH; y++)
    for (int x = 0; x < kW; x++) {
      const char c = kMaze[y][x];
      dot_[y][x] = c == '.' ? 1 : (c == 'o' ? 2 : 0);
      if (dot_[y][x]) dots_left_++;
    }
  dots_total_ = dots_left_;
  fruit_on_ = false;
  reset_positions();
  state_ = Ready;
  state_t_ = 0;
}

void Pacman::reset_positions() {
  pac_ = Ent();
  pac_.x = 9.5f; pac_.y = 15.5f; pac_.dir = 2;
  want_ = -1; want_t_ = 0;
  const float k = std::max(0.3f, 1.0f - 0.1f * (float)(level_ - 1));
  const float sx[4] = {9.5f, 9.5f, 8.5f, 10.5f}, sy[4] = {7.5f, 9.5f, 9.5f, 9.5f}, w[4] = {0, 0.4f, 4.5f, 9.0f};
  for (int i = 0; i < kGhosts; i++) {
    Ghost &g = ghost_[i];
    g = Ghost();
    g.e.x = sx[i]; g.e.y = sy[i];
    g.e.dir = i == 0 ? 2 : -1;
    g.mode = i == 0 ? Roam : House;
    g.wait = w[i] * k;
  }
  fright_t_ = freeze_t_ = 0;
  phase_ = 0; mode_t_ = 0; chase_ = false;
  ghost_combo_ = 0;
  idle_t_ = 0;
  fruit_on_ = false;
}

// Umkehren nur, wenn dahinter Platz ist (auf einer Kachelmitte kann dort eine Wand sein)
void Pacman::reverse(Ent &e) {
  if (e.dir < 0) return;
  const int d = (e.dir + 2) & 3;
  const float cx = std::floor(e.x) + 0.5f, cy = std::floor(e.y) + 0.5f;
  if (std::fabs(e.x - cx) < 0.01f && std::fabs(e.y - cy) < 0.01f) {
    int nx = (int)e.x, ny = (int)e.y;
    step_dir(d, nx, ny);
    if (!open_tile(nx, ny, false)) return;
  }
  e.dir = d;
}

void Pacman::eat_power() {
  fright_t_ = fright_len();
  ghost_combo_ = 0;
  for (Ghost &g : ghost_) {
    if (g.mode == Eyes) continue;
    g.scared = true;
    reverse(g.e);   // alle drehen um
  }
}

void Pacman::eat_here() {
  const int tx = (int)pac_.x, ty = (int)pac_.y;
  if (tx < 0 || tx >= kW || ty < 0 || ty >= kH) return;
  const uint8_t k = dot_[ty][tx];
  if (k) {
    dot_[ty][tx] = 0;
    dots_left_--;
    dots_eaten_++;
    idle_t_ = 0;
    score_ += k == 1 ? 10 : 50;
    if (k == 2) eat_power();
    if (!fruit_on_ && (dots_eaten_ == 40 || dots_eaten_ == 100)) { fruit_on_ = true; fruit_t_ = 9.5f; }
    if (!extra_life_ && score_ >= 10000) { extra_life_ = true; lives_++; }
  }
  if (fruit_on_ && tx == 9 && ty == 15 && std::fabs(pac_.x - 9.5f) < 0.6f) {
    fruit_on_ = false;
    score_ += kFruitPts[std::min(7, level_ - 1)];
  }
}

// ------------------------------------------------------------------ Pac-Man

void Pacman::pac_decide(Ent &e) {
  const int tx = (int)e.x, ty = (int)e.y;
  const int w = in_.pad_on ? want_ : autopilot();
  auto ok = [&](int d) {
    if (d < 0) return false;
    int nx = tx, ny = ty;
    step_dir(d, nx, ny);
    return open_tile(nx, ny, false);
  };
  if (ok(w)) e.dir = w;
  else if (ok(e.dir)) { /* geradeaus weiter */ }
  else e.dir = -1;
}

// Autopilot an Kachelmitten: naechster Punkt, Geistern ausweichen, bei Kraftpille Geister jagen
int Pacman::autopilot() {
  const int tx = (int)pac_.x, ty = (int)pac_.y;
  Dist dp;
  {  // Mehrquellen-Breitensuche von allen Punkten (und der Frucht)
    for (int y = 0; y < kH; y++)
      for (int x = 0; x < kW; x++) dp.d[y][x] = 9999;
    int qx[kW * kH], qy[kW * kH], h = 0, t = 0;
    for (int y = 0; y < kH; y++)
      for (int x = 0; x < kW; x++)
        if (dot_[y][x] || (fruit_on_ && x == 9 && y == 15)) { dp.d[y][x] = 0; qx[t] = x; qy[t++] = y; }
    while (h < t) {
      const int x = qx[h], y = qy[h++];
      for (int d = 0; d < 4; d++) {
        int nx = x, ny = y;
        step_dir(d, nx, ny);
        if (!open_tile(nx, ny, false) || dp.d[ny][nx] != 9999) continue;
        dp.d[ny][nx] = (int16_t)(dp.d[y][x] + 1);
        qx[t] = nx; qy[t++] = ny;
      }
    }
  }
  Dist dg[kGhosts];
  bool have[kGhosts] = {false, false, false, false};
  for (int i = 0; i < kGhosts; i++) {
    const Ghost &g = ghost_[i];
    if (g.mode != Roam) continue;
    bfs((int)g.e.x, (int)g.e.y, false, dg[i]);
    have[i] = true;
  }
  int best = -1;
  float best_s = -1e9f;
  for (int d = 0; d < 4; d++) {
    int nx = tx, ny = ty;
    step_dir(d, nx, ny);
    if (!open_tile(nx, ny, false)) continue;
    float s = -2.0f * std::min<int>(dp.d[ny][nx], 400);
    if (pac_.dir >= 0 && d == ((pac_.dir + 2) & 3)) s -= 4.0f;   // nicht ohne Grund umkehren
    for (int i = 0; i < kGhosts; i++) {
      if (!have[i]) continue;
      const int gd = dg[i].d[ny][nx], gnow = dg[i].d[ty][tx];
      if (!ghost_[i].scared) {
        if (gd <= 1) s -= 300;
        else if (gd <= 3) s -= 80;
        else if (gd <= 7) s -= (8 - gd) * 10;
        if (gd < gnow && gnow <= 6) s -= 20;
      } else if (fright_t_ > 2.5f && gnow < 10) {
        s += (10 - gd) * 6.0f;   // fliehende Geister jagen
      }
    }
    s += (rnd() & 255) * 0.004f;
    if (s > best_s) { best_s = s; best = d; }
  }
  return best;
}

// ------------------------------------------------------------------ Geister

void Pacman::ghost_target(int gi, float &tx, float &ty) const {
  static const float corner[4][2] = {{16.5f, -1.5f}, {2.5f, -1.5f}, {18.5f, 22.5f}, {0.5f, 22.5f}};
  const float px = std::floor(pac_.x) + 0.5f, py = std::floor(pac_.y) + 0.5f;
  const int pd = pac_.dir >= 0 ? pac_.dir : 2;
  if (!chase_) { tx = corner[gi][0]; ty = corner[gi][1]; return; }
  switch (gi) {
    case 0: tx = px; ty = py; break;
    case 1: tx = px + 4.0f * kDX[pd]; ty = py + 4.0f * kDY[pd]; break;
    case 2: {
      const float ax = px + 2.0f * kDX[pd], ay = py + 2.0f * kDY[pd];
      tx = ghost_[0].e.x + 2.0f * (ax - ghost_[0].e.x);
      ty = ghost_[0].e.y + 2.0f * (ay - ghost_[0].e.y);
      break;
    }
    default: {
      const float dx = ghost_[3].e.x - px, dy = ghost_[3].e.y - py;
      if (dx * dx + dy * dy > 64.0f) { tx = px; ty = py; } else { tx = corner[3][0]; ty = corner[3][1]; }
    }
  }
}

void Pacman::ghost_decide(int gi, Ent &e) {
  Ghost &g = ghost_[gi];
  const int tx = (int)e.x, ty = (int)e.y;
  if (g.mode == Eyes) {
    int best = -1, bd = 99999;
    for (int d = 0; d < 4; d++) {
      int nx = tx, ny = ty;
      step_dir(d, nx, ny);
      if (!open_tile(nx, ny, true)) continue;
      if (home_.d[ny][nx] < bd) { bd = home_.d[ny][nx]; best = d; }
    }
    e.dir = best;
    return;
  }
  // Roam: keine Umkehr, Tuer zu; Prioritaet bei Gleichstand: oben, links, unten, rechts
  static const int order[4] = {3, 2, 1, 0};
  int cand[4], n = 0;
  for (int k = 0; k < 4; k++) {
    const int d = order[k];
    if (e.dir >= 0 && d == ((e.dir + 2) & 3)) continue;
    int nx = tx, ny = ty;
    step_dir(d, nx, ny);
    if (open_tile(nx, ny, false)) cand[n++] = d;
  }
  if (n == 0 && e.dir >= 0) {
    const int d = (e.dir + 2) & 3;
    int nx = tx, ny = ty;
    step_dir(d, nx, ny);
    if (open_tile(nx, ny, false)) cand[n++] = d;
  }
  if (n == 0) { e.dir = -1; return; }
  if (g.scared) { e.dir = cand[rnd() % (uint32_t)n]; return; }
  float gx, gy;
  ghost_target(gi, gx, gy);
  float bd = 1e9f;
  int best = cand[0];
  for (int k = 0; k < n; k++) {
    int nx = tx, ny = ty;
    step_dir(cand[k], nx, ny);
    const float dx = nx + 0.5f - gx, dy = ny + 0.5f - gy, dd = dx * dx + dy * dy;
    if (dd < bd - 1e-4f) { bd = dd; best = cand[k]; }
  }
  e.dir = best;
}

void Pacman::ghost_move(int gi, float dt) {
  Ghost &g = ghost_[gi];
  const float sc = speed_scale();
  switch (g.mode) {
    case House: {
      g.e.y = 9.5f + 0.22f * std::sin(t_ * 7.0f + gi * 1.7f);
      g.wait -= dt;
      if (g.wait <= 0) { g.mode = Leaving; g.e.y = 9.5f; }
      break;
    }
    case Leaving: {
      const float v = 3.5f * dt;
      if (std::fabs(g.e.x - 9.5f) > 1e-3f) {
        const float d = 9.5f - g.e.x;
        g.e.x += std::fabs(d) <= v ? d : (d > 0 ? v : -v);
      } else {
        g.e.y -= v;
        if (g.e.y <= 7.5f) { g.e.x = 9.5f; g.e.y = 7.5f; g.mode = Roam; g.e.dir = (rnd() & 1) ? 2 : 0; }
      }
      break;
    }
    case Roam: {
      const bool tunnel = (int)g.e.y == kTunnelRow && ((int)g.e.x <= 3 || (int)g.e.x >= 15);
      float v = 6.0f * sc;
      if (g.scared) v = 3.4f;
      if (tunnel) v = std::min(v, 3.2f);
      move_ent(g.e, v * dt, [&](Ent &e) { ghost_decide(gi, e); });
      break;
    }
    case Eyes: {
      move_ent(g.e, 11.0f * dt, [&](Ent &e) { ghost_decide(gi, e); });
      if ((int)g.e.x == 9 && (int)g.e.y == 9) {
        g.e.x = 9.5f; g.e.y = 9.5f; g.e.dir = -1;
        g.mode = Leaving;
        g.scared = false;
      }
      break;
    }
  }
}

void Pacman::collisions() {
  for (int i = 0; i < kGhosts; i++) {
    Ghost &g = ghost_[i];
    if (g.mode == Eyes || g.mode == House) continue;
    float dx = g.e.x - pac_.x;
    if (dx > kW * 0.5f) dx -= kW;
    if (dx < -kW * 0.5f) dx += kW;
    const float dy = g.e.y - pac_.y;
    if (dx * dx + dy * dy > 0.5f * 0.5f) continue;
    if (g.scared) {
      const int pts = 200 << std::min(3, ghost_combo_);
      ghost_combo_++;
      score_ += pts;
      ghosts_eaten_++;
      g.mode = Eyes;
      g.scared = false;
      g.eaten_t = 0.7f;
      g.eaten_pts = pts;
      freeze_t_ = 0.6f;
      if (!extra_life_ && score_ >= 10000) { extra_life_ = true; lives_++; }
    } else {
      state_ = Dying;
      state_t_ = 0;
      deaths_++;
      return;
    }
  }
}

// ------------------------------------------------------------------ Ablauf

void Pacman::tick(float dt) {
  t_ += dt;
  for (Ghost &g : ghost_) if (g.eaten_t > 0) g.eaten_t -= dt;
  if (fruit_on_) { fruit_t_ -= dt; if (fruit_t_ <= 0) fruit_on_ = false; }
  switch (state_) {
    case Ready:
      state_t_ += dt;
      if (state_t_ >= 2.2f) { state_ = Play; state_t_ = 0; }
      return;
    case Dying:
      state_t_ += dt;
      if (state_t_ >= 1.7f) {
        if (--lives_ <= 0) { lives_ = 0; state_ = GameOver; state_t_ = 0; }
        else { reset_positions(); state_ = Ready; state_t_ = 0; }
      }
      return;
    case GameOver:
      state_t_ += dt;
      if (state_t_ >= 3.2f) { games_++; new_game(); }
      return;
    case Won:
      state_t_ += dt;
      if (state_t_ >= 2.4f) new_level();
      return;
    case Play:
      break;
  }
  if (freeze_t_ > 0) { freeze_t_ -= dt; return; }

  // Phasen Zerstreuen / Verfolgen (stehen waehrend der Flucht still)
  if (fright_t_ > 0) {
    fright_t_ -= dt;
    if (fright_t_ <= 0) for (Ghost &g : ghost_) g.scared = false;
  } else {
    static const float len[8] = {7, 20, 7, 20, 5, 20, 5, -1};
    mode_t_ += dt;
    const float sc = std::max(0.35f, 1.0f - 0.12f * (float)(level_ - 1));
    if (len[phase_] > 0 && mode_t_ >= len[phase_] * ((phase_ & 1) ? 1.0f : sc)) {
      phase_++;
      mode_t_ = 0;
      chase_ = (phase_ & 1) != 0;
      for (Ghost &g : ghost_) if (g.mode == Roam) reverse(g.e);
    }
  }
  // Geister loslassen: nach Zeit, oder wenn lange nichts gefressen wurde
  idle_t_ += dt;
  if (idle_t_ > 4.0f) {
    idle_t_ = 0;
    Ghost *w = nullptr;
    for (Ghost &g : ghost_) if (g.mode == House && (!w || g.wait < w->wait)) w = &g;
    if (w) w->wait = 0;
  }

  // Pac-Man
  if (in_.pad_on) {
    if (want_t_ > 0) { want_t_ -= dt; if (want_t_ <= 0) want_ = -1; }
  }
  if (in_.pad_on && want_ >= 0 && pac_.dir >= 0 && want_ == ((pac_.dir + 2) & 3)) pac_.dir = want_;   // Umkehren geht jederzeit
  else if (!in_.pad_on && pac_.dir >= 0) {
    // Autopilot: Umkehren nur, wenn er vor einem Geist steht (sonst nur an Kachelmitten)
  }
  const float pv = (fright_t_ > 0 ? 7.2f : 6.6f) * speed_scale();
  move_ent(pac_, pv * dt, [&](Ent &e) { pac_decide(e); });
  if (pac_.dir < 0) {   // steht: Wunsch ausfuehren, sobald moeglich
    pac_decide(pac_);
  }
  eat_here();
  for (int i = 0; i < kGhosts; i++) ghost_move(i, dt);
  collisions();
  if (state_ == Play && dots_left_ == 0) { state_ = Won; state_t_ = 0; }
}

void Pacman::update(uint32_t dt_ms) {
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  // Eingaben (Flanken genau einmal je Bild)
  if (in_.pad_on) {
    if (in_.pad_press & kPadR) face_ = (face_ + 2) % 6;   // Spielflaechen 0, 2, 4; die Nachbarflaeche (1, 3, 5) zeigt die Anzeige
    if (in_.pad_press & kPadL) face_ = (face_ + 4) % 6;
    int dx = in_.pad_dx, dy = in_.pad_dy, d = -1;
    if (dx && dy) {   // schraeg: die Achse, auf der Pac-Man gerade nicht laeuft (abbiegen)
      const bool horiz = pac_.dir == 0 || pac_.dir == 2;
      if (horiz) dx = 0; else dy = 0;
    }
    if (dx > 0) d = 0; else if (dx < 0) d = 2; else if (dy > 0) d = 1; else if (dy < 0) d = 3;
    if (d >= 0) { want_ = d; want_t_ = 0.45f; }
  } else {
    want_ = -1;
  }
  acc_ += dt;
  int n = 0;
  while (acc_ >= 1.0f / 60.0f && n++ < 8) { acc_ -= 1.0f / 60.0f; tick(1.0f / 60.0f); }
  if (acc_ > 0.1f) acc_ = 0;
  std::snprintf(status_, sizeof status_, "Level %d  Punkte %d  Leben %d", level_, score_, lives_);
}

// ------------------------------------------------------------------ Darstellung

void Pacman::render(Frame &f) {
  f.clear();
  uint8_t *out = f.raw();
  const int fc = face_;
  const float W2 = kW * kTile * 0.5f, H2 = kH * kTile * 0.5f, K = kTile * 0.5f;   // K: Groesse der Figuren relativ zur 2-Pixel-Kachel
  const bool flash_win = state_ == Won && (((int)(t_ * 5.0f)) & 1);
  const bool blink = ((int)(t_ * 3.5f)) & 1;
  const float pa[4] = {0.0f, kPi * 0.5f, kPi, -kPi * 0.5f};

  // Bildpunkte der Figuren
  struct Spr { float x, y; };
  auto sx = [&](float tx) { return (tx - kW * 0.5f) * kTile; };
  auto sy = [&](float ty) { return (ty - kH * 0.5f) * kTile; };

  const float ex = ff_.ox[fc], ax = ff_.ax[fc], bx = ff_.bx[fc], ey = ff_.oy[fc], ay = ff_.ay[fc], by = ff_.by[fc];
  const PanelMap &m = pm_[fc];
  char buf[16], buf2[16];
  std::snprintf(buf, sizeof buf, "%d", score_ > 999999 ? 999999 : score_);
  const bool show_pac = state_ != GameOver && !(state_ == Dying && state_t_ > 1.55f);
  const bool show_ghosts = state_ != Dying && state_ != GameOver;

  float gx[2], gy[2];
  game_axes(ff_, fc, gx, gy);   // Spiel an den Panelachsen ausgerichtet (um 45 Grad gedreht): fuellt das ganze 64 x 64 Panel
  SKIN_FACE_LOOP(m, {
    const float XU = ex + ax * u + bx * v, YU = ey + ay * u + by * v;   // aufrechte Flaechenkoordinaten (fuer Meldungen)
    const float X = XU * gx[0] + YU * gx[1], Y = XU * gy[0] + YU * gy[1];   // Spielkoordinaten
    int r = 0, g = 0, b = 0;
    const float mx = (X + W2) / kTile, my = (Y + H2) / kTile;
    const int ix = (int)std::floor(mx), iy = (int)std::floor(my);
    if (mx >= 0 && mx < kW && my >= 0 && my < kH) {
      const float fx = (mx - ix) * kTile, fy = (my - iy) * kTile;   // Lage in der Kachel in Pixeln
      if (kMaze[iy][ix] == '#') {
        // Waende als duenne Linien durch die Kachelmitten der Randkacheln: Bloecke werden hohl, Gaenge bleiben breit
        if (rim(ix, iy)) {
          const float hw = 0.56f * K, cxl = fx - kTile * 0.5f, cyl = fy - kTile * 0.5f;
          bool e = std::fabs(cxl) < hw && std::fabs(cyl) < hw;
          if (!e && std::fabs(cyl) < hw) e = (cxl > 0 && rim(ix + 1, iy)) || (cxl < 0 && rim(ix - 1, iy));
          if (!e && std::fabs(cxl) < hw) e = (cyl > 0 && rim(ix, iy + 1)) || (cyl < 0 && rim(ix, iy - 1));
          if (e) {
            if (state_ == Won) { if (flash_win) { r = g = b = 235; } else { r = 40; g = 60; b = 255; } }
            else if (state_ == GameOver) { r = 60; g = 25; b = 110; }
            else { r = 33; g = 60; b = 255; }
          }
        }
      } else if (kMaze[iy][ix] == '-') {
        if (std::fabs(fy - kTile * 0.5f) < 0.55f * K) { r = 255; g = 184; b = 222; }
      } else {
        const uint8_t k = dot_[iy][ix];
        const float dx = (fx - kTile * 0.5f) / K, dy = (fy - kTile * 0.5f) / K, d2 = dx * dx + dy * dy;
        if (k == 1 && d2 < 0.56f) { r = 255; g = 184; b = 151; }
        else if (k == 2 && d2 < 1.9f && (blink || state_ != Play)) { r = 255; g = 200; b = 170; }
      }
    }
    // Frucht (Kirschen)
    if (fruit_on_ && (fruit_t_ > 2.0f || blink)) {
      const float dx = (X - sx(9.5f)) / K, dy = (Y - sy(15.5f)) / K;
      if ((dx + 0.85f) * (dx + 0.85f) + (dy - 0.6f) * (dy - 0.6f) < 0.95f || (dx - 0.85f) * (dx - 0.85f) + (dy - 0.6f) * (dy - 0.6f) < 0.95f) { r = 255; g = 20; b = 40; }
      else if (dy < 0.0f && dy > -1.7f && std::fabs(dx - (dy + 0.4f) * 0.0f) < 1.2f && std::fabs(std::fabs(dx) - (0.0f - dy) * 0.5f) < 0.45f) { r = 60; g = 220; b = 60; }
    }
    // Pac-Man
    if (show_pac) {
      const float dx = (X - sx(pac_.x)) / K, dy = (Y - sy(pac_.y)) / K;
      const float R = 1.72f;
      if (dx * dx + dy * dy <= R * R) {
        float mouth = 0.0f;
        if (state_ == Dying) mouth = kPi * std::min(1.0f, state_t_ / 1.5f);
        else if (state_ == Play && pac_.dir >= 0) mouth = 0.08f + 0.62f * std::fabs(std::sin(t_ * 15.0f));
        else mouth = 0.45f;
        const float ang = pa[pac_.dir >= 0 ? pac_.dir : 2];
        const bool in_mouth = mouth > 0.01f && (dx * dx + dy * dy > 0.2f) && std::fabs(wrap_pi(std::atan2(dy, dx) - ang)) < mouth;
        if (!in_mouth) { r = 255; g = 230; b = 0; }
      }
    }
    // Geister (Blinky zuletzt, damit er oben liegt)
    if (show_ghosts)
      for (int i = kGhosts - 1; i >= 0; i--) {
        const Ghost &gh = ghost_[i];
        if (gh.eaten_t > 0 && gh.mode == Eyes && freeze_t_ > 0) {
          char t3[8];
          std::snprintf(t3, sizeof t3, "%d", gh.eaten_pts);
          if (text_on(t3, X - sx(gh.e.x), Y - sy(gh.e.y), 0.75f * K)) { r = 0; g = 220; b = 255; }
          continue;
        }
        const float dx = (X - sx(gh.e.x)) / K, dy = (Y - sy(gh.e.y)) / K;
        if (std::fabs(dx) > 2.2f || std::fabs(dy) > 2.2f) continue;
        const float R = 1.65f;
        const int dir = gh.e.dir >= 0 ? gh.e.dir : 2;
        bool body = false;
        if (gh.mode != Eyes) {
          if (dy <= 0) body = dx * dx + dy * dy <= R * R;
          else {
            const float bottom = R - ((((int)std::floor((dx + R) * 1.3f + (gh.mode == Roam ? t_ * 8.0f : 0.0f))) & 1) ? 0.55f : 0.0f);
            body = std::fabs(dx) <= R && dy <= bottom;
          }
        }
        const bool sc = gh.scared && gh.mode != Eyes;
        const bool fl = sc && fright_t_ < 2.0f && (((int)(t_ * 5.0f)) & 1);
        if (body) {
          if (sc) { if (fl) { r = 245; g = 245; b = 255; } else { r = 33; g = 33; b = 255; } }
          else { r = kGhostRgb[i][0]; g = kGhostRgb[i][1]; b = kGhostRgb[i][2]; }
        }
        // Augen
        const float ox2 = 0.72f, oy2 = -0.35f;
        for (int s = -1; s <= 1; s += 2) {
          const float ex2 = dx - s * ox2, ey2 = dy - oy2;
          if (sc) {
            if (ex2 * ex2 + ey2 * ey2 < 0.20f) { r = 255; g = fl ? 40 : 184; b = fl ? 40 : 174; }
          } else if (body || gh.mode == Eyes) {
            if (ex2 * ex2 + ey2 * ey2 < 0.55f) {
              r = g = b = 255;
              const float px2 = ex2 - kDX[dir] * 0.28f, py2 = ey2 - kDY[dir] * 0.28f;
              if (px2 * px2 + py2 * py2 < 0.16f) { r = 20; g = 40; b = 255; }
            }
          }
        }
      }
    // Meldungen in der Mitte des Spielfelds
    if (state_ == Ready && text_on("READY!", XU, YU - 2.0f * K, 0.95f)) { r = 255; g = 255; b = 0; }
    if (state_ == GameOver) {
      if (text_on("GAME", XU, YU + 3.8f, 0.95f) || text_on("OVER", XU, YU - 3.8f, 0.95f)) { r = 255; g = 40; b = 40; }
    }
    p[0] = (uint8_t)std::min(255, r); p[1] = (uint8_t)std::min(255, g); p[2] = (uint8_t)std::min(255, b);
  });
  (void)out;

  // Anzeigeflaeche (Nachbarflaeche): Punkte, Leben, Stufe, Frucht
  {
    const int ic = fc + 1;
    const float ex2 = ff_.ox[ic], ax2 = ff_.ax[ic], bx2 = ff_.bx[ic], ey2 = ff_.oy[ic], ay2 = ff_.ay[ic], by2 = ff_.by[ic];
    const PanelMap &m2 = pm_[ic];
    const int lives_shown = std::max(0, lives_ - ((state_ == Play || state_ == Dying) ? 1 : 0));
    SKIN_FACE_LOOP(m2, {
      const float X = ex2 + ax2 * u + bx2 * v, Y = ey2 + ay2 * u + by2 * v;
      int r = 2, g = 3, b = 9 + (int)((Y + 45.0f) * 0.1f);
      if (text_on("SCORE", X, Y + 19.0f, 1.3f)) { r = 120; g = 135; b = 175; }
      if (text_on(buf, X, Y + 9.0f, score_ > 99999 ? 1.9f : 2.4f)) { r = 255; g = 215; b = 80; }
      if (text_on("LEVEL", X, Y - 2.0f, 1.3f)) { r = 120; g = 135; b = 175; }
      std::snprintf(buf2, sizeof buf2, "%d", level_);
      if (text_on(buf2, X, Y - 11.0f, 2.2f)) { r = 110; g = 225; b = 255; }
      for (int i = 0; i < lives_shown && i < 6; i++) {   // Leben: kleine Pac-Man
        const float dx = X - (-(lives_shown - 1) * 2.6f + i * 5.2f), dy = Y - 22.0f;
        if (dx * dx + dy * dy <= 2.0f * 2.0f && !(dx > 0.2f && std::fabs(dy) < dx * 0.6f)) { r = 255; g = 230; b = 0; }
      }
      {
        const float dx = X - 14.0f, dy = Y - 22.0f;   // Frucht der Stufe
        if ((dx + 0.9f) * (dx + 0.9f) + (dy - 0.7f) * (dy - 0.7f) < 1.1f || (dx - 0.9f) * (dx - 0.9f) + (dy - 0.7f) * (dy - 0.7f) < 1.1f) { r = 255; g = 20; b = 40; }
      }
      p[0] = (uint8_t)std::min(255, r); p[1] = (uint8_t)std::min(255, g); p[2] = (uint8_t)std::min(255, b);
    });
  }
}

}  // namespace cube
