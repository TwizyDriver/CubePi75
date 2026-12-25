#include "cells.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace cube {

namespace {

// Glatte 2x-Vergroesserung eines 32x32-Feldes mit Palette. wrap: Werte sind zyklisch (kuerzester Weg).
template <bool WRAP>
void render_smooth(uint8_t *out, const PanelMap *pm, const uint8_t *vals, const uint8_t (*pal)[3]) {
  const Up2x &U = up2x();
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm[fc];
    const uint8_t *a = vals + fc * 1024;
    SKIN_FACE_LOOP(m, {
      const uint8_t *r0 = a + U.i0[v] * 32, *r1 = a + U.i1[v] * 32;
      int p00 = r0[U.i0[u]];
      int d10, d01, d11;
      if (WRAP) {
        d10 = (int8_t)(uint8_t)(r0[U.i1[u]] - p00); d01 = (int8_t)(uint8_t)(r1[U.i0[u]] - p00); d11 = (int8_t)(uint8_t)(r1[U.i1[u]] - p00);
      } else {
        d10 = (int)r0[U.i1[u]] - p00; d01 = (int)r1[U.i0[u]] - p00; d11 = (int)r1[U.i1[u]] - p00;
      }
      int fu = U.w1[u], fv = U.w1[v];
      int val = p00 + ((d10 * (4 - fv) * fu + d01 * (4 - fu) * fv + d11 * fu * fv) >> 4);
      const uint8_t *c = pal[val & 255];
      p[0] = c[0]; p[1] = c[1]; p[2] = c[2];
    });
  }
}

inline int next_i(int s, int n) { return s + 1 >= n ? 0 : s + 1; }

}  // namespace

// ------------------------------------------------------------------- Zyklisch

CyclicCA::CyclicCA(const CubeLayout &layout, uint32_t seed) : graph(N, 1.5f) {
  rng_ = seed * 2654435761U + 4141U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  pal_.set((int)(rbits() % PalFader::kCount));
  ensure();
}

bool CyclicCA::ensure() {
  bool fresh;
  uint8_t *m = life_pool_acquire(this, fresh);
  if (!m) return false;
  if (fresh) flip_ = false;
  a_ = flip_ ? m + CELLS : m;
  b_ = flip_ ? m : m + CELLS;
  pool_tmp_ = m + 2 * CELLS;
  if (fresh) reseed();
  return true;
}

void CyclicCA::set_variant(int v, const int *custom) {
  static const struct { int n, thr; float speed; } kVar[] = {{4, 2, 16}, {3, 2, 12}, {4, 2, 22}};
  variant_ = v;
  if (custom) { n_ = custom[0]; thr_ = custom[1]; speed_ = 18; }
  else { n_ = kVar[v].n; thr_ = kVar[v].thr; speed_ = kVar[v].speed; }
  if (!a_) return;
  for (int i = 0; i < CELLS; i++) a_[i] = (uint8_t)(rbits() % (uint32_t)n_);
  calm_ = 0;
  age_ = 0;
}

void CyclicCA::reseed() { set_variant((int)(rbits() % 3)); }

void CyclicCA::reshuffle(uint32_t seed) {
  rng_ ^= seed * 747796405U + 2891336453U;
  if (!rng_) rng_ = 1;
  pal_.set((int)(rbits() % PalFader::kCount));
  if (ensure()) reseed();
}

void CyclicCA::step() {
  if (!ensure()) return;
  int changes = 0;
  for (int i = 0; i < CELLS; i++) {
    int s = a_[i], nx = next_i(s, n_), cnt = 0;
    for (uint32_t k = graph.off[i]; k < graph.off[i + 1]; k++) cnt += a_[graph.idx[k]] == nx;
    if (cnt >= thr_) { b_[i] = (uint8_t)nx; changes++; } else b_[i] = (uint8_t)s;
  }
  flip_ = !flip_;
  std::swap(a_, b_);
  last_changes_ = changes;
  if (changes < CELLS / 100) calm_++; else calm_ = 0;
}

