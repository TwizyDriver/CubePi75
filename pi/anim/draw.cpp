#include "draw.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "life.h"

namespace cube {

namespace {

constexpr float kTwoPi = 6.28318530718f;

// Drehung um die Raumdiagonale (1,1,1)
void rot_diag(const float v[3], float c, float s, float out[3]) {
  const float k = 0.57735027f;
  float kv = k * (v[0] + v[1] + v[2]);
  float cr[3] = {k * (v[2] - v[1]), k * (v[0] - v[2]), k * (v[1] - v[0])};  // k x v
  for (int i = 0; i < 3; i++) out[i] = v[i] * c + cr[i] * s + k * kv * (1.0f - c);
}

void deposit_dot(const SkinGeo &sk, TrailField &tf, const float d[3], int inten, uint8_t hue, bool spread, bool wide = false) {
  int face;
  float p[3];
  if (!project_dir(d, face, p)) return;
  int c = sk.cell_of(p, face);
  tf.deposit(c, inten, hue);
  if (spread) {
    int nb[4];
    sk.neighbors4(c, nb);
    for (int k = 0; k < 4; k++) tf.deposit(nb[k], inten * 2 / 5, hue);
  }
  if (wide) {  // zweiter Ring: dickerer Strich
    int nb[4];
    sk.neighbors4(c, nb);
    for (int k = 0; k < 4; k++) {
      int n2[4];
      sk.neighbors4(nb[k], n2);
      for (int j = 0; j < 4; j++) tf.deposit(n2[j], inten / 5, hue);
    }
  }
}

void render_trails(Frame &f, const PanelMap *pm, const TrailField &tf, const uint8_t (*pal)[3]) {
  uint8_t *out = f.raw();
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm[fc];
    const uint8_t *t = tf.inten + (fc << 12), *hu = tf.hue + (fc << 12);
    SKIN_FACE_LOOP(m, {
      int k = (v << 6) | u;
      int val = t[k];
      const uint8_t *c = pal[hu[k]];
      p[0] = (uint8_t)(c[0] * val >> 8);
      p[1] = (uint8_t)(c[1] * val >> 8);
      p[2] = (uint8_t)(c[2] * val >> 8);
    });
  }
}

}  // namespace

bool project_dir(const float d[3], int &face, float p[3]) {
  float ax = std::fabs(d[0]), ay = std::fabs(d[1]), az = std::fabs(d[2]);
  int a = 0;
  float m = ax;
  if (ay > m) { m = ay; a = 1; }
  if (az > m) { m = az; a = 2; }
  if (m < 1e-6f) return false;
  face = a + (d[a] > 0 ? 0 : 3);
  float s = 1.0f / m;
  for (int i = 0; i < 3; i++) p[i] = d[i] * s;
  p[a] = d[a] > 0 ? 1.0f : -1.0f;
  return true;
}

// ------------------------------------------------------------------- Spirograph

Spirograph::Spirograph(const CubeLayout &layout, uint32_t seed) {
  rng_ = seed * 2654435761U + 6161U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  reshuffle(seed);
}

bool Spirograph::ensure() {
  bool fresh;
  uint8_t *m = life_pool_acquire(this, fresh);
  if (!m) return false;
  tf_.inten = m;
  tf_.hue = m + SkinGeo::CELLS;
  return true;
}

void Spirograph::reshuffle(uint32_t seed) {
  rng_ ^= seed * 747796405U + 2891336453U;
  if (!rng_) rng_ = 1;
  for (int i = 0; i < kPens; i++) {
    a_[i] = 1.1f + rnd() * 1.4f;         // Umlauf um die Achse (rad/s)
    b_[i] = 2.4f + rnd() * 3.0f;         // Pendeln der Breite
    th0_[i] = 0.9f + rnd() * 0.6f;       // mittlere Breite
    th1_[i] = 0.35f + rnd() * 0.5f;      // Auslenkung
    ph_[i] = rnd() * kTwoPi;
  }
  decay_s_ = 11.0f + rnd() * 4.0f;
  if (ensure()) tf_.clear();
}

void Spirograph::pen_dir(int i, double t, float d[3]) const {
  float az = a_[i] * (float)std::fmod(t, 1000.0) + ph_[i];
  float th = th0_[i] + th1_[i] * std::sin(b_[i] * (float)std::fmod(t, 1000.0) + ph_[i] * 0.7f);
  float st = std::sin(th);
  float v[3] = {st * std::cos(az), st * std::sin(az), std::cos(th)};
  float ang = spin_;
  rot_diag(v, std::cos(ang), std::sin(ang), d);
}

