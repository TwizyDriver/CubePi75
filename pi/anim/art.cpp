#include "art.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "life.h"

namespace cube {

namespace {

constexpr float kTwoPi = 6.28318530718f;

struct SinTab {
  float t[1025];
  SinTab() { for (int i = 0; i <= 1024; i++) t[i] = std::sin(kTwoPi * i / 1024.0f); }
};
const SinTab &sintab() { static const SinTab s; return s; }

// Farbverlaeufe: zyklisch, der letzte Stuetzpunkt geht in den ersten ueber
const ColorStop kPal0[] = {{0, 255, 60, 200}, {50, 255, 190, 60}, {100, 90, 255, 140}, {150, 40, 200, 255}, {200, 140, 90, 255}};
const ColorStop kPal1[] = {{0, 10, 0, 40}, {60, 30, 60, 200}, {120, 120, 230, 255}, {170, 255, 200, 80}, {215, 200, 40, 20}};
const ColorStop kPal2[] = {{0, 0, 20, 30}, {60, 0, 150, 100}, {120, 140, 255, 120}, {180, 20, 120, 200}, {225, 60, 20, 120}};
const ColorStop kPal3[] = {{0, 255, 0, 120}, {64, 120, 0, 255}, {128, 0, 220, 255}, {192, 0, 255, 120}};
const ColorStop kPal4[] = {{0, 40, 0, 60}, {50, 200, 30, 90}, {100, 255, 130, 30}, {150, 255, 230, 120}, {200, 120, 40, 130}};
const ColorStop kPal5[] = {{0, 255, 200, 220}, {64, 200, 220, 255}, {128, 200, 255, 220}, {192, 255, 240, 190}};
const ColorStop kPal6[] = {{0, 5, 10, 30}, {70, 40, 70, 140}, {128, 240, 235, 220}, {180, 200, 150, 60}, {225, 40, 30, 50}};
const ColorStop kPal7[] = {{0, 20, 0, 0}, {80, 160, 10, 0}, {140, 255, 120, 0}, {200, 255, 230, 120}, {235, 90, 10, 10}};

struct PalDef { const ColorStop *st; int n; };
const PalDef kPals[PalFader::kCount] = {{kPal0, 5}, {kPal1, 5}, {kPal2, 5}, {kPal3, 4}, {kPal4, 5}, {kPal5, 4}, {kPal6, 5}, {kPal7, 5}};

inline float smooth01(float x) { x = x < 0 ? 0 : (x > 1 ? 1 : x); return x * x * (3.0f - 2.0f * x); }

}  // namespace

void palette_rgb(int idx, uint8_t out[256][3]) { build_palette(out, kPals[idx].st, kPals[idx].n, true); }

float sin_turns(float x) {
  x -= (float)(int)x;
  if (x < 0) x += 1.0f;
  float y = x * 1024.0f;
  int i = (int)y;
  float fr = y - (float)i;
  const float *t = sintab().t;
  return t[i] + (t[i + 1] - t[i]) * fr;
}

float fast_sqrt(float x) {
  if (x <= 1e-12f) return 0.0f;
  uint32_t i;
  std::memcpy(&i, &x, 4);
  i = 0x5f3759dfu - (i >> 1);
  float y;
  std::memcpy(&y, &i, 4);
  y = y * (1.5f - 0.5f * x * y * y);
  y = y * (1.5f - 0.5f * x * y * y);
  return x * y;
}

void face_vectors(FaceVec out[6]) {
  SkinGeo sk;
  for (int f = 0; f < 6; f++)
    for (int k = 0; k < 3; k++) { out[f].p0[k] = sk.g[f].p0[k]; out[f].ru[k] = sk.g[f].ru[k]; out[f].rv[k] = sk.g[f].rv[k]; }
}

// ------------------------------------------------------------------- PalFader

PalFader::PalFader() {
  mem_ = (uint8_t *)life_alloc(3 * 768, false);
  if (!mem_) return;
  a_ = (uint8_t(*)[3])mem_;
  b_ = (uint8_t(*)[3])(mem_ + 768);
  cur_ = (uint8_t(*)[3])(mem_ + 1536);
  set(0);
}

PalFader::~PalFader() { life_free(mem_); }

void PalFader::set(int idx) {
  if (!mem_) return;
  idx_ = idx;
  build_palette(cur_, kPals[idx].st, kPals[idx].n, true);
  std::memcpy(a_, cur_, 768);
  std::memcpy(b_, cur_, 768);
  k_ = 1.0f;
}

void PalFader::fade_to(int idx, float secs) {
  if (!mem_) return;
  std::memcpy(a_, cur_, 768);
  build_palette(b_, kPals[idx].st, kPals[idx].n, true);
  idx_ = idx;
  k_ = 0;
  rate_ = 1.0f / (secs > 0.05f ? secs : 0.05f);
}

void PalFader::step(float dt) {
  if (!mem_ || k_ >= 1.0f) return;
  k_ += rate_ * dt;
  if (k_ >= 1.0f) { k_ = 1.0f; std::memcpy(cur_, b_, 768); return; }
  int w = (int)(k_ * 256.0f);
  const uint8_t *pa = &a_[0][0], *pb = &b_[0][0];
  uint8_t *pc = &cur_[0][0];
  for (int i = 0; i < 768; i++) pc[i] = (uint8_t)(pa[i] + (((int)pb[i] - (int)pa[i]) * w >> 8));
}

// ------------------------------------------------------------------- Field32

Field32::Field32(const CubeLayout &layout, uint32_t seed) {
  rng_ = seed * 2654435761U + 8081U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  face_vectors(fv_);
  val_ = (uint8_t *)life_alloc(CELLS, false);
  t_ = rnd() * 300.0f;
}

Field32::~Field32() { life_free(val_); }

void Field32::pick_palette(bool fade) {
  int n;
  const int *c = palettes(n);
  int pick = c[rbits() % (uint32_t)n];
  if (n > 1 && pick == pal_.index()) pick = c[(rbits() + 1) % (uint32_t)n];
  if (fade) pal_.fade_to(pick, 5.0f); else pal_.set(pick);
}

void Field32::reshuffle(uint32_t seed) {
  rng_ ^= seed * 747796405U + 2891336453U;
  if (!rng_) rng_ = 1;
  t_ += 50.0 + rnd() * 400.0;
  pick_palette(false);
  pal_timer_ = 35.0f + rnd() * 25.0f;
}

void Field32::update(uint32_t dt_ms) {
  if (!val_) return;
  if (!inited_) { inited_ = true; pick_palette(false); }  // erst hier: palettes() ist in der Basisklasse noch nicht aufrufbar
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  t_ += dt;
  pal_.step(dt);
  pal_timer_ -= dt;
  if (pal_timer_ <= 0) { pal_timer_ = 35.0f + rnd() * 25.0f; pick_palette(true); }
  compute();
}

void Field32::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!val_ || !pal_.ok()) return;
  const Up2x &U = up2x();
  const uint8_t(*pal)[3] = pal_.table();
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const uint8_t *a = val_ + fc * N * N;
    SKIN_FACE_LOOP(m, {
      const uint8_t *r0 = a + U.i0[v] * N, *r1 = a + U.i1[v] * N;
      int p00 = r0[U.i0[u]];
      int d10 = (int8_t)(uint8_t)(r0[U.i1[u]] - p00), d01 = (int8_t)(uint8_t)(r1[U.i0[u]] - p00), d11 = (int8_t)(uint8_t)(r1[U.i1[u]] - p00);
      int fu = U.w1[u], fv = U.w1[v];
      int val = p00 + ((d10 * (4 - fv) * fu + d01 * (4 - fu) * fv + d11 * fu * fv) >> 4);
      const uint8_t *c = pal[val & 255];
      p[0] = c[0]; p[1] = c[1]; p[2] = c[2];
    });
  }
}