void CyclicCA::update(uint32_t dt_ms) {
  if (!ensure()) return;
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  pal_.step(dt);
  age_ += dt;
  acc_ += speed_ * dt;
  int n = (int)acc_;
  acc_ -= (float)n;
  if (n > 3) n = 3;
  for (int i = 0; i < n; i++) step();
  if (in_.shake > 0.6f) for (int k = 0; k < 150; k++) a_[rbits() % CELLS] = (uint8_t)(rbits() % (uint32_t)n_);  // Schuetteln mischt neu
  if (calm_ > 40 || age_ > 80.0f) { pal_.fade_to((int)(rbits() % PalFader::kCount), 4.0f); reseed(); }
}

void CyclicCA::render(Frame &f) {
  if (!ensure() || !pal_.ok()) return;
  // Zustand -> Farbindex (zyklisch), dafuer eine Hilfstabelle pro Bild waere teuer: wir bilden direkt auf 256/n Schritte ab
  uint8_t *w = pool_tmp_;
  const int mul = (256 * 16) / n_;  // Festkomma 4 Bit
  for (int i = 0; i < CELLS; i++) w[i] = (uint8_t)((a_[i] * mul) >> 4);
  render_smooth<true>(f.raw(), pm_, w, pal_.table());
}

// ------------------------------------------------------------------- Brians Gehirn

BriansBrain::BriansBrain(const CubeLayout &layout, uint32_t seed) : graph(N, 1.5f) {
  rng_ = seed * 2654435761U + 4242U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  reshuffle(seed);
}

void BriansBrain::reshuffle(uint32_t seed) {
  rng_ ^= seed * 747796405U + 2891336453U;
  if (!rng_) rng_ = 1;
  // Farbpaare: feuernd hell, sterbend dunkler in verwandter Farbe
  static const uint8_t kSets[][2][3] = {{{230, 250, 255}, {40, 90, 200}}, {{255, 240, 160}, {210, 60, 20}}, {{200, 255, 200}, {20, 140, 90}}, {{255, 180, 240}, {110, 30, 160}}};
  int k = (int)(rbits() % 4);
  pal_[0][0] = pal_[0][1] = pal_[0][2] = 0;
  for (int c = 0; c < 3; c++) { pal_[1][c] = kSets[k][0][c]; pal_[2][c] = kSets[k][1][c]; }
  if (ensure()) reseed(10);
}

bool BriansBrain::ensure() {
  bool fresh;
  uint8_t *m = life_pool_acquire(this, fresh);
  if (!m) return false;
  if (fresh) flip_ = false;
  a_ = flip_ ? m + CELLS : m;
  b_ = flip_ ? m : m + CELLS;
  if (fresh) reseed(10);
  return true;
}

void BriansBrain::reseed(int percent) {
  if (!a_) return;
  for (int i = 0; i < CELLS; i++) a_[i] = (int)(rbits() % 100) < percent ? 1 : 0;
  age_ = 0;
  low_ = 0;
}

int BriansBrain::firing() const {
  int n = 0;
  if (a_) for (int i = 0; i < CELLS; i++) n += a_[i] == 1;
  return n;
}

void BriansBrain::step() {
  if (!ensure()) return;
  for (int i = 0; i < CELLS; i++) {
    int s = a_[i];
    if (s == 1) b_[i] = 2;
    else if (s == 2) b_[i] = 0;
    else {
      int cnt = 0;
      for (uint32_t k = graph.off[i]; k < graph.off[i + 1]; k++) cnt += a_[graph.idx[k]] == 1;
      b_[i] = cnt == 2 ? 1 : 0;
    }
  }
  flip_ = !flip_;
  std::swap(a_, b_);
}

void BriansBrain::update(uint32_t dt_ms) {
  if (!ensure()) return;
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  age_ += dt;
  acc_ += 13.0f * dt;
  int n = (int)acc_;
  acc_ -= (float)n;
  if (n > 3) n = 3;
  for (int i = 0; i < n; i++) step();
  int fr = firing();
  if (fr < CELLS / 150) {  // verloescht: einige Funken nachsetzen, nach einer Weile ganz neu
    for (int k = 0; k < 40; k++) a_[rbits() % CELLS] = 1;
    if (++low_ > 30) reseed(10);
  } else low_ = 0;
  if (in_.shake > 0.6f) for (int k = 0; k < 150; k++) a_[rbits() % CELLS] = 1;
  if (age_ > 120.0f) reseed(10);
}

