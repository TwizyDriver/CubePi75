#include "scenes.h"
#include "pad.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace cube {

namespace {

constexpr float kPi = 3.14159265f;

inline float sclamp(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
inline float ssmooth(float a, float b, float x) {
  float t = sclamp((x - a) / (b - a), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}
inline float smix(float a, float b, float k) { return a + (b - a) * k; }

inline uint32_t ihash(int x, int y, int z) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)z * 2147483647u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return h ^ (h >> 16);
}

// Wertrauschen 0..1 mit weichem Verlauf
float vnoise(float x, float y, float z) {
  const float fx0 = std::floor(x), fy0 = std::floor(y), fz0 = std::floor(z);
  const int xi = (int)fx0, yi = (int)fy0, zi = (int)fz0;
  float fx = x - fx0, fy = y - fy0, fz = z - fz0;
  fx = fx * fx * (3.0f - 2.0f * fx);
  fy = fy * fy * (3.0f - 2.0f * fy);
  fz = fz * fz * (3.0f - 2.0f * fz);
  auto h = [&](int dx, int dy, int dz) { return (float)(ihash(xi + dx, yi + dy, zi + dz) >> 8) * (1.0f / 16777216.0f); };
  const float a = smix(smix(h(0, 0, 0), h(1, 0, 0), fx), smix(h(0, 1, 0), h(1, 1, 0), fx), fy);
  const float b = smix(smix(h(0, 0, 1), h(1, 0, 1), fx), smix(h(0, 1, 1), h(1, 1, 1), fx), fy);
  return smix(a, b, fz);
}

inline float expn(float x) { return 1.0f / (1.0f + x + 0.5f * x * x + x * x * x * (1.0f / 6.0f)); }   // exp(-x) fuer x >= 0, grob
inline float mix_(float a, float b, float k) { return a + (b - a) * k; }

const HuePalette &huepal() {
  static const HuePalette p;
  return p;
}

}  // namespace

// ------------------------------------------------------------------ DirTable

DirTable::DirTable() {
  resize((size_t)6 * 4096 * 3);
  FaceVec fv[6];
  face_vectors(fv);
  for (int fc = 0; fc < 6; fc++)
    for (int v = 0; v < FACE; v++)
      for (int u = 0; u < FACE; u++) {
        float q[3];
        for (int k = 0; k < 3; k++) q[k] = fv[fc].p0[k] + fv[fc].ru[k] * u + fv[fc].rv[k] * v;
        const float inv = 1.0f / std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
        float *d = &(*this)[((size_t)fc * 4096 + v * 64 + u) * 3];
        for (int k = 0; k < 3; k++) d[k] = q[k] * inv;
      }
}

// ------------------------------------------------------------------ Splatter

Splatter::Splatter(const CubeLayout &layout) {
  make_panel_maps(layout, pm_);
  face_vectors(fv_);
}

void Splatter::add(Frame &f, const float q[3], float sigma, const float rgb[3], float gain) const {
  uint8_t *out = f.raw();
  const float inv = 1.0f / (SkinGeo::kPitch * SkinGeo::kPitch);
  const int R = (int)(sigma * 2.6f) + 1;
  const float k = -0.5f / (sigma * sigma);
  for (int fc = 0; fc < 6; fc++) {
    const int n = fc % 3;
    const float s = fc < 3 ? 1.0f : -1.0f;
    if (std::fabs(q[n] - s) > 0.05f) continue;
    const FaceVec &g = fv_[fc];
    const float dx = q[0] - g.p0[0], dy = q[1] - g.p0[1], dz = q[2] - g.p0[2];
    const float fu = (dx * g.ru[0] + dy * g.ru[1] + dz * g.ru[2]) * inv;
    const float fv = (dx * g.rv[0] + dy * g.rv[1] + dz * g.rv[2]) * inv;
    const int u0 = std::max(0, (int)std::floor(fu) - R), u1 = std::min(FACE - 1, (int)std::floor(fu) + R + 1);
    const int v0 = std::max(0, (int)std::floor(fv) - R), v1 = std::min(FACE - 1, (int)std::floor(fv) + R + 1);
    const PanelMap &m = pm_[fc];
    for (int v = v0; v <= v1; v++)
      for (int u = u0; u <= u1; u++) {
        const float du = u - fu, dv = v - fv;
        const float w = std::exp(k * (du * du + dv * dv)) * gain;
        if (w < 0.004f) continue;
        uint8_t *p = out + m.base + u * m.du + v * m.dv;
        for (int c = 0; c < 3; c++) {
          const int val = p[c] + (int)(rgb[c] * w);
          p[c] = (uint8_t)(val > 255 ? 255 : val);
        }
      }
  }
}