// ------------------------------------------------------------------- Seifenblase

void Soap::compute() {
  if (!val_) return;
  update_up();
  const float t = (float)t_;
  const float ux = up_[0], uy = up_[1], uz = up_[2];
  for (int fc = 0; fc < 6; fc++)
    for (int cv = 0; cv < N; cv++)
      for (int cu = 0; cu < N; cu++) {
        float p[3];
        cell_pos(fc, cu, cv, p);
        const float x = p[0], y = p[1], z = p[2];
        float wx = sin_turns(y * 0.55f + t * 0.021f), wy = sin_turns(z * 0.55f - t * 0.017f + 0.3f), wz = sin_turns(x * 0.55f + t * 0.019f + 0.6f);
        float qx = x + 0.45f * wx, qy = y + 0.45f * wy, qz = z + 0.45f * wz;
        float f1 = sin_turns(qx * 0.7f + qy * 0.45f + t * 0.013f);
        float f2 = sin_turns(qy * 0.9f - qz * 0.6f + 0.5f - t * 0.016f);
        float f3 = sin_turns(qz * 1.1f + qx * 0.4f + t * 0.011f);
        float th = f1 + 0.7f * f2 + 0.5f * f3 - 0.55f * (x * ux + y * uy + z * uz);  // oben duenner
        int idx = (int)(th * 75.0f + 128.0f + t * 3.0f);
        val_[(fc * N + cv) * N + cu] = (uint8_t)(idx & 255);
      }
}