void BriansBrain::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!ensure()) return;
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const uint8_t *a = a_ + fc * N * N;
    SKIN_FACE_LOOP(m, {
      int s = a[(v >> 1) * N + (u >> 1)];
      const uint8_t *c = pal_[s];
      bool edge = (u & 1) && (v & 1);
      if (s && edge) { p[0] = c[0] >> 2; p[1] = c[1] >> 2; p[2] = c[2] >> 2; }
      else { p[0] = c[0]; p[1] = c[1]; p[2] = c[2]; }
    });
  }
}

// ------------------------------------------------------------------- Hodgepodge

Hodgepodge::Hodgepodge(const CubeLayout &layout, uint32_t seed) : graph(N, 1.5f) {
  rng_ = seed * 2654435761U + 4343U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  pal_.set((int)(rbits() % PalFader::kCount));
  ensure();
}

bool Hodgepodge::ensure() {
  bool fresh;
  uint8_t *m = life_pool_acquire(this, fresh);
  if (!m) return false;
  if (fresh) flip_ = false;
  a_ = flip_ ? m + CELLS : m;
  b_ = flip_ ? m : m + CELLS;
  pool_tmp_ = m + 2 * CELLS;
  if (fresh) reseed();
  return true;
}

void Hodgepodge::reseed() {
  if (!a_) return;
  k1_ = 2 + (int)(rbits() % 2);
  k2_ = 3;
  g_ = 22 + (int)(rbits() % 14);
  for (int i = 0; i < CELLS; i++) a_[i] = (uint8_t)(rbits() % (uint32_t)(kMax + 1));
  age_ = 0;
}

void Hodgepodge::reshuffle(uint32_t seed) {
  rng_ ^= seed * 747796405U + 2891336453U;
  if (!rng_) rng_ = 1;
  pal_.set((int)(rbits() % PalFader::kCount));
  if (ensure()) reseed();
}

int Hodgepodge::infected() const {
  int n = 0;
  if (a_) for (int i = 0; i < CELLS; i++) n += a_[i] > 0;
  return n;
}

void Hodgepodge::step() {
  if (!ensure()) return;
  for (int i = 0; i < CELLS; i++) {
    int s = a_[i], sum = s, a = 0, b = 0;
    for (uint32_t k = graph.off[i]; k < graph.off[i + 1]; k++) {
      int t = a_[graph.idx[k]];
      sum += t;
      if (t == kMax) b++; else if (t > 0) a++;
    }
    int ns;
    if (s == 0) ns = a / k1_ + b / k2_;
    else if (s == kMax) ns = 0;
    else ns = sum / (a + b + 1) + g_;
    b_[i] = (uint8_t)(ns > kMax ? kMax : ns);
  }
  flip_ = !flip_;
  std::swap(a_, b_);
}

void Hodgepodge::update(uint32_t dt_ms) {
  if (!ensure()) return;
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  pal_.step(dt);
  age_ += dt;
  acc_ += 14.0f * dt;
  int n = (int)acc_;
  acc_ -= (float)n;
  if (n > 3) n = 3;
  for (int i = 0; i < n; i++) step();
  if (in_.shake > 0.6f) for (int k = 0; k < 120; k++) a_[rbits() % CELLS] = (uint8_t)(rbits() % (uint32_t)(kMax + 1));
  if (age_ > 90.0f || infected() < CELLS / 50) {
    if (age_ > 90.0f) pal_.fade_to((int)(rbits() % PalFader::kCount), 4.0f);
    reseed();
  }
}

void Hodgepodge::render(Frame &f) {
  if (!ensure() || !pal_.ok()) return;
  uint8_t *w = pool_tmp_;
  for (int i = 0; i < CELLS; i++) w[i] = (uint8_t)(a_[i] * 230 / kMax);
  render_smooth<false>(f.raw(), pm_, w, pal_.table());
}

