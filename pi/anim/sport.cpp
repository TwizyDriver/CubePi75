#include "sport.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "life.h"

#if __has_include("logos_user.h")
#include "logos_user.h"  // erzeugt von tools/logo2h.py: kSportLogoHome, kSportLogoAway (je 64x64x3), Namen und Farben
#define SPORT_HAVE_USER_LOGOS 1
#endif

#ifndef SPORT_NAME_HOME
#define SPORT_NAME_HOME "ROT"
#endif
#ifndef SPORT_NAME_AWAY
#define SPORT_NAME_AWAY "BLAU"
#endif
#ifndef SPORT_COLOR_HOME
#define SPORT_COLOR_HOME {220, 25, 35}
#endif
#ifndef SPORT_COLOR_AWAY
#define SPORT_COLOR_AWAY {30, 70, 210}
#endif

namespace cube {

namespace {

constexpr float kTwoPi = 6.28318530718f;
constexpr float kPi = 3.14159265359f;
constexpr float kLogoScale = 64.0f / 42.0f;  // Wappen-Pixel je Flaechenpixel (das Wappen ist 42 Pixel gross)
const int kGold[3] = {255, 196, 40};

// ------------------------------------------------------------------- Schrift 3x5 (Zeilen von oben, 3 Spalten); 5 Zeichen = 1 Spalte
struct GlyphDef { char c; const char *bits; };
const GlyphDef kFont[] = {
    {'A', "010101111101101"}, {'B', "110101110101110"}, {'C', "011100100100011"}, {'D', "110101101101110"},
    {'E', "111100110100111"}, {'F', "111100110100100"}, {'G', "011100101101011"}, {'H', "101101111101101"},
    {'I', "111010010010111"}, {'J', "001001001101010"}, {'K', "101101110101101"}, {'L', "100100100100111"},
    {'M', "101111111101101"}, {'N', "111101101101101"}, {'O', "010101101101010"}, {'P', "110101110100100"},
    {'Q', "010101101111011"}, {'R', "110101110101101"}, {'S', "011100010001110"}, {'T', "111010010010010"},
    {'U', "101101101101111"}, {'V', "101101101101010"}, {'W', "101101111111101"}, {'X', "101101010101101"},
    {'Y', "101101010010010"}, {'Z', "111001010100111"},
    {'0', "111101101101111"}, {'1', "010110010010111"}, {'2', "110001010100111"}, {'3', "110001110001110"},
    {'4', "101101111001001"}, {'5', "111100110001110"}, {'6', "011100111101111"}, {'7', "111001010010010"},
    {'8', "111101111101111"}, {'9', "111101111001110"},
    {'-', "000000111000000"}, {':', "01010"}, {'\'', "11000"}, {'!', "11101"}, {' ', "0000000000"},
};

const char *glyph_bits(char c) {
  if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
  for (const GlyphDef &g : kFont)
    if (g.c == c) return g.bits;
  return kFont[sizeof(kFont) / sizeof(kFont[0]) - 1].bits;  // Leerzeichen
}

void make_text(SportLabel &L, const char *s, float cx, float ytop, float sc, const int *rgb, float a = 1.0f) {
  L = SportLabel();
  L.kind = 0;
  int n = 0;
  for (const char *p = s; *p; p++) {
    const char *bits = glyph_bits(*p);
    int w = (int)std::strlen(bits) / 5;
    for (int c = 0; c < w && n < 47; c++) {
      uint8_t colbits = 0;
      for (int r = 0; r < 5; r++)
        if (bits[r * w + c] == '1') colbits |= (uint8_t)(1 << r);
      L.col[n++] = colbits;
    }
    if (p[1] && n < 47) L.col[n++] = 0;  // Luecke zwischen den Zeichen
  }
  L.w = n;
  L.sc = sc;
  L.x0 = cx - n * sc * 0.5f;
  L.y0 = ytop;
  L.r = rgb[0]; L.g = rgb[1]; L.b = rgb[2];
  L.a = a;
}

void make_rect(SportLabel &L, float x0, float y0, float w, float h, const int *rgb, float a = 1.0f) {
  L = SportLabel();
  L.kind = 1;
  L.x0 = x0; L.y0 = y0; L.rw = w; L.rh = h;
  L.r = rgb[0]; L.g = rgb[1]; L.b = rgb[2];
  L.a = a;
}

// Deckung 0..4 (vier Abtastpunkte) von Label l am Punkt (X,Y)
inline int label_cover(const SportLabel &L, float X, float Y, const float off[4][2]) {
  if (X < L.x0 - 1.0f || Y < L.y0 - 1.0f) return 0;
  const float x1 = L.x1(), y1 = L.y1();
  if (X > x1 + 1.0f || Y > y1 + 1.0f) return 0;
  int n = 0;
  if (L.kind == 1) {
    for (int s = 0; s < 4; s++) {
      float fx = X + off[s][0], fy = Y + off[s][1];
      if (fx >= L.x0 && fx < x1 && fy >= L.y0 && fy < y1) n++;
    }
    return n;
  }
  const float inv = 1.0f / L.sc;
  for (int s = 0; s < 4; s++) {
    float fx = (X + off[s][0] - L.x0) * inv, fy = (Y + off[s][1] - L.y0) * inv;
    if (fx < 0 || fy < 0 || fy >= 5.0f || fx >= (float)L.w) continue;
    n += (L.col[(int)fx] >> (int)fy) & 1;
  }
  return n;
}

// ------------------------------------------------------------------- erfundene Wappen (Platzhalter)
bool in_star(float dx, float dy, float R) {
  float r2 = dx * dx + dy * dy;
  if (r2 > R * R) return false;
  const float seg = kTwoPi / 5.0f;
  float a = std::atan2(dx, -dy);
  if (a < 0) a += kTwoPi;
  float phi = a - std::floor(a / seg) * seg;
  if (phi > seg * 0.5f) phi = seg - phi;
  const float rin = 0.42f * R, vy = rin * std::sin(seg * 0.5f), vx = rin * std::cos(seg * 0.5f);
  float rb = R * vy / (std::cos(phi) * vy + std::sin(phi) * (R - vx));
  return r2 <= rb * rb;
}

struct Shield {
  float px[7], py[7];
  Shield(float f) {
    static const float X[7] = {0.05f, 0.95f, 0.95f, 0.80f, 0.5f, 0.20f, 0.05f};
    static const float Y[7] = {0.04f, 0.04f, 0.5f, 0.76f, 1.0f, 0.76f, 0.5f};
    for (int i = 0; i < 7; i++) { px[i] = 0.5f + (X[i] - 0.5f) * f; py[i] = 0.52f + (Y[i] - 0.52f) * f; }
  }
  bool inside(float x, float y) const {
    for (int i = 0; i < 7; i++) {
      int j = (i + 1) % 7;
      if ((px[j] - px[i]) * (y - py[i]) - (py[j] - py[i]) * (x - px[i]) < 0) return false;
    }
    return true;
  }
};

void make_shield(uint8_t *dst, bool home) {
  const Shield outer(1.0f), inner(0.86f);
  for (int y = 0; y < FACE; y++) {
    for (int x = 0; x < FACE; x++) {
      int sr = 0, sg = 0, sb = 0;
      for (int j = 0; j < 3; j++) {
        for (int i = 0; i < 3; i++) {
          float fx = (x + (i + 0.5f) / 3.0f) / 64.0f, fy = (y + (j + 0.5f) / 3.0f) / 64.0f;
          if (!outer.inside(fx, fy)) continue;
          int c[3];
          if (!inner.inside(fx, fy)) {
            if (home) { c[0] = 235; c[1] = 235; c[2] = 235; } else { c[0] = 255; c[1] = 196; c[2] = 40; }
          } else if (home) {
            c[0] = 205; c[1] = 22; c[2] = 34;
            if (std::fabs(fx - 0.5f) < 0.10f) { c[0] = 245; c[1] = 245; c[2] = 245; }
            if (in_star(fx - 0.5f, fy - 0.36f, 0.17f)) { c[0] = 255; c[1] = 196; c[2] = 40; }
          } else {
            c[0] = 22; c[1] = 64; c[2] = 200;
            if (fy >= 0.30f + 0.30f * fx && fy <= 0.62f + 0.30f * fx) { c[0] = 255; c[1] = 196; c[2] = 40; }
            float dx = fx - 0.5f, dy = fy - 0.20f;
            if (dx * dx + dy * dy < 0.13f * 0.13f) { c[0] = 245; c[1] = 245; c[2] = 245; }
          }
          sr += c[0]; sg += c[1]; sb += c[2];
        }
      }
      uint8_t *p = dst + (y * FACE + x) * 3;
      p[0] = (uint8_t)(sr / 9); p[1] = (uint8_t)(sg / 9); p[2] = (uint8_t)(sb / 9);
    }
  }
}

inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Spielfeld: Maehstreifen, Mittelkreis, Mittellinie, Flutlicht an der oberen Ecke. dim 0..1
inline void pitch_bg(float X, float Y, float pulse, float dim, int &r, int &g, int &b) {
  int stripe = ((int)((Y + 64.0f) * 0.125f)) & 1;
  float gr = 0.85f + 0.35f * (float)stripe;
  float fr = 5.0f * gr, fg = 26.0f * gr, fb = 10.0f * gr;
  float d2 = X * X + Y * Y;
  float line = 1.0f - std::fabs(d2 - 289.0f) * (1.0f / 30.0f);
  if (line < 0) line = 0;
  float cl = 1.0f - std::fabs(Y) * (1.0f / 0.7f);
  if (cl > line) line = cl;
  if (line < 0) line = 0;
  fr += line * 26.0f; fg += line * 46.0f; fb += line * 28.0f;
  float dd = X * X + (Y + 44.0f) * (Y + 44.0f);
  float fl = 1.0f - dd * (1.0f / (40.0f * 40.0f));
  if (fl < 0) fl = 0;
  fl = fl * fl * pulse;
  fr += fl * 87.0f; fg += fl * 87.0f; fb += fl * 71.0f;
  r = (int)(fr * dim); g = (int)(fg * dim); b = (int)(fb * dim);
}

}  // namespace

// ------------------------------------------------------------------- SportSim

SportSim::SportSim(uint32_t seed, float minutes_per_s) : rng_(seed * 2654435761U + 77U), mps_(minutes_per_s) {
  if (rng_ == 0) rng_ = 1;
  new_match();
}

void SportSim::new_match() {
  state = 0;
  countdown = 8.0f;
  home = away = 0;
  minute = 0;
  half_ = 0;
  timer_ = 0;
  next_ = 0;
  ngoals_ = 2 + (int)(rbits() % 4);  // 2..5 Tore
  const float w = 85.0f / (float)ngoals_;
  for (int i = 0; i < ngoals_; i++) {
    goals_[i].min = 3.0f + (float)i * w + rnd() * w * 0.6f;
    goals_[i].side = rnd() < 0.55f ? 0 : 1;
  }
}

void SportSim::step(float dt) {
  switch (state) {
    case 0:
      countdown -= dt;
      if (countdown <= 0) { countdown = 0; state = 1; minute = 0; }
      break;
    case 1:
      minute += dt * mps_;
      while (next_ < ngoals_ && minute >= goals_[next_].min) {
        if (goals_[next_].side == 0) home++; else away++;
        goal_side = goals_[next_].side;
        goal_id++;
        next_++;
      }
      if (half_ == 0 && minute >= 45.0f) { minute = 45.0f; state = 2; timer_ = 6.0f; half_ = 1; }
      else if (half_ == 1 && minute >= 90.0f) { minute = 90.0f; state = 3; timer_ = 12.0f; }
      break;
    case 2:
      timer_ -= dt;
      if (timer_ <= 0) state = 1;
      break;
    default:
      timer_ -= dt;
      if (timer_ <= 0) { new_match(); matches++; }
      break;
  }
}

void SportSim::fill(Inputs &in) const {
  in.sport_state = state;
  in.sport_home = home;
  in.sport_away = away;
  in.sport_minute = minute;
  in.sport_countdown_s = countdown;
  in.sport_goal_id = goal_id;
  in.sport_goal_side = goal_side;
}

// ------------------------------------------------------------------- SportShow

SportShow::SportShow(const CubeLayout &layout, uint32_t seed) {
  rng_ = seed * 2654435761U + 5150U;
  if (rng_ == 0) rng_ = 1;
  make_panel_maps(layout, pm_);
  const int hc[3] = SPORT_COLOR_HOME, ac[3] = SPORT_COLOR_AWAY;
  for (int i = 0; i < 3; i++) { hc_[i] = hc[i]; ac_[i] = ac[i]; }
#ifdef SPORT_HAVE_USER_LOGOS
  home_ = kSportLogoHome;
  away_ = kSportLogoAway;
#else
  own_ = (uint8_t *)life_alloc(2 * FACE * FACE * 3, false);
  if (own_) {
    make_shield(own_, true);
    make_shield(own_ + FACE * FACE * 3, false);
    home_ = own_;
    away_ = own_ + FACE * FACE * 3;
  }
#endif
  for (int f = 0; f < 6; f++) {
    const float ax = ff_.ax[f], bx = ff_.bx[f], ay = ff_.ay[f], by = ff_.by[f];
    for (int s = 0; s < 4; s++) {
      float du = (s & 1) ? 0.25f : -0.25f, dv = (s & 2) ? 0.25f : -0.25f;
      off_[f][s][0] = ax * du + bx * dv;
      off_[f][s][1] = ay * du + by * dv;
    }
    float det = ax * by - bx * ay;
    if (std::fabs(det) < 1e-6f) det = 1e-6f;
    inv_[f][0] = by / det; inv_[f][1] = -bx / det; inv_[f][2] = -ay / det; inv_[f][3] = ax / det; inv_[f][4] = det;
  }
  std::snprintf(status_, sizeof status_, "Stadion");
}

SportShow::~SportShow() {
  if (own_) life_free(own_);
}

bool SportShow::user_logos() const {
#ifdef SPORT_HAVE_USER_LOGOS
  return true;
#else
  return false;
#endif
}

void SportShow::add(int face, const SportLabel &l) {
  if (nlab_[face] < kLabels) lab_[face][nlab_[face]++] = l;
}

void SportShow::spawn_burst(int face, float x, float y, int side) {
  Burst *b = nullptr;
  for (Burst &c : bursts_)
    if (!c.on) { b = &c; break; }
  if (!b) return;
  b->on = true; b->face = face; b->x = x; b->y = y; b->age = 0;
  const int *tc = side == 0 ? hc_ : ac_;
  for (int i = 0; i < 3; i++) { b->col[0][i] = (uint8_t)tc[i]; b->col[1][i] = 255; b->col[2][i] = (uint8_t)kGold[i]; }
  for (int k = 0; k < kSparks; k++) {
    float a = rnd() * kTwoPi, v = 11.0f + rnd() * 16.0f;
    b->vx[k] = std::cos(a) * v;
    b->vy[k] = std::sin(a) * v;
  }
}

void SportShow::update(uint32_t dt_ms) {
  const float dt = dt_ms * 0.001f;
  t_ += dt;
  if (first_) {  // beim Start kein Tor nachtraeglich feiern
    first_ = false;
    goal_seen_ = in_.sport_goal_id;
    disp_h_ = in_.sport_home;
    disp_a_ = in_.sport_away;
  }
  if (in_.sport_goal_id != goal_seen_ && celeb_t_ < 0) {
    goal_seen_ = in_.sport_goal_id;
    celeb_t_ = 0;
    celeb_side_ = in_.sport_goal_side;
    celeb_min_ = (int)in_.sport_minute;
    next_burst_ = 0;
  } else if (in_.sport_goal_id != goal_seen_) {
    goal_seen_ = in_.sport_goal_id;  // zweites Tor waehrend der Feier: nur der Stand zaehlt
  }
  if (celeb_t_ >= 0) {
    celeb_t_ += dt;
    static const float kTimes[6] = {0.05f, 0.45f, 0.90f, 1.40f, 1.90f, 2.40f};
    while (next_burst_ < 6 && celeb_t_ >= kTimes[next_burst_]) {
      int face = next_burst_ % 3;
      float x, y;
      do { x = (rnd() - 0.5f) * 56.0f; y = (rnd() - 0.5f) * 56.0f; } while (std::fabs(x) + std::fabs(y) > 30.0f);
      spawn_burst(face, x, y, celeb_side_);
      next_burst_++;
    }
    if (celeb_t_ >= kScoreDelay && (disp_h_ != in_.sport_home || disp_a_ != in_.sport_away)) {
      pop_side_ = in_.sport_home != disp_h_ ? 0 : 1;
      disp_h_ = in_.sport_home;
      disp_a_ = in_.sport_away;
      pop_t_ = 0;
    }
    if (celeb_t_ >= kCelebrate) celeb_t_ = -1;
  } else {
    disp_h_ = in_.sport_home;  // neues Spiel (0:0) oder Stand ohne Feier uebernehmen
    disp_a_ = in_.sport_away;
  }
  if (pop_t_ < 5) pop_t_ += dt;
  for (Burst &b : bursts_) {
    if (!b.on) continue;
    b.age += dt;
    if (b.age > 1.4f) b.on = false;
  }
  build_labels();
  const int st = in_.sport_state;
  if (st == 0) std::snprintf(status_, sizeof status_, "Anpfiff in %d s", (int)(in_.sport_countdown_s + 0.99f));
  else if (st == 2) std::snprintf(status_, sizeof status_, "Pause %d:%d", disp_h_, disp_a_);
  else if (st == 3) std::snprintf(status_, sizeof status_, "Ende %d:%d", disp_h_, disp_a_);
  else std::snprintf(status_, sizeof status_, "%d' %d:%d", (int)in_.sport_minute, disp_h_, disp_a_);
}

void SportShow::build_labels() {
  for (int f = 0; f < 3; f++) nlab_[f] = 0;
  const int white[3] = {245, 245, 245}, grey[3] = {140, 146, 156};
  const int st = in_.sport_state;
  SportLabel L;
  // Wappen-Flaechen: Kennzeichnung oben, Name unten
  make_text(L, "HEIM", 0, -33.0f, 1.2f, grey); add(0, L);
  make_text(L, SPORT_NAME_HOME, 0, 27.0f, 1.2f, white); add(0, L);
  make_text(L, "GAST", 0, -33.0f, 1.2f, grey); add(2, L);
  make_text(L, SPORT_NAME_AWAY, 0, 27.0f, 1.2f, white); add(2, L);

  // Spielstand-Flaeche (Flaeche 1)
  char buf[16];
  auto digit = [](int v) { return (char)('0' + clampi(v, 0, 9)); };
  auto score = [&](float ytop, float sc, bool pop, const int *c_home, const int *c_away) {
    float dw = 3 * sc, cw = sc, gap = sc;
    float dx = cw * 0.5f + gap + dw * 0.5f;
    float bounce = 0;
    float flash_h = 0, flash_a = 0;
    if (pop && pop_t_ < 0.9f) {
      float k = 1.0f - pop_t_ / 0.9f, fl = (0.5f + 0.5f * std::sin(pop_t_ * 26.0f)) * k;
      if (pop_t_ < 0.35f) bounce = -3.0f * std::sin(pop_t_ / 0.35f * kPi);
      if (pop_side_ == 0) flash_h = fl; else flash_a = fl;
    }
    int ch[3], ca[3];
    for (int i = 0; i < 3; i++) {
      ch[i] = (int)(c_home[i] * (1 - flash_h) + kGold[i] * flash_h);
      ca[i] = (int)(c_away[i] * (1 - flash_a) + kGold[i] * flash_a);
    }
    char s1[2] = {digit(disp_h_), 0}, s2[2] = {digit(disp_a_), 0};
    make_text(L, s1, -dx, ytop + (pop_side_ == 0 ? bounce : 0), sc, ch); add(1, L);
    make_text(L, ":", 0, ytop, sc, white, 0.9f); add(1, L);
    make_text(L, s2, dx, ytop + (pop_side_ == 1 ? bounce : 0), sc, ca); add(1, L);
  };
  const int gold[3] = {kGold[0], kGold[1], kGold[2]};
  const bool tor = celeb_t_ >= 0 && celeb_t_ < kScoreDelay;
  if (tor) {
    const int *tc = celeb_side_ == 0 ? hc_ : ac_;
    bool alt = ((int)(celeb_t_ * 7.0f)) % 2 == 0;
    int col[3] = {alt ? kGold[0] : 245, alt ? kGold[1] : 245, alt ? kGold[2] : 245};
    make_text(L, "TOR!", 0, -14.0f, 3.2f, col); add(1, L);
    std::snprintf(buf, sizeof buf, "%d'", clampi(celeb_min_, 0, 99));
    make_text(L, buf, 0, 8.0f, 2.2f, white); add(1, L);
    make_rect(L, -14.0f, 24.0f, 28.0f, 3.0f, tc); add(1, L);
  } else if (st == 0) {
    make_text(L, "ANPFIFF", 0, -22.0f, 1.4f, gold); add(1, L);
    int sec = (int)(in_.sport_countdown_s + 0.99f);
    if (sec < 0) sec = 0;
    std::snprintf(buf, sizeof buf, "%d:%02d", sec / 60, sec % 60);
    make_text(L, buf, 0, -8.0f, 3.2f, white); add(1, L);
    make_rect(L, -12.0f, 23.0f, 9.0f, 3.0f, hc_); add(1, L);
    make_rect(L, 3.0f, 23.0f, 9.0f, 3.0f, ac_); add(1, L);
  } else if (st == 2) {
    make_text(L, "PAUSE", 0, -22.0f, 1.8f, gold); add(1, L);
    score(-6.0f, 3.6f, false, white, white);
    make_rect(L, -12.0f, 23.0f, 9.0f, 3.0f, hc_); add(1, L);
    make_rect(L, 3.0f, 23.0f, 9.0f, 3.0f, ac_); add(1, L);
  } else if (st == 3) {
    make_text(L, "ENDE", 0, -26.0f, 1.8f, gold); add(1, L);
    bool blink = ((int)(t_ * 2.0f)) % 2 == 0;
    const int *win = disp_h_ > disp_a_ ? hc_ : (disp_a_ > disp_h_ ? ac_ : white);
    int wc[3] = {blink ? win[0] : 245, blink ? win[1] : 245, blink ? win[2] : 245};
    const int *ch = disp_h_ >= disp_a_ ? wc : white, *ca = disp_a_ >= disp_h_ ? wc : white;
    score(-8.0f, 4.2f, false, ch, ca);
    make_rect(L, -12.0f, 23.0f, 9.0f, 3.0f, hc_); add(1, L);
    make_rect(L, 3.0f, 23.0f, 9.0f, 3.0f, ac_); add(1, L);
  } else {
    make_text(L, "LIVE", 2.0f, -30.0f, 1.4f, white); add(1, L);
    bool on = ((int)(t_ * 2.0f)) % 2 == 0;
    const int red[3] = {255, 25, 25};
    make_rect(L, -12.0f, -29.0f, 2.8f, 2.8f, red, on ? 1.0f : 0.25f); add(1, L);
    std::snprintf(buf, sizeof buf, "%d'", clampi((int)in_.sport_minute, 0, 99));
    make_text(L, buf, 0, -20.0f, 2.6f, gold); add(1, L);
    score(-3.0f, 4.2f, true, white, white);
    make_rect(L, -12.0f, 23.0f, 9.0f, 3.0f, hc_); add(1, L);
    make_rect(L, 3.0f, 23.0f, 9.0f, 3.0f, ac_); add(1, L);
  }
}

float SportShow::max_corner() const {
  float m = 0;
  for (int f = 0; f < 3; f++)
    for (int i = 0; i < nlab_[f]; i++) {
      const SportLabel &L = lab_[f][i];
      float xs[2] = {L.x0, L.x1()}, ys[2] = {L.y0, L.y1()};
      for (float x : xs)
        for (float y : ys) m = std::max(m, std::fabs(x) + std::fabs(y));
    }
  return m;
}

void SportShow::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!home_ || !away_) { f.clear(); return; }
  const int st = in_.sport_state;
  const bool celeb = celeb_t_ >= 0;
  const float pulse = 0.85f + 0.15f * std::sin(t_ * 3.0f);

  // Helligkeit der Wappen-Flaechen und Glimmen
  float light[3] = {1.0f, 1.0f, 1.0f};
  float glow[3] = {0.35f + 0.08f * std::sin(t_ * 2.4f), 0, 0.35f + 0.08f * std::sin(t_ * 2.4f)};
  if (st == 0) { light[0] = light[2] = 0.62f + 0.18f * std::sin(t_ * 2.0f); }
  if (st == 3) {
    bool hw = in_.sport_home > in_.sport_away, aw = in_.sport_away > in_.sport_home;
    light[0] = hw ? 1.0f : (aw ? 0.35f : 0.8f);
    light[2] = aw ? 1.0f : (hw ? 0.35f : 0.8f);
    if (hw) glow[0] = 0.55f + 0.2f * std::sin(t_ * 5.0f);
    if (aw) glow[2] = 0.55f + 0.2f * std::sin(t_ * 5.0f);
  }
  int flash = 0;
  float wash_amt = 0;
  if (celeb) {
    int sidef = celeb_side_ == 0 ? 0 : 2;
    light[sidef] = 1.0f + 0.35f * std::sin(celeb_t_ * 16.0f);
    glow[sidef] = 0.8f;
    light[2 - sidef] = 0.55f;
    if (celeb_t_ < 0.5f) flash = (int)(140.0f * std::exp(-celeb_t_ / 0.10f));
    wash_amt = (0.55f + 0.45f * std::sin(celeb_t_ * 18.0f)) * (1.0f - celeb_t_ / kCelebrate) * 0.8f;
  }
  const int *wash_col = celeb_side_ == 0 ? hc_ : ac_;
  const float dim_pitch = st == 0 ? 0.6f : (st == 2 ? 0.7f : 1.0f);

  // obere Flaechen: 0 Heim-Wappen, 1 Spielstand, 2 Gast-Wappen
  for (int fc = 0; fc < 3; fc++) {
    const PanelMap &m = pm_[fc];
    const float ox = ff_.ox[fc], ax = ff_.ax[fc], bx = ff_.bx[fc], oy = ff_.oy[fc], ay = ff_.ay[fc], by = ff_.by[fc];
    const float(*off)[2] = off_[fc];
    const SportLabel *labs = lab_[fc];
    const int nl = nlab_[fc];
    const bool logo = fc != 1;
    const uint8_t *bmp = fc == 0 ? home_ : away_;
    const int *tc = fc == 0 ? hc_ : ac_;
    const float lm = light[fc], gl = glow[fc];
    SKIN_FACE_LOOP(m, {
      const float X = ox + ax * u + bx * v, Y = oy + ay * u + by * v;
      int r, g, b;
      if (logo) {
        float d2 = X * X + (Y + 1.0f) * (Y + 1.0f);
        float q = 1.0f - d2 * (1.0f / 2500.0f);
        if (q < 0) q = 0;
        q = q * q * gl;
        r = 3 + (int)(tc[0] * q * 0.7f); g = 4 + (int)(tc[1] * q * 0.7f); b = 8 + (int)(tc[2] * q * 0.7f);
        int sr = 0, sg = 0, sb = 0;
        for (int s = 0; s < 4; s++) {
          float lx = (X + off[s][0]) * kLogoScale + 31.5f, ly = (Y + off[s][1] + 1.0f) * kLogoScale + 31.5f;
          if (lx < 0 || ly < 0) continue;
          int ix = (int)lx, iy = (int)ly;
          if (ix >= FACE || iy >= FACE) continue;
          const uint8_t *q4 = bmp + (iy * FACE + ix) * 3;
          sr += q4[0]; sg += q4[1]; sb += q4[2];
        }
        sr >>= 2; sg >>= 2; sb >>= 2;
        int mx = std::max(sr, std::max(sg, sb));
        int al = std::min(255, mx * 4);
        r = ((r * (255 - al)) >> 8) + sr; g = ((g * (255 - al)) >> 8) + sg; b = ((b * (255 - al)) >> 8) + sb;
        r = (int)(r * lm); g = (int)(g * lm); b = (int)(b * lm);
      } else {
        pitch_bg(X, Y, pulse, 0.9f * dim_pitch, r, g, b);
        if (wash_amt > 0) {
          r += (int)(wash_col[0] * wash_amt * 0.35f); g += (int)(wash_col[1] * wash_amt * 0.35f); b += (int)(wash_col[2] * wash_amt * 0.35f);
        }
      }
      for (int i = 0; i < nl; i++) {
        const SportLabel &L = labs[i];
        int cv = label_cover(L, X, Y, off);
        if (!cv) continue;
        int k = (int)(cv * 64 * L.a);  // 0..256
        r += ((L.r - r) * k) >> 8; g += ((L.g - g) * k) >> 8; b += ((L.b - b) * k) >> 8;
      }
      r += flash; g += flash; b += flash;
      p[0] = (uint8_t)clampi(r, 0, 255); p[1] = (uint8_t)clampi(g, 0, 255); p[2] = (uint8_t)clampi(b, 0, 255);
    });
  }

  // untere Flaechen: Spielfeld, bei einem Tor Blitzlicht in den Farben der Mannschaft
  for (int fc = 3; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const float ox = ff_.ox[fc], ax = ff_.ax[fc], bx = ff_.bx[fc], oy = ff_.oy[fc], ay = ff_.ay[fc], by = ff_.by[fc];
    const bool win_h = st == 3 && in_.sport_home > in_.sport_away, win_a = st == 3 && in_.sport_away > in_.sport_home;
    const float endglow = (win_h || win_a) ? 0.25f + 0.2f * std::sin(t_ * 5.0f) : 0.0f;
    const int *ec = win_h ? hc_ : ac_;
    SKIN_FACE_LOOP(m, {
      const float X = ox + ax * u + bx * v, Y = oy + ay * u + by * v;
      int r, g, b;
      pitch_bg(X, Y, pulse, dim_pitch, r, g, b);
      if (wash_amt > 0) {
        r += (int)(wash_col[0] * wash_amt); g += (int)(wash_col[1] * wash_amt); b += (int)(wash_col[2] * wash_amt);
      }
      if (endglow > 0) { r += (int)(ec[0] * endglow); g += (int)(ec[1] * endglow); b += (int)(ec[2] * endglow); }
      r += flash / 2; g += flash / 2; b += flash / 2;
      p[0] = (uint8_t)clampi(r, 0, 255); p[1] = (uint8_t)clampi(g, 0, 255); p[2] = (uint8_t)clampi(b, 0, 255);
    });
  }

  // Funken: additiv, Position aus Flaechenkoordinaten zurueck in (u,v)
  for (const Burst &bu : bursts_) {
    if (!bu.on) continue;
    const int fc = bu.face;
    const PanelMap &m = pm_[fc];
    const float ox = ff_.ox[fc], oy = ff_.oy[fc];
    for (int k = 0; k < kSparks; k++) {
      for (int tr = 0; tr < 4; tr++) {
        float tt = bu.age - tr * 0.035f;
        if (tt < 0) continue;
        float life = 1.0f - tt / 1.35f;
        if (life <= 0) continue;
        float amt = 1.15f * life * life * (1.0f - 0.24f * tr);
        float X = bu.x + bu.vx[k] * tt, Y = bu.y + bu.vy[k] * tt + 10.0f * tt * tt;
        float fu = inv_[fc][0] * (X - ox) + inv_[fc][1] * (Y - oy);
        float fv = inv_[fc][2] * (X - ox) + inv_[fc][3] * (Y - oy);
        int iu = (int)std::floor(fu), iv = (int)std::floor(fv);
        float wu = fu - (float)iu, wv = fv - (float)iv;
        const uint8_t *c = bu.col[k % 3];
        for (int dv = 0; dv < 2; dv++) {
          for (int du = 0; du < 2; du++) {
            int uu = iu + du, vv = iv + dv;
            if (uu < 0 || vv < 0 || uu >= FACE || vv >= FACE) continue;
            float w = (du ? wu : 1 - wu) * (dv ? wv : 1 - wv) * amt;
            uint8_t *p = out + m.base + vv * m.dv + uu * m.du;
            p[0] = (uint8_t)clampi(p[0] + (int)(c[0] * w), 0, 255);
            p[1] = (uint8_t)clampi(p[1] + (int)(c[1] * w), 0, 255);
            p[2] = (uint8_t)clampi(p[2] + (int)(c[2] * w), 0, 255);
          }
        }
      }
    }
  }
}

}  // namespace cube