// ------------------------------------------------------------------- Marmor

void Marble::compute() {
  if (!val_) return;
  const float t = (float)t_;
  for (int fc = 0; fc < 6; fc++)
    for (int cv = 0; cv < N; cv++)
      for (int cu = 0; cu < N; cu++) {
        float p[3];
        cell_pos(fc, cu, cv, p);
        const float x = p[0], y = p[1], z = p[2];
        float wx = sin_turns(y * 0.9f + t * 0.02f) + 0.5f * sin_turns(z * 1.9f + 0.2f - t * 0.015f);
        float wy = sin_turns(z * 0.9f + 0.33f - t * 0.018f) + 0.5f * sin_turns(x * 1.9f + 0.7f + t * 0.012f);
        float wz = sin_turns(x * 0.9f + 0.66f + t * 0.016f) + 0.5f * sin_turns(y * 1.9f + 0.1f - t * 0.02f);
        float a = x + 0.35f * wx, b = y + 0.35f * wy, c = z + 0.35f * wz;
        float turb = 0.5f * (wx * wy + wz);
        float v = 0.5f + 0.5f * sin_turns(0.3f * (a + 0.6f * b + 0.3f * c) + 0.22f * turb + t * 0.006f);
        float dv = 2.0f * v - 1.0f;
        float ridge = 1.0f - dv * dv;  // weiche Adern ohne Spitze (sonst Punkte nach der Vergroesserung)
        ridge = ridge * ridge;
        float base = 0.5f + 0.5f * sin_turns(c * 0.25f + b * 0.2f + wx * 0.12f + 0.3f);
        int idx = (int)(255.0f * (0.62f * ridge + 0.38f * base));
        val_[(fc * N + cv) * N + cu] = (uint8_t)(idx & 255);
      }
}

// ------------------------------------------------------------------- Kaleidoskop

void Kaleido::compute() {
  if (!val_) return;
  const float t = (float)t_;
  for (int fc = 0; fc < 6; fc++)
    for (int cv = 0; cv < N; cv++)
      for (int cu = 0; cu < N; cu++) {
        float p[3];
        cell_pos(fc, cu, cv, p);
        float a = std::fabs(p[0]), b = std::fabs(p[1]), c = std::fabs(p[2]);
        if (a < b) std::swap(a, b);
        if (b < c) std::swap(b, c);
        if (a < b) std::swap(a, b);  // a >= b >= c: Grundzelle der 48fachen Spiegelsymmetrie
        float r2 = a * a + b * b + c * c;
        float s1 = sin_turns((a - b) * 2.2f + t * 0.05f);
        float s2 = sin_turns((b - c) * 3.1f - t * 0.043f);
        float s3 = sin_turns(c * 3.6f + a * 1.4f + t * 0.031f);
        float s4 = sin_turns(r2 * 1.6f - t * 0.06f);
        float v = 0.5f * s1 + 0.4f * s2 + 0.4f * s3 + 0.5f * s4;
        int idx = (int)(v * 70.0f + 128.0f + t * 5.0f);
        val_[(fc * N + cv) * N + cu] = (uint8_t)(idx & 255);
      }
}