// ------------------------------------------------------------------ Kantenlauf

EdgeRun::EdgeRun(const CubeLayout &layout, uint32_t seed) : spl_(layout) {
  rng_ = seed * 2654435761U + 977U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  for (int i = 0; i < kRunners; i++) {
    Runner &r = r_[i];
    for (int k = 0; k < 3; k++) r.a[k] = (rbits() & 1) ? 1 : -1;
    const int ax = (int)(rbits() % 3);
    for (int k = 0; k < 3; k++) r.b[k] = r.a[k];
    r.b[ax] = -r.a[ax];
    r.s = rnd();
    r.speed = 0.6f + rnd() * 0.5f;
    r.hue = (uint8_t)(i * 51 + 10);
    float q[3];
    position(r, q);
    for (int k = 0; k < kTrail; k++) for (int c = 0; c < 3; c++) r.trail[k][c] = q[c];
  }
}

void EdgeRun::position(const Runner &r, float q[3]) const {
  for (int i = 0; i < 3; i++) q[i] = r.a[i] + (r.b[i] - r.a[i]) * r.s;
}

void EdgeRun::next_edge(Runner &r) {
  int old_axis = 0;
  for (int k = 0; k < 3; k++) if (r.a[k] != r.b[k]) old_axis = k;
  for (int k = 0; k < 3; k++) r.a[k] = r.b[k];
  flash_[vertex_index(r.a)] = 1.0f;
  int ax = (old_axis + 1 + (int)(rbits() & 1)) % 3;  // eine der beiden anderen Achsen: nie zurueck
  for (int k = 0; k < 3; k++) r.b[k] = r.a[k];
  r.b[ax] = -r.a[ax];
}

void EdgeRun::update(uint32_t dt_ms) {
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  t_ += dt;
  const float boost = 1.0f + 1.8f * sclamp(in_.shake, 0.0f, 1.0f);
  for (Runner &r : r_) {
    r.s += r.speed * boost * dt;
    while (r.s >= 1.0f) { r.s -= 1.0f; next_edge(r); }
    r.acc += dt;
    const float iv = 0.03f / boost;
    int guard = 0;
    while (r.acc >= iv && guard++ < 8) {
      r.acc -= iv;
      for (int k = kTrail - 1; k > 0; k--) std::memcpy(r.trail[k], r.trail[k - 1], sizeof r.trail[k]);
      position(r, r.trail[0]);
    }
  }
  const float dec = std::exp(-dt * 2.2f);
  for (float &f : flash_) f *= dec;
}

void EdgeRun::render(Frame &f) {
  uint8_t *out = f.raw();
  static float glow[32];
  static bool init = false;
  if (!init) { for (int i = 0; i < 32; i++) glow[i] = std::exp(-i * 0.42f); init = true; }
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    SKIN_FACE_LOOP(m, {
      const int d = std::min(std::min(u, 63 - u), std::min(v, 63 - v));
      const float g = d < 32 ? glow[d] : 0.0f;
      p[0] = (uint8_t)(1 + 12 * g);
      p[1] = (uint8_t)(2 + 34 * g);
      p[2] = (uint8_t)(5 + 78 * g);
    });
  }
  const HuePalette &hp = huepal();
  for (const Runner &r : r_) {
    for (int k = 0; k < kTrail; k++) {
      const float age = (float)k / kTrail;
      const float gain = (1.0f - age) * (1.0f - age) * (k == 0 ? 1.3f : 1.0f);
      const float sigma = 3.0f - 1.3f * age;
      const uint8_t *c = hp.c[(r.hue + k * 4) & 255];
      const float rgb[3] = {(float)c[0], (float)c[1], (float)c[2]};
      spl_.add(f, r.trail[k], sigma, rgb, gain);
    }
    const float white[3] = {255, 255, 255};
    spl_.add(f, r.trail[0], 1.6f, white, 0.9f);
  }
  const float ice[3] = {170, 210, 255};
  for (int i = 0; i < 8; i++) {
    if (flash_[i] < 0.03f) continue;
    const float q[3] = {(i & 1) ? 1.0f : -1.0f, (i & 2) ? 1.0f : -1.0f, (i & 4) ? 1.0f : -1.0f};
    spl_.add(f, q, 5.5f, ice, flash_[i] * 0.85f);
  }
}