// ------------------------------------------------------------------- Sandhaufen

Sandpile::Sandpile(const CubeLayout &layout, uint32_t seed) : graph(N, 1.15f) {
  rng_ = seed * 2654435761U + 4444U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  pal_.set((int)(rbits() % PalFader::kCount));
  ensure();
}

bool Sandpile::ensure() {
  bool fresh;
  uint8_t *m = life_pool_acquire(this, fresh);
  if (!m) return false;
  h_ = m;
  flash_ = m + CELLS;
  deg_ = m + 2 * CELLS;
  if (fresh) {
    FaceVec fv[6];
    face_vectors(fv);
    for (int fc = 0; fc < 6; fc++)
      for (int cv = 0; cv < N; cv++)
        for (int cu = 0; cu < N; cu++) {
          int i = (fc * N + cv) * N + cu;
          deg_[i] = (uint8_t)(graph.off[i + 1] - graph.off[i]);
          float a = 2.0f * cu + 0.5f, b = 2.0f * cv + 0.5f, p[3];
          for (int k = 0; k < 3; k++) p[k] = fv[fc].p0[k] + fv[fc].ru[k] * a + fv[fc].rv[k] * b;
          // Abfluss: Zellen nahe einer der 8 Wuerfelecken
          float dx = 1.0f - std::fabs(p[0]), dy = 1.0f - std::fabs(p[1]), dz = 1.0f - std::fabs(p[2]);
          if (dx * dx + dy * dy + dz * dz < 0.22f * 0.22f) deg_[i] = 0;
        }
    reset();
  }
  return true;
}

void Sandpile::reset() {
  if (!h_) return;
  std::memset(h_, 0, CELLS);
  std::memset(flash_, 0, CELLS);
  nsrc_ = 1 + (int)(rbits() % 3);
  int f0 = (int)(rbits() % 6);
  for (int k = 0; k < nsrc_; k++) {
    int fc = (f0 + k * 2) % 6;
    src_[k] = fc * N * N + (13 + (int)(rbits() % 6)) * N + 13 + (int)(rbits() % 6);
  }
  added_ = 0;
  age_ = 0;
  base_ = (int)(rbits() & 255);
}

void Sandpile::reshuffle(uint32_t seed) {
  rng_ ^= seed * 747796405U + 2891336453U;
  if (!rng_) rng_ = 1;
  pal_.set((int)(rbits() % PalFader::kCount));
  if (ensure()) reset();
}

bool Sandpile::relax(int max_sweeps) {
  if (!ensure()) return true;
  for (int sw = 0; sw < max_sweeps; sw++) {
    bool any = false;
    for (int i = 0; i < CELLS; i++) {
      int d = deg_[i];
      if (d && h_[i] >= d) {
        h_[i] = (uint8_t)(h_[i] - d);
        flash_[i] = 255;
        for (uint32_t k = graph.off[i]; k < graph.off[i + 1]; k++) {
          int j = graph.idx[k];
          if (deg_[j] && h_[j] < 255) h_[j]++;
        }
        any = true;
      }
    }
    if (!any) return true;
  }
  return false;
}

int Sandpile::max_height() const {
  int m = 0;
  if (h_) for (int i = 0; i < CELLS; i++) m = std::max<int>(m, h_[i]);
  return m;
}

bool Sandpile::stable() const {
  if (!h_) return true;
  for (int i = 0; i < CELLS; i++) if (deg_[i] && h_[i] >= deg_[i]) return false;
  return true;
}