// ------------------------------------------------------------------- Moire

void Moire::compute() {
  if (!val_) return;
  const float t = (float)t_;
  float sx[3], sy[3], sz[3];
  for (int i = 0; i < 3; i++) {
    sx[i] = 1.15f * sin_turns(t * 0.021f * (1.0f + i * 0.3f) + i * 0.33f);
    sy[i] = 1.15f * sin_turns(t * 0.017f * (1.0f + i * 0.4f) + 0.2f + i * 0.41f);
    sz[i] = 1.15f * sin_turns(t * 0.013f * (1.0f + i * 0.5f) + 0.5f + i * 0.27f);
  }
  const float kk = 3.0f;
  for (int fc = 0; fc < 6; fc++)
    for (int cv = 0; cv < N; cv++)
      for (int cu = 0; cu < N; cu++) {
        float p[3];
        cell_pos(fc, cu, cv, p);
        float v = 0;
        for (int i = 0; i < 3; i++) {
          float dx = p[0] - sx[i], dy = p[1] - sy[i], dz = p[2] - sz[i];
          float d = fast_sqrt(dx * dx + dy * dy + dz * dz);
          v += sin_turns(d * kk - t * 0.18f * (1.0f + 0.2f * i));
        }
        int idx = (int)(v * 42.0f + 128.0f);
        val_[(fc * N + cv) * N + cu] = (uint8_t)(idx & 255);
      }
}

// ------------------------------------------------------------------- Chladni

Chladni::Chladni(const CubeLayout &layout, uint32_t seed) {
  rng_ = seed * 2654435761U + 5151U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  face_vectors(fv_);
  tab_ = (float *)life_alloc(sizeof(float) * kTab, false);
  new_mode(ma_);
  new_mode(mb_);
  make_tables(0);
  make_tables(1);
  pal_.set((int)(rbits() % PalFader::kCount));
  for (int i = 0; i < 64; i++) lut_[i] = 0;
}

Chladni::~Chladni() { life_free(tab_); }

void Chladni::new_mode(int *m) {
  do {
    for (int i = 0; i < 3; i++) m[i] = 1 + (int)(rbits() % 6);
  } while (m[0] == m[1] && m[1] == m[2]);
}

void Chladni::make_tables(int which) {
  if (!tab_) return;
  const int *m = which ? mb_ : ma_;
  for (int fc = 0; fc < 6; fc++) {
    const FaceVec &g = fv_[fc];
    for (int k = 0; k < 3; k++) {
      float *tu = tab_ + ((((fc * 2 + which) * 3 + k) * 2 + 0) * 64);
      float *tv = tab_ + ((((fc * 2 + which) * 3 + k) * 2 + 1) * 64);
      for (int i = 0; i < 64; i++) tu[i] = tv[i] = 1.0f;
      for (int ax = 0; ax < 3; ax++) {
        const float freq = (float)m[(ax + k) % 3];
        const bool on_u = std::fabs(g.ru[ax]) > 1e-6f, on_v = std::fabs(g.rv[ax]) > 1e-6f;
        if (on_u) for (int i = 0; i < 64; i++) tu[i] *= std::cos(freq * 3.14159265f * (g.p0[ax] + g.ru[ax] * i));
        else if (on_v) for (int i = 0; i < 64; i++) tv[i] *= std::cos(freq * 3.14159265f * (g.p0[ax] + g.rv[ax] * i));
        else { float c = std::cos(freq * 3.14159265f * g.p0[ax]); for (int i = 0; i < 64; i++) tu[i] *= c; }
      }
    }
  }
}

void Chladni::reshuffle(uint32_t seed) {
  rng_ ^= seed * 747796405U + 2891336453U;
  if (!rng_) rng_ = 1;
  new_mode(ma_);
  new_mode(mb_);
  make_tables(0);
  make_tables(1);
  s_ = 0;
  hold_ = 0;
  pal_.set((int)(rbits() % PalFader::kCount));
}