// ------------------------------------------------------------------ Wuerfeln

namespace {
struct PipLayout { int n; int8_t x[6], y[6]; };
const PipLayout kPips[7] = {
    {0, {}, {}},
    {1, {0}, {0}},
    {2, {-1, 1}, {1, -1}},
    {3, {-1, 0, 1}, {1, 0, -1}},
    {4, {-1, 1, -1, 1}, {-1, -1, 1, 1}},
    {5, {-1, 1, 0, -1, 1}, {-1, -1, 0, 1, 1}},
    {6, {-1, 1, -1, 1, -1, 1}, {-1, -1, 0, 0, 1, 1}},
};
}  // namespace

DiceRoll::DiceRoll(const CubeLayout &layout, uint32_t seed) {
  rng_ = seed * 2654435761U + 313U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  roll();
}

// Die goldene Gewinnerflaeche wird beim Auslaufen des Rollens ausgewuerfelt (kein Lagesensor mehr).
int DiceRoll::top_face() const { return top_; }

void DiceRoll::roll() {
  state_ = 1;
  state_t_ = 0;
  tumble_t_ = 0;
  cool_ = 2.0f;
  auto_t_ = kAutoS;
  result_ = 0;
}

void DiceRoll::settle() {
  int p[3] = {1, 2, 3};
  for (int i = 2; i > 0; i--) std::swap(p[i], p[rbits() % (uint32_t)(i + 1)]);
  for (int i = 0; i < 3; i++) {
    val_[i] = (rbits() & 1) ? 7 - p[i] : p[i];
    val_[i + 3] = 7 - val_[i];
  }
  state_ = 0;
  state_t_ = 0;
  top_ = (int)(rbits() % 6);
  result_ = val_[top_];
}

void DiceRoll::update(uint32_t dt_ms) {
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  t_ += dt;
  if (state_ == 1) {
    state_t_ += dt;
    tumble_t_ += dt;
    const float k = state_t_ / kRollS;
    const float period = 0.05f + 0.4f * k * k;
    if (tumble_t_ >= period) {
      tumble_t_ = 0;
      for (int i = 0; i < 3; i++) {
        tumble_[i] = 1 + (int)(rbits() % 6);
        tumble_[i + 3] = 7 - tumble_[i];
      }
    }
    if (state_t_ >= kRollS) settle();
  } else {
    state_t_ += dt;
    auto_t_ -= dt;
    cool_ -= dt;
    if (in_.pad_on && (in_.pad_press & (kPadMain | kPadSide)) && cool_ <= 0) roll();   // Controller: A/B/X/Y wuerfelt
    else if (auto_t_ <= 0) roll();
  }
}

void DiceRoll::render(Frame &f) {
  uint8_t *out = f.raw();
  const int top = top_face();
  const bool rolling = state_ == 1;
  const float pulse = 0.85f + 0.15f * std::sin(t_ * 4.0f);
  const float shake = rolling ? 1.0f : 0.0f;
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const int v6 = rolling ? tumble_[fc] : val_[fc];
    const PipLayout &pl = kPips[v6 < 1 ? 1 : (v6 > 6 ? 6 : v6)];
    const bool win = !rolling && fc == top;
    float pc[3];
    if (rolling) { pc[0] = 150; pc[1] = 195; pc[2] = 255; }
    else if (win) { pc[0] = 255 * pulse; pc[1] = 200 * pulse; pc[2] = 60 * pulse; }
    else { pc[0] = 225; pc[1] = 220; pc[2] = 205; }
    const float ox = ff_.ox[fc], ax = ff_.ax[fc], bx = ff_.bx[fc], oy = ff_.oy[fc], ay = ff_.ay[fc], by = ff_.by[fc];
    const float jit = shake * 1.2f * std::sin(t_ * 40.0f + fc);
    SKIN_FACE_LOOP(m, {
      const float X = ox + ax * u + bx * v + jit, Y = oy + ay * u + by * v;
      const int edge = std::min(std::min(u, 63 - u), std::min(v, 63 - v));
      float r = win ? 95.0f : 62.0f, g = win ? 14.0f : 5.0f, b = win ? 10.0f : 9.0f;
      if (edge < 3) { r += 40 - edge * 12; g += 8; b += 8; }
      for (int k = 0; k < pl.n; k++) {
        const float dx = X - pl.x[k] * 15.0f, dy = Y - pl.y[k] * 15.0f;
        const float d = std::sqrt(dx * dx + dy * dy);
        const float cov = sclamp(7.0f - d, 0.0f, 1.0f);
        if (cov > 0) { r += (pc[0] - r) * cov; g += (pc[1] - g) * cov; b += (pc[2] - b) * cov; }
        else if (win && d < 11.0f) { const float gl = (11.0f - d) * 0.04f; r += pc[0] * gl * 0.5f; g += pc[1] * gl * 0.4f; }
      }
      p[0] = clamp8i((int)r); p[1] = clamp8i((int)g); p[2] = clamp8i((int)b);
    });
  }
}