void Spirograph::update(uint32_t dt_ms) {
  if (!ensure()) return;
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  tf_.decay(std::exp(-dt / decay_s_));
  const int kSub = 24;
  const float h = dt / kSub;
  for (int s = 0; s < kSub; s++) {
    t_ += h;
    spin_ = (float)std::fmod(t_ * 0.11, (double)kTwoPi);
    for (int i = 0; i < kPens; i++) {
      float d[3];
      pen_dir(i, t_, d);
      uint8_t hue = (uint8_t)((int)(t_ * 14.0) + i * 51);
      deposit_dot(skin_, tf_, d, 255, hue, true, true);
      drawn_++;
    }
  }
}

void Spirograph::render(Frame &f) {
  if (!ensure()) return;
  render_trails(f, pm_, tf_, hp_.c);
}

// ------------------------------------------------------------------- Attraktor

Attractor::Attractor(const CubeLayout &layout, uint32_t seed) {
  rng_ = seed * 2654435761U + 6262U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  pt_ = (P *)life_alloc(sizeof(P) * kParticles, false);
  init_kind(0);
  ensure();
}

Attractor::~Attractor() { life_free(pt_); }

bool Attractor::ensure() {
  bool fresh;
  uint8_t *m = life_pool_acquire(this, fresh);
  if (!m) return false;
  tf_.inten = m;
  tf_.hue = m + SkinGeo::CELLS;
  return true;
}

const char *Attractor::status() const {
  static const char *n[] = {"Thomas", "Lorenz", "Aizawa"};
  return n[kind_ % 3];
}

void Attractor::deriv(const float x[3], float d[3]) const {
  switch (kind_) {
    case Thomas: {
      const float b = 0.19f;
      d[0] = std::sin(x[1]) - b * x[0];
      d[1] = std::sin(x[2]) - b * x[1];
      d[2] = std::sin(x[0]) - b * x[2];
      break;
    }
    case Lorenz: {
      const float sg = 10.0f, rho = 28.0f, be = 8.0f / 3.0f;
      d[0] = sg * (x[1] - x[0]);
      d[1] = x[0] * (rho - x[2]) - x[1];
      d[2] = x[0] * x[1] - be * x[2];
      break;
    }
    default: {  // Aizawa
      const float a = 0.95f, b = 0.7f, c = 0.6f, dd = 3.5f, e = 0.25f, ff = 0.1f;
      d[0] = (x[2] - b) * x[0] - dd * x[1];
      d[1] = dd * x[0] + (x[2] - b) * x[1];
      d[2] = c + a * x[2] - x[2] * x[2] * x[2] / 3.0f - (x[0] * x[0] + x[1] * x[1]) * (1.0f + e * x[2]) + ff * x[2] * x[0] * x[0] * x[0];
      break;
    }
  }
}

void Attractor::init_kind(int k) {
  kind_ = k;
  kind_t_ = 0;
  switch (k) {
    case Thomas: dt_int_ = 0.12f; centre_[0] = centre_[1] = centre_[2] = 0; break;
    case Lorenz: dt_int_ = 0.012f; centre_[0] = 0; centre_[1] = 0; centre_[2] = 25.0f; break;
    default: dt_int_ = 0.025f; centre_[0] = 0; centre_[1] = 0; centre_[2] = 0.0f; break;
  }
  if (!pt_) return;
  for (int i = 0; i < kParticles; i++) {
    for (int c = 0; c < 3; c++) pt_[i].x[c] = (rnd() - 0.5f) * (k == Lorenz ? 12.0f : 2.0f);
    if (k == Lorenz) pt_[i].x[2] += 25.0f;
  }
  for (int s = 0; s < 400; s++)  // einschwingen, bis die Wolke auf dem Attraktor liegt
    for (int i = 0; i < kParticles; i++) {
      float d[3];
      deriv(pt_[i].x, d);
      for (int c = 0; c < 3; c++) pt_[i].x[c] += d[c] * dt_int_;
    }
}

float Attractor::max_abs() const {
  float m = 0;
  if (pt_) for (int i = 0; i < kParticles; i++) for (int c = 0; c < 3; c++) m = std::max(m, std::fabs(pt_[i].x[c]));
  return m;
}

void Attractor::reshuffle(uint32_t seed) {
  rng_ ^= seed * 747796405U + 2891336453U;
  if (!rng_) rng_ = 1;
  init_kind((int)(rbits() % KINDS));
  hue_base_ = (uint8_t)(rbits() & 255);
  if (ensure()) tf_.clear();
}