float Chladni::value(int fc, int u, int v) const {
  if (!tab_) return 0;
  float a = 0, b = 0;
  for (int k = 0; k < 3; k++) {
    const float *tuA = tab_ + ((((fc * 2 + 0) * 3 + k) * 2 + 0) * 64), *tvA = tab_ + ((((fc * 2 + 0) * 3 + k) * 2 + 1) * 64);
    const float *tuB = tab_ + ((((fc * 2 + 1) * 3 + k) * 2 + 0) * 64), *tvB = tab_ + ((((fc * 2 + 1) * 3 + k) * 2 + 1) * 64);
    a += tuA[u] * tvA[v];
    b += tuB[u] * tvB[v];
  }
  return a + (b - a) * s_;
}

void Chladni::update(uint32_t dt_ms) {
  if (!tab_) return;
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  t_ += dt;
  hold_ += dt;
  pal_.step(dt);
  const float kPeriod = 10.0f;
  if (hold_ >= kPeriod) {
    hold_ -= kPeriod;
    for (int i = 0; i < 3; i++) ma_[i] = mb_[i];
    new_mode(mb_);
    for (int fc = 0; fc < 6; fc++) {  // Form B wird zu A
      float *src = tab_ + (((fc * 2 + 1) * 3) * 2) * 64, *dst = tab_ + (((fc * 2 + 0) * 3) * 2) * 64;
      std::memcpy(dst, src, sizeof(float) * 3 * 2 * 64);
    }
    make_tables(1);
    if ((rbits() & 3) == 0) pal_.fade_to((int)(rbits() % PalFader::kCount), 5.0f);
  }
  s_ = smooth01(hold_ / kPeriod);
  const float w = 0.22f + 0.05f * sin_turns(t_ * 0.07f);  // Linienbreite atmet
  for (int i = 0; i < 64; i++) {
    float x = (i / 100.0f) / w;
    lut_[i] = std::exp(-x * x);
  }
}

void Chladni::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!tab_ || !pal_.ok()) return;
  const uint8_t(*pal)[3] = pal_.table();
  const float sB = s_, sA = 1.0f - s_;
  const int shift = (int)(t_ * 6.0f);
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const float *tuA[3], *tvA[3], *tuB[3], *tvB[3];
    for (int k = 0; k < 3; k++) {
      tuA[k] = tab_ + ((((fc * 2 + 0) * 3 + k) * 2 + 0) * 64);
      tvA[k] = tab_ + ((((fc * 2 + 0) * 3 + k) * 2 + 1) * 64);
      tuB[k] = tab_ + ((((fc * 2 + 1) * 3 + k) * 2 + 0) * 64);
      tvB[k] = tab_ + ((((fc * 2 + 1) * 3 + k) * 2 + 1) * 64);
    }
    SKIN_FACE_LOOP(m, {
      float a = tuA[0][u] * tvA[0][v] + tuA[1][u] * tvA[1][v] + tuA[2][u] * tvA[2][v];
      float b = tuB[0][u] * tvB[0][v] + tuB[1][u] * tvB[1][v] + tuB[2][u] * tvB[2][v];
      float val = a * sA + b * sB;
      float av = val < 0 ? -val : val;
      int li = (int)(av * 100.0f);
      float line = li > 63 ? 0.0f : lut_[li];
      const uint8_t *c = pal[((int)(val * 38.0f) + 128 + shift) & 255];
      int lq = (int)(line * 255.0f);
      int r = (c[0] >> 2) + ((lq * (170 + (c[0] >> 2))) >> 8);
      int g = (c[1] >> 2) + ((lq * (170 + (c[1] >> 2))) >> 8);
      int bl = (c[2] >> 2) + ((lq * (170 + (c[2] >> 2))) >> 8);
      p[0] = clamp8i(r); p[1] = clamp8i(g); p[2] = clamp8i(bl);
    });
  }
}

}  // namespace cube
