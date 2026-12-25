#include "holo.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "earth_data.h"

namespace cube {

namespace {

constexpr float kPi = 3.14159265f;

inline float dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline void norm3(float v[3]) {
  const float l = std::sqrt(dot3(v, v));
  if (l > 1e-9f) for (int i = 0; i < 3; i++) v[i] /= l;
}
inline void cross3(const float a[3], const float b[3], float o[3]) {
  o[0] = a[1] * b[2] - a[2] * b[1];
  o[1] = a[2] * b[0] - a[0] * b[2];
  o[2] = a[0] * b[1] - a[1] * b[0];
}
inline float frac(float x) { return x - std::floor(x); }
inline float smooth01(float x) { x = clampf(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

// Naeherung von atan2 (Fehler < 0,002), fuer viele Zellen je Bild
inline float fast_atan2(float y, float x) {
  const float ax = std::fabs(x), ay = std::fabs(y);
  const float mx = std::max(ax, ay), mn = std::min(ax, ay);
  if (mx < 1e-9f) return 0.0f;
  const float a = mn / mx, s = a * a;
  float r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
  if (ay > ax) r = 1.57079637f - r;
  if (x < 0) r = kPi - r;
  if (y < 0) r = -r;
  return r;
}

}  // namespace

HoloDirs::HoloDirs() {
  SkinGeo sk;
  d.resize((size_t)SkinGeo::CELLS * 3);
  for (int c = 0; c < SkinGeo::CELLS; c++) {
    float p[3];
    sk.cell_pos(c, p);
    norm3(p);
    for (int i = 0; i < 3; i++) d[3 * (size_t)c + i] = p[i];
  }
}

const HoloDirs &holo_dirs() {
  static const HoloDirs h;
  return h;
}

// ------------------------------------------------------------------------ Basis

HoloBase::HoloBase(const CubeLayout &layout, uint32_t seed) {
  rng_ = seed * 2654435761U + 7777U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  inten_.assign(SkinGeo::CELLS, 0);
  holo_dirs();
  basis();
}

void stable_basis(const float up[3], int &helper, float e1[3], float e2[3]) {
  if (std::fabs(up[helper]) > 0.85f) {  // fast parallel: andere Hilfsachse, die am wenigsten parallel ist
    int k = 0;
    for (int i = 1; i < 3; i++) if (std::fabs(up[i]) < std::fabs(up[k])) k = i;
    helper = k;
  }
  float h[3] = {0, 0, 0};
  h[helper] = 1.0f;
  const float d = dot3(h, up);
  for (int i = 0; i < 3; i++) e1[i] = h[i] - d * up[i];
  norm3(e1);
  cross3(up, e1, e2);
}

void HoloBase::basis() { stable_basis(up_, helper_, e1_, e2_); }

int HoloBase::lit() const {
  int n = 0;
  for (uint8_t v : inten_) n += v != 0;
  return n;
}

void HoloBase::plot(const float d[3], int v, bool spread) {
  int face;
  float p[3];
  if (!project_dir(d, face, p)) return;
  const int c = skin_.cell_of(p, face);
  if (v > inten_[c]) inten_[c] = (uint8_t)std::min(v, 255);
  if (spread) {
    int nb[4];
    skin_.neighbors4(c, nb);
    const int w = v * 2 / 5;
    for (int k = 0; k < 4; k++) if (w > inten_[nb[k]]) inten_[nb[k]] = (uint8_t)w;
  }
}

void HoloBase::line3(const float a[3], const float b[3], int v0, int v1, float step) {
  const float dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2];
  const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
  int n = (int)std::ceil(len / step);
  if (n < 1) n = 1;
  if (n > 200) n = 200;
  for (int i = 0; i <= n; i++) {
    const float f = (float)i / (float)n;
    const float p[3] = {a[0] + dx * f, a[1] + dy * f, a[2] + dz * f};
    plot(p, (int)(v0 + (v1 - v0) * f));
  }
}

void HoloBase::fx(float dt) {
  // Flackern: seltene kurze Einbrueche der Helligkeit, sonst leichtes Zittern
  flick_wait_ -= dt;
  if (flick_wait_ <= 0) { flick_t_ = 0.04f + 0.10f * rnd(); flick_wait_ = 1.5f + 5.0f * rnd(); }
  if (flick_t_ > 0) { flick_t_ -= dt; flick_ = 0.50f + 0.30f * rnd(); }
  else flick_ = 0.93f + 0.07f * rnd();
  // Stoerung: ein waagerechter Streifen (in der Hoehe) verrutscht kurz seitlich
  glitch_wait_ -= dt;
  if (glitch_t_ > 0) glitch_t_ -= dt;
  if (glitch_wait_ <= 0) {
    glitch_t_ = 0.12f + 0.18f * rnd();
    glitch_h0_ = -0.9f + 1.6f * rnd();
    glitch_w_ = 0.05f + 0.12f * rnd();
    glitch_shift_ = (rnd() < 0.5f ? -1 : 1) * (2 + (int)(rbits() % 5));
    glitch_wait_ = 3.0f + 6.0f * rnd();
  }
}

void HoloBase::update(uint32_t dt_ms) {
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  t_ += dt;
  update_up();
  basis();
  fx(dt);
  tick(dt);
}

void HoloBase::render(Frame &f) {
  std::fill(inten_.begin(), inten_.end(), 0);
  draw();
  f.clear();
  uint8_t *out = f.raw();
  const float *dirs = holo_dirs().d.data();
  const float hb = std::fmod(t_ * 0.22f, 2.4f) - 1.2f;  // Hoehe des durchlaufenden hellen Balkens
  const int scan_phase = (int)(t_ * 2.0f);
  const bool gl = glitch_t_ > 0;
  const float chroma = gl ? 0.9f : 0.32f;
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const int base = fc << 12;
    auto shade = [&](int u, int v, uint8_t *p) {
      const int row = base | (v << 6);
      int ur = u;
      const float *w = dirs + 3 * (size_t)(row | u);
      const float h = w[0] * up_[0] + w[1] * up_[1] + w[2] * up_[2];
      bool shifted = false;
      if (gl && std::fabs(h - glitch_h0_) < glitch_w_) { ur = std::max(0, std::min(63, u + glitch_shift_)); shifted = true; }
      const int val = inten_[row | ur];
      const int vl = inten_[row | std::max(0, ur - 1)], vr = inten_[row | std::min(63, ur + 1)];
      if (!(val | vl | vr) && !shifted) return;
      const int sl = ((int)std::floor(h * 34.0f) + scan_phase) & 1;  // feine Scanlines, wandern langsam
      const float bar = std::max(0.0f, 1.0f - std::fabs(h - hb) / 0.10f);
      const float k = flick_ * (sl ? 1.0f : 0.80f) * (1.0f + 1.2f * bar) * (shifted ? 1.25f : 1.0f);
      const float lum = (float)val * k;
      float r = 0.20f * lum + chroma * 0.9f * (float)vl * k;
      float g = 0.85f * lum;
      float b = 1.00f * lum + chroma * 0.45f * (float)vr * k;
      const float white = std::max(0.0f, lum - 200.0f) * 1.2f;  // heisse Kanten werden weiss
      p[0] = to8(r + white);
      p[1] = to8(g + white);
      p[2] = to8(b + white);
    };
    SKIN_FACE_LOOP(m, { shade(u, v, p); });
  }
}

// ------------------------------------------------------------------------ Erde

HoloEarth::HoloEarth(const CubeLayout &layout, uint32_t seed) : HoloBase(layout, seed) {
  land_.assign(SkinGeo::CELLS, 0);
  edge_.assign(SkinGeo::CELLS, 0);
  for (int c = 0; c < SkinGeo::CELLS; c++) {
    const int f = c >> 12, v = (c >> 6) & 63, u = c & 63;
    int cnt = 0;
    for (int s = 0; s < 4; s++) {
      float p[3];
      skin_.place(f, (float)u + ((s & 1) ? 0.25f : -0.25f), (float)v + ((s & 2) ? 0.25f : -0.25f), p);
      norm3(p);
      cnt += land_at(std::asin(p[2]) * 180.0f / kPi, std::atan2(p[1], p[0]) * 180.0f / kPi);
    }
    land_[c] = (uint8_t)std::min(255, cnt * 64);
  }
  for (int c = 0; c < SkinGeo::CELLS; c++) {
    if (land_[c] < 128) continue;
    int nb[4];
    skin_.neighbors4(c, nb);
    for (int k = 0; k < 4; k++) if (land_[nb[k]] < 128) { edge_[c] = 255; break; }
  }
}

bool HoloEarth::land_at(float lat_deg, float lon_deg) const {
  const int x = std::max(0, std::min(kEarthW - 1, (int)((lon_deg + 180.0f) / 360.0f * kEarthW)));
  const int y = std::max(0, std::min(kEarthH - 1, (int)((90.0f - lat_deg) / 180.0f * kEarthH)));
  const int i = y * kEarthW + x;
  return (kEarthBits[i >> 3] >> (7 - (i & 7))) & 1;
}

bool HoloEarth::land_dir(const float d[3]) const {
  int face;
  float p[3];
  if (!project_dir(d, face, p)) return false;
  return land_[skin_.cell_of(p, face)] >= 128;
}

float HoloEarth::land_fraction() const {
  int n = 0;
  for (uint8_t v : land_) n += v >= 128;
  return (float)n / (float)SkinGeo::CELLS;
}

int HoloEarth::edge_cells() const {
  int n = 0;
  for (uint8_t v : edge_) n += v != 0;
  return n;
}

void HoloEarth::draw() {
  const float cs = std::cos(spin_), sn = std::sin(spin_);
  float ex[3], ey[3];
  for (int i = 0; i < 3; i++) { ex[i] = cs * e1_[i] + sn * e2_[i]; ey[i] = -sn * e1_[i] + cs * e2_[i]; }
  // Gitternetz: Breitenkreise bei 0, +-30, +-60 Grad; Laengenkreise alle 30 Grad (sechs Ebenen durch die Achse)
  static const float kLat[5] = {-60, -30, 0, 30, 60};
  float lat_s[5], lat_c[5], mer_c[6], mer_s[6];
  for (int i = 0; i < 5; i++) { lat_s[i] = std::sin(kLat[i] * kPi / 180.0f); lat_c[i] = std::cos(kLat[i] * kPi / 180.0f); }
  for (int j = 0; j < 6; j++) { mer_c[j] = std::cos(j * 30.0f * kPi / 180.0f); mer_s[j] = std::sin(j * 30.0f * kPi / 180.0f); }
  const float line_w = 0.026f;  // Linienbreite (Bogenmass)
  const float *dirs = holo_dirs().d.data();
  for (int c = 0; c < SkinGeo::CELLS; c++) {
    const float *w = dirs + 3 * (size_t)c;
    const float dx = dot3(w, ex), dy = dot3(w, ey), dz = dot3(w, up_);
    // Zelle der Erdkarte (Wuerfelkarte in Erdkoordinaten)
    const float ax = std::fabs(dx), ay = std::fabs(dy), az = std::fabs(dz);
    int a = 0;
    float mx = ax;
    if (ay > mx) { mx = ay; a = 1; }
    if (az > mx) { mx = az; a = 2; }
    const float d3[3] = {dx, dy, dz};
    float p[3];
    const float s = 1.0f / std::max(mx, 1e-6f);
    for (int i = 0; i < 3; i++) p[i] = d3[i] * s;
    p[a] = d3[a] > 0 ? 1.0f : -1.0f;
    const int face = a + (d3[a] > 0 ? 0 : 3);
    const int tc = skin_.cell_of(p, face);
    int val = 0;
    if (land_[tc] >= 128) val = (((c & 63) ^ ((c >> 6) & 63)) & 1) ? 95 : 55;  // Land: gepunktete Flaeche
    if (edge_[tc]) val = 235;                                                    // Kueste
    // Gitternetz
    int grid = 0;
    for (int i = 0; i < 5; i++) {
      if (std::fabs(dz - lat_s[i]) < line_w * lat_c[i] * 0.8f + 0.004f) { grid = 125; break; }
    }
    if (!grid) {
      const float cl = std::sqrt(std::max(0.0f, 1.0f - dz * dz));
      for (int j = 0; j < 6; j++) {
        if (std::fabs(-mer_s[j] * dx + mer_c[j] * dy) < line_w * cl * 0.8f + 0.004f) { grid = 125; break; }
      }
    }
    if (grid > val) val = grid;
    inten_[c] = (uint8_t)val;
  }
}

// ------------------------------------------------------------------------ Formen

HoloShapes::HoloShapes(const CubeLayout &layout, uint32_t seed) : HoloBase(layout, seed) {
  // 0: Pyramide (quadratische Grundflaeche), mit drei Schnittkonturen
  {
    const float hb = 0.5f, y0 = -0.45f, y1 = 0.62f;
    const float B[4][3] = {{-hb, y0, -hb}, {hb, y0, -hb}, {hb, y0, hb}, {-hb, y0, hb}};
    const float T[3] = {0, y1, 0};
    for (int i = 0; i < 4; i++) {
      add(0, B[i], B[(i + 1) % 4]);
      add(0, B[i], T);
      dots_[0].insert(dots_[0].end(), B[i], B[i] + 3);
    }
    dots_[0].insert(dots_[0].end(), T, T + 3);
    for (int k = 1; k <= 3; k++) {
      const float y = y0 + (y1 - y0) * (float)k / 4.4f;
      const float sc = (y1 - y) / (y1 - y0);
      float C[4][3];
      for (int i = 0; i < 4; i++) { C[i][0] = B[i][0] * sc; C[i][1] = y; C[i][2] = B[i][2] * sc; }
      for (int i = 0; i < 4; i++) add(0, C[i], C[(i + 1) % 4], 0.55f);
    }
  }
  // 1: Ikosaeder mit kleinerem Ikosaeder darin
  {
    const float phi = 1.61803399f;
    float V[12][3] = {{0, 1, phi}, {0, -1, phi}, {0, 1, -phi}, {0, -1, -phi}, {1, phi, 0}, {-1, phi, 0},
                      {1, -phi, 0}, {-1, -phi, 0}, {phi, 0, 1}, {-phi, 0, 1}, {phi, 0, -1}, {-phi, 0, -1}};
    for (auto &v : V) { norm3(v); for (int i = 0; i < 3; i++) v[i] *= 0.62f; }
    float dmin = 1e9f;
    for (int i = 0; i < 12; i++)
      for (int j = i + 1; j < 12; j++) {
        const float d[3] = {V[i][0] - V[j][0], V[i][1] - V[j][1], V[i][2] - V[j][2]};
        dmin = std::min(dmin, std::sqrt(dot3(d, d)));
      }
    for (int i = 0; i < 12; i++) {
      dots_[1].insert(dots_[1].end(), V[i], V[i] + 3);
      for (int j = i + 1; j < 12; j++) {
        const float d[3] = {V[i][0] - V[j][0], V[i][1] - V[j][1], V[i][2] - V[j][2]};
        if (std::sqrt(dot3(d, d)) < dmin * 1.01f) {
          add(1, V[i], V[j]);
          float a[3], b[3];
          for (int k = 0; k < 3; k++) { a[k] = V[i][k] * 0.45f; b[k] = V[j][k] * 0.45f; }
          add(1, a, b, 0.5f);
        }
      }
    }
  }
  // 2: DNA-Doppelhelix mit Sprossen
  {
    const int N = 90;
    float prev[2][3] = {};
    for (int i = 0; i <= N; i++) {
      const float y = -0.65f + 1.3f * (float)i / (float)N;
      const float ang = 2.0f * kPi * 2.2f * (float)i / (float)N;
      float cur[2][3];
      for (int s = 0; s < 2; s++) {
        cur[s][0] = 0.30f * std::cos(ang + s * kPi);
        cur[s][1] = y * 1.25f;
        cur[s][2] = 0.30f * std::sin(ang + s * kPi);
        if (i > 0) add(2, prev[s], cur[s]);
      }
      if (i % 5 == 0) {
        add(2, cur[0], cur[1], 0.6f);
        for (int s = 0; s < 2; s++) dots_[2].insert(dots_[2].end(), cur[s], cur[s] + 3);
      }
      std::memcpy(prev, cur, sizeof prev);
    }
  }
}

void HoloShapes::add(int s, const float a[3], const float b[3], float w) {
  Seg g;
  for (int i = 0; i < 3; i++) { g.a[i] = a[i]; g.b[i] = b[i]; }
  g.w = w;
  segs_[s].push_back(g);
}

const char *HoloShapes::status() const {
  static const char *names[kShapes] = {"Pyramide", "Ikosaeder", "DNA-Doppelhelix"};
  return names[shape_];
}

void HoloShapes::tick(float dt) {
  shape_t_ += dt;
  if (shape_t_ >= kShapeTime) { shape_t_ -= kShapeTime; shape_ = (shape_ + 1) % kShapes; }
}

void HoloShapes::draw_copy(float phi, float spin, float fade) {
  const float D = 1.45f;
  const float el = 0.12f * std::sin(t_ * 0.3f);
  // Mittelpunkt des Objekts: waagerecht um die Hoehenachse kreisend, leicht gehoben
  float C[3];
  for (int i = 0; i < 3; i++)
    C[i] = D * (std::cos(el) * (std::cos(phi) * e1_[i] + std::sin(phi) * e2_[i]) + std::sin(el) * up_[i]);
  // Achsen des Objekts: Y = Hoehe (leicht taumelnd), X/Z drehen sich um Y
  float Y[3];
  for (int i = 0; i < 3; i++) Y[i] = up_[i] + 0.20f * (std::cos(t_ * 0.7f) * e1_[i] + std::sin(t_ * 0.7f) * e2_[i]);
  norm3(Y);
  float a[3], b[3];
  const float d = dot3(e1_, Y);
  for (int i = 0; i < 3; i++) a[i] = e1_[i] - d * Y[i];
  norm3(a);
  cross3(Y, a, b);
  float X[3], Z[3];
  for (int i = 0; i < 3; i++) { X[i] = std::cos(spin) * a[i] + std::sin(spin) * b[i]; }
  cross3(Y, X, Z);
  const float scale = 1.15f * (0.55f + 0.45f * smooth01(fade * 1.6f));
  const float bright = fade < 1.0f ? fade * (0.45f + 0.55f * rnd()) : 1.0f;  // beim Einblenden flackernd
  auto world = [&](const float p[3], float o[3]) {
    for (int i = 0; i < 3; i++) o[i] = C[i] + scale * (p[0] * X[i] + p[1] * Y[i] + p[2] * Z[i]);
  };
  // Tiefe: naeher am Mittelpunkt (vorn von innen gesehen) heller
  auto cue = [&](const float w[3], float wt) {
    const float r = std::sqrt(dot3(w, w));
    return clampf(1.0f - 0.45f * (r - (D - 0.7f)) / 1.4f, 0.35f, 1.0f) * wt * bright;
  };
  for (const Seg &s : segs_[shape_]) {
    float wa[3], wb[3];
    world(s.a, wa);
    world(s.b, wb);
    line3(wa, wb, (int)(215.0f * cue(wa, s.w)), (int)(215.0f * cue(wb, s.w)), 0.03f);
  }
  const std::vector<float> &dt = dots_[shape_];
  for (size_t i = 0; i + 2 < dt.size(); i += 3) {
    float w[3];
    world(&dt[i], w);
    const int v = (int)(255.0f * cue(w, 1.0f));
    plot(w, v);
    int face;
    float p[3];
    if (project_dir(w, face, p)) {  // helle 3x3-Marke
      int nb[4];
      const int c = skin_.cell_of(p, face);
      skin_.neighbors4(c, nb);
      for (int k = 0; k < 4; k++) inten_[nb[k]] = (uint8_t)std::max<int>(inten_[nb[k]], v);
    }
  }
}

void HoloShapes::draw() {
  const float ph = shape_t_;
  const float fade = std::min(1.0f, std::min(ph, kShapeTime - ph) / 0.9f);
  draw_copy(t_ * 0.18f, t_ * 0.8f, fade);
  draw_copy(t_ * 0.18f + kPi, t_ * 0.8f + 1.9f, fade);
}

// ------------------------------------------------------------------------ Gitterboden

HoloGrid::HoloGrid(const CubeLayout &layout, uint32_t seed) : HoloBase(layout, seed) {}

void HoloGrid::draw() {
  const float *dirs = holo_dirs().d.data();
  const float H = 0.5f;      // Hoehe des Bodens unter dem Mittelpunkt
  const float S = 0.40f;     // Rasterweite
  const float scroll = t_ * 0.30f;
  const float N = 36.0f;     // Datenstroeme rund um den Wuerfel
  for (int c = 0; c < SkinGeo::CELLS; c++) {
    const float *w = dirs + 3 * (size_t)c;
    const float wu = dot3(w, up_);
    float val = 0.0f;
    if (wu < -0.03f) {
      // Boden: Strahl trifft die Ebene in Tiefe H
      const float t = H / -wu;
      const float x = dot3(w, e1_) * t, z = dot3(w, e2_) * t + scroll;
      const float gx = x / S, gz = z / S;
      const float ix = std::floor(gx + 0.5f), iz = std::floor(gz + 0.5f);
      const float dxl = std::fabs(gx - ix) * S, dzl = std::fabs(gz - iz) * S;
      const float thr = 0.018f * (0.5f + t);
      const float fade = clampf(1.25f - t * 0.13f, 0.0f, 1.0f);
      float v = 0.0f;
      if (dxl < thr) {  // Linie in Richtung z: Datenpaket laeuft darauf
        const uint32_t hh = hash32((uint32_t)((int)ix + 5000) * 2654435761u);
        const float q = frac(z / 3.0f - t_ * (0.5f + 0.9f * ((hh >> 4) & 255) / 255.0f) + ((hh >> 12) & 1023) / 1023.0f);
        v = std::max(v, 150.0f * (1.0f - dxl / thr));
        if (q < 0.10f) v = std::max(v, 255.0f * (1.0f - q / 0.10f));
      }
      if (dzl < thr) {
        const uint32_t hh = hash32((uint32_t)((int)iz + 9000) * 2246822519u);
        const float q = frac(x / 3.0f + t_ * (0.5f + 0.9f * ((hh >> 4) & 255) / 255.0f) + ((hh >> 12) & 1023) / 1023.0f);
        v = std::max(v, 150.0f * (1.0f - dzl / thr));
        if (q < 0.10f) v = std::max(v, 255.0f * (1.0f - q / 0.10f));
      }
      val = v * fade;
    }
    // Horizont: leuchtende Linie rund um den Wuerfel
    if (std::fabs(wu) < 0.03f) val = std::max(val, 190.0f * (1.0f - std::fabs(wu) / 0.03f));
    if (wu > 0.04f) {
      // Datenstroeme: senkrechte Saeulen auf einem Zylinder, daran fallen Pakete
      const float hxz = std::sqrt(std::max(1e-4f, 1.0f - wu * wu));
      const float y = wu * 0.9f / hxz;
      const float th = fast_atan2(dot3(w, e2_), dot3(w, e1_));
      const float cf = (th + kPi) * (N / (2.0f * kPi));
      const int col = (int)cf;
      const float fc = cf - (float)col;
      if (std::fabs(fc - 0.5f) < 0.16f) {
        const uint32_t hh = hash32((uint32_t)(col + 77) * 2654435761u + 13u);
        if ((hh & 7) != 0) {
          const float sp = 0.4f + 1.4f * ((hh >> 3) & 255) / 255.0f;
          const float s = frac(y * 1.1f + t_ * sp + ((hh >> 11) & 1023) / 1023.0f);
          float v = 45.0f;
          if (s < 0.5f) v += 210.0f * (1.0f - s * 2.0f);
          val = std::max(val, v * clampf(1.0f - y * 0.28f, 0.0f, 1.0f) * clampf((wu - 0.04f) / 0.10f, 0.0f, 1.0f));
        }
      }
    }
    inten_[c] = (uint8_t)std::min(255.0f, val);
  }
}

}  // namespace cube