void Attractor::update(uint32_t dt_ms) {
  if (!ensure() || !pt_) return;
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  t_ += dt;
  kind_t_ += dt;
  if (kind_t_ > 28.0f) { init_kind((kind_ + 1) % KINDS); hue_base_ = (uint8_t)(hue_base_ + 70); tf_.clear(); }
  angle_ = (float)std::fmod(angle_ + dt * 0.13f, kTwoPi);
  tf_.decay(std::exp(-dt / 0.9f));
  const float c = std::cos(angle_), s = std::sin(angle_);
  const int sub = 3;
  for (int st = 0; st < sub; st++) {
    for (int i = 0; i < kParticles; i++) {
      float d[3];
      deriv(pt_[i].x, d);
      for (int k = 0; k < 3; k++) pt_[i].x[k] += d[k] * dt_int_ * (dt * 30.0f / sub);
      if (!(std::fabs(pt_[i].x[0]) < 1e4f)) for (int k = 0; k < 3; k++) pt_[i].x[k] = (rnd() - 0.5f) * 2.0f;
    }
  }
  float sc = kind_ == Lorenz ? 1.0f / 22.0f : (kind_ == Thomas ? 1.0f / 3.2f : 1.0f / 1.3f);
  for (int i = 0; i < kParticles; i++) {
    float v[3] = {(pt_[i].x[0] - centre_[0]) * sc, (pt_[i].x[1] - centre_[1]) * sc, (pt_[i].x[2] - centre_[2]) * sc};
    float r[3];
    rot_diag(v, c, s, r);
    float sp[3];
    deriv(pt_[i].x, sp);
    float speed = std::sqrt(sp[0] * sp[0] + sp[1] * sp[1] + sp[2] * sp[2]);
    uint8_t hue = (uint8_t)(hue_base_ + (int)(speed * (kind_ == Lorenz ? 3.0f : 90.0f)) + (i & 15));
    deposit_dot(skin_, tf_, r, 235, hue, true);
  }
}

void Attractor::render(Frame &f) {
  if (!ensure()) return;
  render_trails(f, pm_, tf_, hp_.c);
}

// ------------------------------------------------------------------- Tesserakt

Tesseract::Tesseract(const CubeLayout &layout, uint32_t seed) {
  rng_ = seed * 2654435761U + 6565U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  reshuffle(seed);
}

bool Tesseract::ensure() {
  bool fresh;
  uint8_t *m = life_pool_acquire(this, fresh);
  if (!m) return false;
  tf_.inten = m;
  tf_.hue = m + SkinGeo::CELLS;
  return true;
}

void Tesseract::reshuffle(uint32_t seed) {
  rng_ ^= seed * 747796405U + 2891336453U;
  if (!rng_) rng_ = 1;
  // Die drei W-Ebenen laufen schneller als die drei 3D-Ebenen; Vorzeichen und Tempo werden gewuerfelt.
  static const float base[6] = {0.30f, 0.22f, 0.35f, 0.09f, 0.06f, 0.11f};
  for (int i = 0; i < 6; i++) {
    rate_[i] = base[i] * (0.75f + 0.5f * rnd()) * ((rbits() & 1) ? 1.0f : -1.0f);
    ang_[i] = rnd() * kTwoPi;
  }
  hue_base_ = (uint8_t)(rbits() & 255);
  hue_drift_ = 0;
  if (ensure()) tf_.clear();
}

void Tesseract::pose(float v3[kVerts][3], float w[kVerts]) const {
  // Drehebenen als Achsenpaare: XW, YW, ZW, XY, XZ, YZ (Achsen 0..3 = x, y, z, w)
  static const int ax[6][2] = {{0, 3}, {1, 3}, {2, 3}, {0, 1}, {0, 2}, {1, 2}};
  float cs[6][2];
  for (int k = 0; k < 6; k++) { cs[k][0] = std::cos(ang_[k]); cs[k][1] = std::sin(ang_[k]); }
  const float cd = std::cos(spin_), sd = std::sin(spin_);
  const float dist = 3.2f;  // Abstand des Augpunkts im 4D-Raum (groesser als der Betrag jeder W-Koordinate, max. 2)
  for (int i = 0; i < kVerts; i++) {
    float x[4] = {(i & 1) ? 1.0f : -1.0f, (i & 2) ? 1.0f : -1.0f, (i & 4) ? 1.0f : -1.0f, (i & 8) ? 1.0f : -1.0f};
    for (int k = 0; k < 6; k++) {
      float a = x[ax[k][0]], b = x[ax[k][1]];
      x[ax[k][0]] = a * cs[k][0] - b * cs[k][1];
      x[ax[k][1]] = a * cs[k][1] + b * cs[k][0];
    }
    const float s = dist / (dist - x[3]);
    const float p[3] = {x[0] * s, x[1] * s, x[2] * s};
    rot_diag(p, cd, sd, v3[i]);
    w[i] = x[3];
  }
}