void Sandpile::update(uint32_t dt_ms) {
  if (!ensure()) return;
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  pal_.step(dt);
  age_ += dt;
  for (int i = 0; i < CELLS; i++) flash_[i] = (uint8_t)(flash_[i] * 200 >> 8);
  acc_ += 30.0f * dt;
  int steps = (int)acc_;
  acc_ -= (float)steps;
  if (steps > 3) steps = 3;
  for (int s = 0; s < steps; s++) {
    for (int k = 0; k < nsrc_; k++) {
      int c = src_[k];
      int add = 6 / nsrc_ + 1;
      h_[c] = (uint8_t)std::min(255, h_[c] + add);
      added_ += add;
    }
    relax(30);
  }
  if (in_.shake > 0.6f) { for (int k = 0; k < 20; k++) { int c = (int)(rbits() % CELLS); if (deg_[c]) h_[c] = (uint8_t)std::min(255, h_[c] + 3); } }
  // alles voll (Haufen hat den Wuerfel gefuellt) oder zu lange: neu anfangen
  if (age_ > 70.0f || added_ > 7000) {
    pal_.fade_to((int)(rbits() % PalFader::kCount), 4.0f);
    reset();
  }
}

void Sandpile::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!ensure() || !pal_.ok()) return;
  const uint8_t(*pal)[3] = pal_.table();
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const uint8_t *h = h_ + fc * N * N, *fl = flash_ + fc * N * N, *dg = deg_ + fc * N * N;
    SKIN_FACE_LOOP(m, {
      int c = (v >> 1) * N + (u >> 1);
      int hh = h[c], fv = fl[c];
      int r, g, b;
      if (!dg[c]) { r = 30; g = 60; b = 90; }  // Abfluss an den Ecken: schwach leuchtendes Loch
      else if (hh == 0) { r = 4; g = 5; b = 10; }
      else {
        const uint8_t *col = pal[(base_ + hh * 55) & 255];
        int sc = 70 + hh * 60;
        r = col[0] * sc >> 8; g = col[1] * sc >> 8; b = col[2] * sc >> 8;
      }
      r += fv * 190 >> 8; g += fv * 190 >> 8; b += fv * 190 >> 8;
      p[0] = clamp8i(r); p[1] = clamp8i(g); p[2] = clamp8i(b);
    });
  }
}

// ------------------------------------------------------------------- Buntglas

StainedGlass::StainedGlass(const CubeLayout &layout, uint32_t seed) {
  rng_ = seed * 2654435761U + 4545U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  face_vectors(fv_);
  pal_.set((int)(rbits() % PalFader::kCount));
  for (int i = 0; i < kSeeds; i++) {
    Seed &s = s_[i];
    s.face = (int)(rbits() % 6);
    skin_.place(s.face, 4 + rnd() * 56, 4 + rnd() * 56, s.p);
    random_heading(rng_, s.face, s.h);
    s.hue = (uint8_t)(i * 21 + (rbits() & 15));
  }
  ensure();
}

bool StainedGlass::ensure() {
  bool fresh;
  uint8_t *m = life_pool_acquire(this, fresh);
  if (!m) return false;
  owner_ = m;
  margin_ = m + CELLS;
  shade_ = m + 2 * CELLS;
  if (fresh) assign();
  return true;
}

void StainedGlass::reshuffle(uint32_t seed) {
  rng_ ^= seed * 747796405U + 2891336453U;
  if (!rng_) rng_ = 1;
  pal_.set((int)(rbits() % PalFader::kCount));
  for (Seed &s : s_) {
    s.face = (int)(rbits() % 6);
    skin_.place(s.face, 4 + rnd() * 56, 4 + rnd() * 56, s.p);
    random_heading(rng_, s.face, s.h);
    s.hue = (uint8_t)(rbits() & 255);
  }
}