// ------------------------------------------------------------------ Himmel

float SkyScene::sun_height(float clock_s) { return sin_turns(clock_s / 86400.0f - 0.25f); }

void SkyScene::sky_colors(float h, float zen[3], float hor[3]) {
  static const float key[5] = {-0.30f, -0.08f, 0.06f, 0.28f, 0.70f};
  static const float Z[5][3] = {{4, 6, 22}, {20, 22, 62}, {45, 60, 130}, {50, 110, 210}, {25, 95, 225}};
  static const float Hh[5][3] = {{10, 14, 40}, {150, 60, 80}, {255, 125, 60}, {255, 195, 130}, {150, 200, 250}};
  if (h <= key[0]) { for (int c = 0; c < 3; c++) { zen[c] = Z[0][c]; hor[c] = Hh[0][c]; } return; }
  if (h >= key[4]) { for (int c = 0; c < 3; c++) { zen[c] = Z[4][c]; hor[c] = Hh[4][c]; } return; }
  int i = 0;
  while (i < 3 && h > key[i + 1]) i++;
  const float k = (h - key[i]) / (key[i + 1] - key[i]);
  for (int c = 0; c < 3; c++) { zen[c] = smix(Z[i][c], Z[i + 1][c], k); hor[c] = smix(Hh[i][c], Hh[i + 1][c], k); }
}

SkyScene::SkyScene(const CubeLayout &layout, uint32_t seed, bool use_weather) : weather_(use_weather), spl_(layout) {
  rng_ = seed * 2654435761U + 4242U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  face_vectors(fv_);
  t_ = rnd() * 100.0f;
  for (Drop &d : drop_) respawn(d, true);
  cloud_.assign((size_t)6 * 32 * 32, 0.0f);
}

// Wolkenfeld auf 32 x 32 je Flaeche (wird beim Zeichnen bilinear vergroessert); Wolken wandern langsam
void SkyScene::compute_clouds() {
  const float ox = t_ * 0.018f, oy = t_ * 0.011f;
  for (int fc = 0; fc < 6; fc++)
    for (int cv = 0; cv < 32; cv++)
      for (int cu = 0; cu < 32; cu++) {
        const float *d = &dir_[((size_t)fc * 4096 + (2 * cv) * 64 + 2 * cu) * 3];
        const float *d2 = &dir_[((size_t)fc * 4096 + (2 * cv + 1) * 64 + 2 * cu + 1) * 3];
        const float dx = 0.5f * (d[0] + d2[0]), dy = 0.5f * (d[1] + d2[1]), dz = 0.5f * (d[2] + d2[2]);
        const float n = 0.65f * vnoise(dx * 2.3f + ox, dy * 2.3f + oy, dz * 2.3f) + 0.35f * vnoise(dx * 5.1f - ox * 1.7f, dy * 5.1f, dz * 5.1f + oy * 1.7f);
        cloud_[((size_t)fc * 32 + cv) * 32 + cu] = n;
      }
}