// Strecke von a nach b (3D, vom Mittelpunkt aus gesehen) als Punktkette auf die Haut zeichnen; w = vierte Koordinate an den Enden
void Tesseract::line(const float a[3], const float b[3], float wa, float wb, bool w_edge) {
  const float la = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
  const float lb = std::sqrt(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]);
  if (la < 1e-3f || lb < 1e-3f) return;
  float cosang = (a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) / (la * lb);
  cosang = std::max(-1.0f, std::min(1.0f, cosang));
  const float ang = std::acos(cosang);                       // Winkel zwischen den Enden vom Mittelpunkt aus
  int n = (int)(ang * 75.0f) + 3;                            // ca. 1 Pixel Abstand (Flaechenmitte 32 Pixel je rad, Ecken bis 3x so viel)
  if (n > 220) n = 220;
  for (int i = 0; i <= n; i++) {
    const float u = (float)i / (float)n;
    const float d[3] = {a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u, a[2] + (b[2] - a[2]) * u};
    if (d[0] * d[0] + d[1] * d[1] + d[2] * d[2] < 2.5e-3f) continue;  // Linie geht fast durch den Mittelpunkt: Richtung unbestimmt
    const float w = wa + (wb - wa) * u;
    float depth = (w + 2.0f) * 0.25f;  // 0 = hinten, 1 = vorn
    depth = std::max(0.0f, std::min(1.0f, depth));
    const int inten = 100 + (int)(155.0f * depth);
    const uint8_t hue = (uint8_t)(hue_base_ + (int)(hue_drift_) + (int)(depth * 150.0f) + (w_edge ? 96 : 0));
    deposit_dot(skin_, tf_, d, inten, hue, true);
    drawn_++;
  }
}

void Tesseract::update(uint32_t dt_ms) {
  if (!ensure()) return;
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  const float speed = 1.0f + 2.5f * in_.shake;
  for (int k = 0; k < 6; k++) ang_[k] = (float)std::fmod(ang_[k] + rate_[k] * speed * dt, kTwoPi);
  spin_ = (float)std::fmod(spin_ + 0.11f * dt, kTwoPi);
  hue_drift_ = (float)std::fmod(hue_drift_ + 4.0f * dt, 256.0f);
  tf_.decay(std::exp(-dt / decay_s_));
  float v[kVerts][3], w[kVerts];
  pose(v, w);
  for (int i = 0; i < kVerts; i++)
    for (int c = 0; c < 3; c++) max_abs_ = std::max(max_abs_, std::fabs(v[i][c]));
  for (int i = 0; i < kVerts; i++) {
    for (int bit = 0; bit < 4; bit++) {
      if (i & (1 << bit)) continue;  // jede Kante einmal: Ecke i ohne Bit gegen Ecke i mit Bit
      const int j = i | (1 << bit);
      line(v[i], v[j], w[i], w[j], bit == 3);
    }
  }
  for (int i = 0; i < kVerts; i++) {  // Ecken als hellere, dickere Punkte
    float depth = std::max(0.0f, std::min(1.0f, (w[i] + 2.0f) * 0.25f));
    deposit_dot(skin_, tf_, v[i], 255, (uint8_t)(hue_base_ + (int)hue_drift_ + (int)(depth * 150.0f) + 40), true, true);
  }
}

void Tesseract::render(Frame &f) {
  if (!ensure()) return;
  render_trails(f, pm_, tf_, hp_.c);
}

// ------------------------------------------------------------------- Rauch

Smoke::Smoke(const CubeLayout &layout, uint32_t seed) {
  rng_ = seed * 2654435761U + 6363U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  pt_ = (P *)life_alloc(sizeof(P) * kParticles, false);
  set_palette((int)(rbits() % 3));
  if (pt_)
    for (int i = 0; i < kParticles; i++) { respawn(pt_[i]); pt_[i].age = (uint16_t)(rbits() % pt_[i].life); }
  ensure();
}

Smoke::~Smoke() { life_free(pt_); }

bool Smoke::ensure() {
  bool fresh;
  uint8_t *m = life_pool_acquire(this, fresh);
  if (!m) return false;
  tf_.inten = m;
  tf_.hue = m + SkinGeo::CELLS;
  return true;
}