void StainedGlass::assign() {
  if (!owner_) return;
  for (int fc = 0; fc < 6; fc++)
    for (int cv = 0; cv < N; cv++)
      for (int cu = 0; cu < N; cu++) {
        const FaceVec &g = fv_[fc];
        float a = 2.0f * cu + 0.5f, b = 2.0f * cv + 0.5f;
        float x = g.p0[0] + g.ru[0] * a + g.rv[0] * b, y = g.p0[1] + g.ru[1] * a + g.rv[1] * b, z = g.p0[2] + g.ru[2] * a + g.rv[2] * b;
        float d1 = 1e9f, d2 = 1e9f;
        int o = 0;
        for (int k = 0; k < kSeeds; k++) {
          float dx = x - s_[k].p[0], dy = y - s_[k].p[1], dz = z - s_[k].p[2];
          float d = dx * dx + dy * dy + dz * dz;
          if (d < d1) { d2 = d1; d1 = d; o = k; } else if (d < d2) d2 = d;
        }
        int i = (fc * N + cv) * N + cu;
        owner_[i] = (uint8_t)o;
        float mg = fast_sqrt(d2) - fast_sqrt(d1);  // Abstand-Unterschied: 0 genau auf der Grenze
        int mq = (int)(mg * (255.0f / 0.16f));
        margin_[i] = (uint8_t)(mq > 255 ? 255 : mq);
        int sh = (int)(d1 * (255.0f / 0.9f));
        shade_[i] = (uint8_t)(sh > 255 ? 255 : sh);
      }
}

void StainedGlass::update(uint32_t dt_ms) {
  if (!ensure()) return;
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  t_ += dt;
  pal_.step(dt);
  for (int i = 0; i < kSeeds; i++) {
    Seed &s = s_[i];
    float want[3] = {s.h[0] + (rnd() - 0.5f) * 1.0f, s.h[1] + (rnd() - 0.5f) * 1.0f, s.h[2] + (rnd() - 0.5f) * 1.0f};
    steer_heading(s.h, s.face, want, 1.5f * dt);
    float sp = 0.13f * (in_.shake > 0.5f ? 4.0f : 1.0f);
    move_on_skin(skin_, s.p, s.h, s.face, sp * dt);
  }
  jump_t_ -= dt;
  if (jump_t_ <= 0) {  // eine Scheibe springt an eine neue Stelle: Zellen verschmelzen und brechen
    jump_t_ = 5.0f + rnd() * 4.0f;
    Seed &s = s_[rbits() % kSeeds];
    s.face = (int)(rbits() % 6);
    skin_.place(s.face, 6 + rnd() * 52, 6 + rnd() * 52, s.p);
    random_heading(rng_, s.face, s.h);
    s.hue = (uint8_t)(rbits() & 255);
  }
  pal_t_ -= dt;
  if (pal_t_ <= 0) { pal_t_ = 40.0f + rnd() * 20.0f; pal_.fade_to((int)(rbits() % PalFader::kCount), 5.0f); }
  assign();
}

void StainedGlass::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!ensure() || !pal_.ok()) return;
  const Up2x &U = up2x();
  const uint8_t(*pal)[3] = pal_.table();
  const int shift = (int)(t_ * 4.0f);
  uint8_t col[kSeeds][3];
  for (int k = 0; k < kSeeds; k++) std::memcpy(col[k], pal[(s_[k].hue + shift) & 255], 3);
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const uint8_t *ow = owner_ + fc * N * N, *mg = margin_ + fc * N * N, *sd = shade_ + fc * N * N;
    SKIN_FACE_LOOP(m, {
      int c = (v >> 1) * N + (u >> 1);
      const uint8_t *r0 = mg + U.i0[v] * N, *r1 = mg + U.i1[v] * N;
      int p00 = r0[U.i0[u]], d10 = (int)r0[U.i1[u]] - p00, d01 = (int)r1[U.i0[u]] - p00, d11 = (int)r1[U.i1[u]] - p00;
      int fu = U.w1[u], fv = U.w1[v];
      int mq = p00 + ((d10 * (4 - fv) * fu + d01 * (4 - fu) * fv + d11 * fu * fv) >> 4);
      int lead = mq * 3;  // Bleilinie: nahe der Grenze dunkel
      if (lead > 255) lead = 255;
      int sh = 255 - (sd[c] >> 2);  // Mitte der Scheibe heller
      const uint8_t *cc = col[ow[c]];
      int k = (sh * lead) >> 8;
      p[0] = (uint8_t)(cc[0] * k >> 8); p[1] = (uint8_t)(cc[1] * k >> 8); p[2] = (uint8_t)(cc[2] * k >> 8);
    });
  }
}

}  // namespace cube