void SkyScene::respawn(Drop &d, bool anywhere) {
  d.face = (int)(rbits() % 6);
  sk_.place(d.face, 2.0f + rnd() * 60.0f, 2.0f + rnd() * 60.0f, d.p);
  for (int i = 0; i < 3; i++) d.h[i] = 0;
  d.life = (anywhere ? rnd() : 1.0f) * (0.7f + rnd() * 1.3f);
  d.speed = 0.8f + rnd() * 0.4f;
}

void SkyScene::basis() {
  float ref[3] = {0.70710678f, -0.70710678f, 0};
  float dr = SkinGeo::dot(ref, up_);
  if (std::fabs(dr) > 0.97f) { ref[0] = 0; ref[1] = 1; ref[2] = 0; dr = SkinGeo::dot(ref, up_); }
  for (int i = 0; i < 3; i++) e1_[i] = ref[i] - up_[i] * dr;
  SkinGeo::normalize(e1_);
  e2_[0] = up_[1] * e1_[2] - up_[2] * e1_[1];
  e2_[1] = up_[2] * e1_[0] - up_[0] * e1_[2];
  e2_[2] = up_[0] * e1_[1] - up_[1] * e1_[0];
}

void SkyScene::update(uint32_t dt_ms) {
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  t_ += dt;
  update_up();
  basis();
  if (weather_) scene_ = std::max(0, std::min(5, in_.weather)); else scene_ = 0;
  static const float cover_for[6] = {0.22f, 0.62f, 0.90f, 0.82f, 0.95f, 0.50f};
  cover_target_ = weather_ ? cover_for[scene_] : 0.28f + 0.08f * sin_turns(t_ * 0.003f);
  cover_ += (cover_target_ - cover_) * std::min(1.0f, dt * 0.3f);
  cloud_t_ += dt;
  if (cloud_t_ >= 0.12f) { cloud_t_ = 0; compute_clouds(); }
  const float fog_target = scene_ == 5 ? 1.0f : 0.0f;
  fog_ += (fog_target - fog_) * std::min(1.0f, dt * 0.4f);

  // Niederschlag
  n_drops_ = (scene_ == 2 || scene_ == 4) ? kDrops : (scene_ == 3 ? kFlakes : 0);
  const bool snow = scene_ == 3;
  float fall[3];
  for (int i = 0; i < n_drops_; i++) {
    Drop &d = drop_[i];
    d.life -= dt;
    if (d.life <= 0) { respawn(d, false); continue; }
    const float dn[3] = {-up_[0], -up_[1], -up_[2]};
    SkinGeo::tangent(dn, d.face, fall);
    const float sp = (snow ? 0.42f : 2.1f) * d.speed;
    float wob = 0;
    if (snow) wob = 0.16f * sin_turns(t_ * 0.35f + i * 0.137f);
    const int n = d.face % 3;
    float nrm[3] = {0, 0, 0};
    nrm[n] = d.face < 3 ? 1.0f : -1.0f;
    const float perp[3] = {nrm[1] * fall[2] - nrm[2] * fall[1], nrm[2] * fall[0] - nrm[0] * fall[2], nrm[0] * fall[1] - nrm[1] * fall[0]};
    for (int k = 0; k < 3; k++) {
      d.p[k] += fall[k] * sp * dt + perp[k] * wob * dt * 3.0f;
      d.h[k] = fall[k];
    }
    float hh[3] = {fall[0], fall[1], fall[2]};
    sk_.settle(d.p, hh, d.face);
    for (int k = 0; k < 3; k++) d.h[k] = hh[k];
  }
  // Gewitter
  if (scene_ == 4) {
    flash_timer_ -= dt;
    if (flash_timer_ <= 0) { flash_ = 1.0f; flash_timer_ = 3.5f + rnd() * 8.0f; }
  }
  flash_ *= std::exp(-dt * 7.0f);
}