void Smoke::set_palette(int k) {
  static const ColorStop s0[] = {{0, 255, 230, 170}, {60, 255, 130, 40}, {130, 170, 40, 80}, {200, 80, 40, 120}, {255, 40, 60, 90}};  // Feuerrauch
  static const ColorStop s1[] = {{0, 220, 255, 255}, {70, 60, 210, 230}, {140, 40, 90, 200}, {255, 30, 30, 90}};                        // Geisterrauch
  static const ColorStop s2[] = {{0, 255, 220, 255}, {70, 230, 60, 200}, {150, 110, 30, 190}, {255, 30, 20, 80}};                      // Violett
  pal_idx_ = k;
  if (k == 0) build_palette(pal_, s0, 5, false);
  else if (k == 1) build_palette(pal_, s1, 4, false);
  else build_palette(pal_, s2, 4, false);
}

void Smoke::reshuffle(uint32_t seed) {
  rng_ ^= seed * 747796405U + 2891336453U;
  if (!rng_) rng_ = 1;
  set_palette((int)(rbits() % 3));
  if (ensure()) tf_.clear();
}

void Smoke::respawn(P &q) {
  // tiefste Stelle: unter einigen Zufallspunkten der mit der groessten Schwerkraft-Komponente
  update_up();
  float best = 9, bp[3] = {0, 0, 0};
  int bf = 0;
  for (int k = 0; k < 14; k++) {
    int fc = (int)(rbits() % 6);
    float p[3];
    skin_.place(fc, 1 + rnd() * 62, 1 + rnd() * 62, p);
    float h = p[0] * up_[0] + p[1] * up_[1] + p[2] * up_[2];
    if (h < best) { best = h; bf = fc; for (int i = 0; i < 3; i++) bp[i] = p[i]; }
  }
  q.face = (uint8_t)bf;
  for (int i = 0; i < 3; i++) q.p[i] = bp[i];
  q.age = 0;
  q.life = (uint16_t)(150 + (rbits() % 150));  // 5-10 s bei 30 Bildern/s
}

float Smoke::mean_height() const {
  float s = 0;
  if (!pt_) return 0;
  for (int i = 0; i < kParticles; i++) s += pt_[i].p[0] * up_[0] + pt_[i].p[1] * up_[1] + pt_[i].p[2] * up_[2];
  return s / kParticles / 1.7320508f;
}

void Smoke::update(uint32_t dt_ms) {
  if (!ensure() || !pt_) return;
  update_up();
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  t_ += dt;
  tf_.decay(std::exp(-dt / 0.55f));
  const float gust = 1.0f + in_.shake * 3.0f;
  for (int i = 0; i < kParticles; i++) {
    P &q = pt_[i];
    // Aufwind (entgegen der Schwerkraft) plus verwirbelnder Anteil aus einem 3D-Feld
    float w[3] = {std::sin(q.p[1] * 4.1f + t_ * 0.9f + 1.3f * q.p[2]) + std::cos(q.p[2] * 3.3f - t_ * 0.7f),
                  std::sin(q.p[2] * 4.3f - t_ * 0.8f + 1.1f * q.p[0]) + std::cos(q.p[0] * 3.1f + t_ * 0.6f),
                  std::sin(q.p[0] * 4.7f + t_ * 0.75f + 0.9f * q.p[1]) + std::cos(q.p[1] * 3.7f - t_ * 0.5f)};
    float v[3];
    for (int k = 0; k < 3; k++) v[k] = up_[k] * 0.45f + w[k] * 0.20f * gust;
    float vt[3];
    SkinGeo::tangent(v, q.face, vt);
    float sp = std::sqrt(vt[0] * vt[0] + vt[1] * vt[1] + vt[2] * vt[2]);
    if (sp > 1e-4f) {
      float h[3] = {vt[0] / sp, vt[1] / sp, vt[2] / sp};
      int f = q.face;
      move_on_skin(skin_, q.p, h, f, sp * dt);
      q.face = (uint8_t)f;
    }
    int c = skin_.cell_of(q.p, q.face);
    float life_f = (float)q.age / (float)q.life;
    int inten = (int)((110.0f + 145.0f * (1.0f - life_f)) * (life_f < 0.08f ? life_f * 12.5f : 1.0f));
    uint8_t hue = (uint8_t)(life_f * 255.0f);
    tf_.deposit(c, inten, hue);
    int nb[4];
    skin_.neighbors4(c, nb);
    for (int k = 0; k < 4; k++) tf_.deposit(nb[k], inten * 3 / 5, hue);
    if (++q.age >= q.life) respawn(q);
  }
}

void Smoke::render(Frame &f) {
  if (!ensure()) return;
  render_trails(f, pm_, tf_, pal_);
}

}  // namespace cube