void SkyScene::render(Frame &f) {
  uint8_t *out = f.raw();
  const float clock = in_.clock_s;
  const float h = sun_height(clock);
  float zen[3], hor[3];
  sky_colors(h, zen, hor);
  const float df = ssmooth(-0.12f, 0.3f, h);                 // Tageslicht
  const float night = ssmooth(-0.06f, -0.32f, h);            // Sterne und Mond
  const float twi = std::max(0.0f, 1.0f - std::fabs(h - 0.0f) / 0.28f);
  // Sonne auf ihrer Bahn von Osten (6 Uhr) nach Westen (18 Uhr)
  const float az = kPi * (clock / 3600.0f - 6.0f) / 12.0f;
  const float el = std::asin(sclamp(h, -1.0f, 1.0f)) * 0.92f;
  float S[3];
  for (int i = 0; i < 3; i++) S[i] = std::cos(el) * (std::cos(az) * e1_[i] + std::sin(az) * e2_[i]) + std::sin(el) * up_[i];
  const float storm = scene_ == 4 ? 0.9f : (scene_ == 2 ? 0.6f : (scene_ == 3 ? 0.35f : 0.0f));
  const float cl_day[3] = {245, 248, 255}, cl_night[3] = {28, 32, 48};
  float cloudcol[3];
  for (int c = 0; c < 3; c++) {
    float col = smix(cl_night[c], cl_day[c], df);
    col = smix(col, hor[c] * 1.15f, twi * 0.55f);
    cloudcol[c] = col * (1.0f - 0.52f * storm);
  }
  const float fogcol[3] = {150.0f * (0.2f + 0.8f * df), 156.0f * (0.2f + 0.8f * df), 164.0f * (0.2f + 0.8f * df)};
  const float t = t_;
  static float tt_lut[257];
  static bool lut_init = false;
  if (!lut_init) { for (int i = 0; i <= 256; i++) tt_lut[i] = std::pow(i / 256.0f, 0.6f); lut_init = true; }
  const Up2x &U = up2x();
  const float sunvis = ssmooth(-0.08f, 0.04f, h) * (1.0f - 0.9f * fog_) * (1.0f - 0.8f * cover_ * cover_);
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const float *dirf = &dir_[(size_t)fc * 4096 * 3];
    const float *cl = &cloud_[(size_t)fc * 32 * 32];
    SKIN_FACE_LOOP(m, {
      const float *dd = dirf + (v * 64 + u) * 3;
      const float dx = dd[0], dy = dd[1], dz = dd[2];
      const float e = dx * up_[0] + dy * up_[1] + dz * up_[2];  // Hoehe ueber dem Horizont (-1..1)
      float c[3];
      if (e >= 0) {
        const float tt = tt_lut[(int)(sclamp(e * (1.0f / 0.85f), 0.0f, 1.0f) * 256.0f)];
        for (int k = 0; k < 3; k++) c[k] = smix(hor[k], zen[k], tt);
        // Glut am Horizont in der Daemmerung
        const float band = std::exp(-(e * e) / 0.0064f) * twi * 0.55f;
        for (int k = 0; k < 3; k++) c[k] += hor[k] * band;
        // Sterne
        if (night > 0.02f) {
          const uint32_t hs = ihash(fc, u, v);
          if ((hs & 0x3FF) < 7) {
            const float tw = 0.6f + 0.4f * sin_turns(t * (0.3f + ((hs >> 12) & 3) * 0.1f) + ((hs >> 14) & 255) * (1.0f / 256.0f));
            const float b = night * tw * (1.0f - 0.9f * cover_) * (1.0f - fog_) * 230.0f;
            c[0] += b; c[1] += b; c[2] += b * 0.95f;
          }
        }
        // Sonne
        if (sunvis > 0.01f) {
          const float cs = dx * S[0] + dy * S[1] + dz * S[2];
          const float q = 1.0f - cs;
          if (q < 0.5f) {
            const float core = ssmooth(0.0145f, 0.0100f, q), halo = expn(q * 20.0f) * 0.5f;
            const float warm = ssmooth(0.35f, 0.05f, h);
            const float sr = 255.0f, sg = smix(245.0f, 175.0f, warm), sb = smix(215.0f, 90.0f, warm);
            const float k = (core + halo) * sunvis;
            c[0] += sr * k; c[1] += sg * k; c[2] += sb * k;
          }
        }
        // Mond (gegenueber der Sonne)
        if (night > 0.02f) {
          const float cs = -(dx * S[0] + dy * S[1] + dz * S[2]);
          const float q = 1.0f - cs;
          if (q < 0.2f) {
            const float core = ssmooth(0.0062f, 0.0042f, q), halo = std::exp(-q / 0.02f) * 0.28f;
            const float k = (core + halo) * night * (1.0f - 0.85f * cover_) * (1.0f - fog_);
            c[0] += 225 * k; c[1] += 232 * k; c[2] += 248 * k;
          }
        }
        // Wolken
        const float edgefade = ssmooth(-0.02f, 0.12f, e);
        const float *r0 = cl + U.i0[v] * 32, *r1 = cl + U.i1[v] * 32;
        const float fu = U.w1[u] * 0.25f, fvv = U.w1[v] * 0.25f;
        const float n = mix_(mix_(r0[U.i0[u]], r0[U.i1[u]], fu), mix_(r1[U.i0[u]], r1[U.i1[u]], fu), fvv);
        float dens = ssmooth(1.0f - cover_ - 0.13f, 1.0f - cover_ + 0.13f, n) * edgefade * 0.93f;
        if (cover_ > 0.85f) dens = std::max(dens, (cover_ - 0.85f) * 6.0f * edgefade);   // geschlossene Decke
        const float shade = 1.0f - 0.22f * dens * dens;
        for (int k = 0; k < 3; k++) c[k] = c[k] * (1.0f - dens) + cloudcol[k] * shade * dens;
      } else {
        // Unter dem Horizont: dunkles Wasser mit leichten Wellen
        const float gdepth = std::pow(sclamp(-e, 0.0f, 1.0f), 0.7f);
        const float rip = 0.5f + 0.5f * sin_turns((dx * e1_[0] + dy * e1_[1] + dz * e1_[2]) * 6.0f + t * 0.1f + 0.4f * sin_turns((dx * e2_[0] + dy * e2_[1] + dz * e2_[2]) * 4.0f - t * 0.05f));
        const float rr = 0.85f + 0.3f * rip * rip;
        for (int k = 0; k < 3; k++) c[k] = smix(hor[k] * 0.30f, zen[k] * 0.16f, gdepth) * rr;
        // Spiegelung der Sonne als Glitzern
        if (sunvis > 0.01f) {
          const float se = S[0] * up_[0] + S[1] * up_[1] + S[2] * up_[2];
          float R[3];
          for (int k = 0; k < 3; k++) R[k] = S[k] - 2.0f * up_[k] * se;
          const float q = 1.0f - (dx * R[0] + dy * R[1] + dz * R[2]);
          if (q < 0.3f) {
            const float gl = std::exp(-q / 0.04f) * (0.4f + 0.6f * rip * rip) * sunvis * 0.6f;
            c[0] += 255 * gl; c[1] += 215 * gl; c[2] += 150 * gl;
          }
        }
        // Wolken spiegeln sich schwach
        if (cover_ > 0.5f) {
          const float k = (cover_ - 0.5f) * 0.25f;
          for (int q2 = 0; q2 < 3; q2++) c[q2] = smix(c[q2], cloudcol[q2] * 0.5f, k);
        }
      }
      if (fog_ > 0.01f) {
        const float fk = fog_ * 0.88f;
        for (int k = 0; k < 3; k++) c[k] = smix(c[k], fogcol[k], fk);
      }
      if (flash_ > 0.02f) {
        const float fk = sclamp(flash_, 0.0f, 1.0f) * 0.75f;
        for (int k = 0; k < 3; k++) c[k] += (255.0f - c[k]) * fk * (k == 2 ? 1.0f : 0.92f);
      }
      p[0] = clamp8i((int)c[0]); p[1] = clamp8i((int)c[1]); p[2] = clamp8i((int)c[2]);
    });
  }
  // Regen und Schnee
  if (n_drops_ > 0) {
    const bool snow = scene_ == 3;
    const float dimk = 0.45f + 0.55f * df;
    const float rain_col[3] = {140.0f * dimk, 170.0f * dimk, 235.0f * dimk};
    const float snow_col[3] = {250.0f * dimk, 252.0f * dimk, 255.0f * dimk};
    for (int i = 0; i < n_drops_; i++) {
      const Drop &d = drop_[i];
      if (snow) {
        spl_.add(f, d.p, 1.35f, snow_col, 0.8f);
      } else {
        // Regen: duenne Striche gegen die Fallrichtung
        for (int s2 = 0; s2 < 3; s2++) {
          float q[3];
          for (int k = 0; k < 3; k++) q[k] = d.p[k] - d.h[k] * 0.07f * s2;
          spl_.add(f, q, 0.75f, rain_col, 0.75f - 0.25f * s2);
        }
      }
    }
  }
}

}  // namespace cube
