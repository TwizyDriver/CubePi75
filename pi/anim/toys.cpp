#include "toys.h"
#include "pad.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "life.h"
#include "walk.h"

namespace cube {

namespace {

constexpr float kTwoPi = 6.28318530718f;
inline uint32_t turns_u32(float turns) { return (uint32_t)(int32_t)std::lround(turns * 65536.0f); }

}  // namespace

// ------------------------------------------------------------------- Korallen

const Coral::Regime Coral::regimes[Coral::kRegimes] = {
    {0.055f, 0.062f, "Korallen"}, {0.0367f, 0.0649f, "Teilung"}, {0.029f, 0.057f, "Labyrinth"}, {0.030f, 0.0620f, "Punkte"}};

Coral::Coral(const CubeLayout &layout, uint32_t seed) : graph(N, 1.15f) {
  rng_ = seed * 2654435761U + 4242U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  static const ColorStop st[] = {{0, 2, 4, 20}, {60, 12, 40, 120}, {120, 0, 170, 170}, {180, 255, 110, 90}, {230, 255, 200, 120}, {255, 255, 250, 230}};
  build_palette(pal_, st, 6, false);
  ensure();
}

Coral::~Coral() {}

const char *Coral::status() const { return regimes[regime_].name; }

bool Coral::ensure() {
  bool fresh;
  uint8_t *m = life_pool_acquire(this, fresh);
  if (!m) return false;
  if (fresh) flip_ = false;
  uint16_t *base = (uint16_t *)m;
  uint16_t *s0a = base, *s0b = base + CELLS, *s1a = base + 2 * CELLS, *s1b = base + 3 * CELLS;
  a_ = flip_ ? s1a : s0a; b_ = flip_ ? s1b : s0b;
  a2_ = flip_ ? s0a : s1a; b2_ = flip_ ? s0b : s1b;
  if (fresh) {
    for (int i = 0; i < CELLS; i++) { a_[i] = 65535; b_[i] = 0; }
    regime_t_ = 0;
    reseed(14);
  }
  return true;
}

void Coral::reseed(int blobs) {
  if (!a_) return;
  for (int n = 0; n < blobs; n++) {
    int c = (int)(rbits() % CELLS);
    int ring[1 + 4 + 16];
    int cnt = 0;
    ring[cnt++] = c;
    for (uint32_t k = graph.off[c]; k < graph.off[c + 1]; k++) {
      int j = graph.idx[k];
      ring[cnt++] = j;
      for (uint32_t k2 = graph.off[j]; k2 < graph.off[j + 1] && cnt < 21; k2++) ring[cnt++] = graph.idx[k2];
    }
    for (int i = 0; i < cnt; i++) { a_[ring[i]] = 16000; b_[ring[i]] = 32000; }
  }
}

void Coral::set_regime(int r) {
  regime_ = ((r % kRegimes) + kRegimes) % kRegimes;
  regime_t_ = 0;
  reseed(8);
}

float Coral::mean_b() {
  if (!ensure()) return 0;
  uint64_t s = 0;
  for (int i = 0; i < CELLS; i++) s += b_[i];
  return (float)((double)s / 65535.0 / CELLS);
}

void Coral::step() {
  if (!ensure()) return;
  const float F = regimes[regime_].f, K = regimes[regime_].k;
  const float inv = 1.0f / 65535.0f;
  const uint32_t *off = graph.off;
  const uint16_t *idx = graph.idx;
  for (int i = 0; i < CELLS; i++) {
    float a = a_[i] * inv, b = b_[i] * inv;
    float sa = 0, sb = 0;
    const uint32_t s = off[i], e = off[i + 1];
    for (uint32_t k = s; k < e; k++) { int j = idx[k]; sa += a_[j]; sb += b_[j]; }
    float n = (float)(e - s);
    float la = sa * inv - n * a, lb = sb * inv - n * b;
    float abb = a * b * b;
    float na = a + da * la - abb + F * (1.0f - a);
    float nb = b + db * lb + abb - (F + K) * b;
    a2_[i] = (uint16_t)(clampf(na, 0.0f, 1.0f) * 65535.0f);
    b2_[i] = (uint16_t)(clampf(nb, 0.0f, 1.0f) * 65535.0f);
  }
  flip_ = !flip_;
  std::swap(a_, a2_);
  std::swap(b_, b2_);
}

void Coral::update(uint32_t dt_ms) {
  if (!ensure()) return;
  float dt = dt_ms * 0.001f;
  regime_t_ += dt;
  shake_cool_ -= dt;
  if (regime_t_ > kRegimeSecs) set_regime(regime_ + 1);
  if (in_.shake > 0.6f && shake_cool_ <= 0) { reseed(4); shake_cool_ = 1.5f; }  // Schuetteln streut neue Keime
  step_acc_ += kStepsPerSec * dt;
  int n = (int)step_acc_;
  if (n > 6) n = 6;  // auf dem ESP ca. 3-5 ms je Schritt: lieber etwas langsamer simulieren als ruckeln
  step_acc_ -= (float)(int)step_acc_;
  for (int i = 0; i < n; i++) step();
}

void Coral::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!ensure()) return;
  const Up2x &U = up2x();
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const uint16_t *a = b_ + fc * N * N;
    SKIN_FACE_LOOP(m, {
      const uint16_t *r0 = a + U.i0[v] * N, *r1 = a + U.i1[v] * N;
      int fu = U.w1[u], fv = U.w1[v];
      int top = r0[U.i0[u]] * (4 - fu) + r0[U.i1[u]] * fu;
      int bot = r1[U.i0[u]] * (4 - fu) + r1[U.i1[u]] * fu;
      int val = (top * (4 - fv) + bot * fv) >> 4;
      int idx = (val * 560) >> 16;
      const uint8_t *c = pal_[idx > 255 ? 255 : idx];
      p[0] = c[0]; p[1] = c[1]; p[2] = c[2];
    });
  }
}

// ------------------------------------------------------------------- Blitze

Lightning::Lightning(const CubeLayout &layout, uint32_t seed) {
  rng_ = seed * 2654435761U + 999U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  static const ColorStop st[] = {{0, 0, 0, 0}, {30, 40, 10, 90}, {90, 60, 80, 255}, {170, 170, 200, 255}, {255, 255, 255, 255}};
  build_palette(pal_, st, 5, false);
  ensure();
}

bool Lightning::ensure() {
  bool fresh;
  uint8_t *m = life_pool_acquire(this, fresh);
  if (!m) return false;
  tf_.inten = m;
  tf_.hue = m + SkinGeo::CELLS;
  if (fresh) {
    for (Walker &w : w_) w.on = false;
    flash_ = 0;
    next_ = 0.8f;
    second_ = -1.0f;
  }
  return true;
}

int Lightning::active() const {
  int n = 0;
  for (const Walker &w : w_) n += w.on;
  return n;
}

void Lightning::strike() {
  update_up();
  // Startpunkt: hoechster von 40 Zufallspunkten ueber der Haut (bezogen auf "oben" aus der Schwerkraft)
  int best = 0;
  float bh = -1e9f;
  for (int i = 0; i < 40; i++) {
    int c = (int)(rbits() % SkinGeo::CELLS);
    float p[3];
    skin_.cell_pos(c, p);
    float h = SkinGeo::dot(p, up_) + (rnd() - 0.5f) * 0.5f;
    if (h > bh) { bh = h; best = c; }
  }
  Walker *w = nullptr;
  for (Walker &x : w_) if (!x.on) { w = &x; break; }
  if (!w) return;
  w->on = true;
  w->main = true;
  w->power = 255;
  w->left = 300 + (int)(rnd() * 60);
  w->face = best >> 12;
  skin_.cell_pos(best, w->p);
  random_heading(rng_, w->face, w->h);
  float dn[3] = {-up_[0], -up_[1], -up_[2]};
  steer_heading(w->h, w->face, dn, 3.0f);
  flash_ = 1.0f;
  if (second_ < 0 && rnd() < 0.35f) second_ = 0.12f;  // Doppelblitz
}

void Lightning::advance(Walker &w) {
  float dn[3] = {-up_[0], -up_[1], -up_[2]};
  float t[3];
  SkinGeo::tangent(dn, w.face, t);
  SkinGeo::normalize(t);
  const int n = w.face % 3;
  float cr[3] = {w.h[1] * t[2] - w.h[2] * t[1], w.h[2] * t[0] - w.h[0] * t[2], w.h[0] * t[1] - w.h[1] * t[0]};
  float s = SkinGeo::sign(w.face) * cr[n];
  float phi = (rnd() - 0.5f) * 0.9f + (w.main ? 0.22f : 0.04f) * s;
  float p2 = phi * phi;
  float c = 1.0f - p2 * 0.5f + p2 * p2 * (1.0f / 24.0f), sn = phi * (1.0f - p2 * (1.0f / 6.0f));
  float out[3];
  SkinGeo::rotate(w.h, w.face, c, sn, out);
  SkinGeo::normalize(out);
  for (int i = 0; i < 3; i++) w.h[i] = out[i];
  move_on_skin(skin_, w.p, w.h, w.face, 0.8f * SkinGeo::kPitch);
  int cell = skin_.cell_of(w.p, w.face);
  tf_.deposit(cell, w.power, 0);
  int nb[4];
  skin_.neighbors4(cell, nb);
  for (int k = 0; k < 4; k++) tf_.deposit(nb[k], w.power * 11 / 20, 0);
  if (--w.left <= 0) w.on = false;
  if (w.main && w.left > 20 && rnd() < 0.03f) {  // Verzweigung
    for (Walker &x : w_) {
      if (x.on) continue;
      x = w;
      x.main = false;
      x.power = 190;
      x.left = 18 + (int)(rnd() * 45);
      float a = (0.5f + rnd() * 0.7f) * (rnd() < 0.5f ? 1.0f : -1.0f);
      float o2[3];
      SkinGeo::rotate(w.h, w.face, std::cos(a), std::sin(a), o2);
      SkinGeo::normalize(o2);
      for (int i = 0; i < 3; i++) x.h[i] = o2[i];
      break;
    }
  }
}

void Lightning::update(uint32_t dt_ms) {
  if (!ensure()) return;
  float dt = dt_ms * 0.001f;
  update_up();
  tf_.decay(std::exp(-dt / 0.2f));
  flash_ *= std::exp(-dt / 0.10f);
  next_ -= dt;
  if (second_ >= 0) { second_ -= dt; if (second_ < 0) { strike(); second_ = -1.0f; } }
  if (next_ <= 0) { next_ = 1.3f + rnd() * 2.2f; strike(); }
  if (in_.shake > 0.6f && flash_ < 0.2f) { strike(); next_ = 1.5f + rnd(); }  // Schuetteln loest einen Blitz aus
  // 850 Schritte/s: der Blitz waechst in etwa 0,35 s nach unten
  step_acc_ += 850.0f * dt;
  int n = (int)step_acc_;
  step_acc_ -= (float)n;
  if (n > 60) n = 60;
  for (int i = 0; i < n; i++)
    for (Walker &w : w_) if (w.on) advance(w);
}

void Lightning::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!ensure()) return;
  update_up();
  const float fl = flash_;
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const SkinGeo::Face &g = skin_.g[fc];
    const float hc = SkinGeo::dot(up_, g.p0), hu = SkinGeo::dot(up_, g.ru), hv = SkinGeo::dot(up_, g.rv);
    const uint8_t *t = tf_.inten + (fc << 12);
    SKIN_FACE_LOOP(m, {
      int val = t[(v << 6) | u];
      const uint8_t *c = pal_[val];
      float h = hc + hu * u + hv * v;  // -1.73..1.73
      float lit = fl * (0.25f + 0.75f * clampf((h + 1.2f) * 0.4f, 0.0f, 1.0f));  // Wolken oben leuchten staerker
      p[0] = to8(c[0] + 1 + 34.0f * lit);
      p[1] = to8(c[1] + 1 + 46.0f * lit);
      p[2] = to8(c[2] + 4 + 90.0f * lit);
    });
  }
}

// ------------------------------------------------------------------- Wasser

Water::Water(const CubeLayout &layout, uint32_t seed) {
  (void)seed;
  make_panel_maps(layout, pm_);
  for (int i = 0; i < 1024; i++) sin_[i] = std::sin(kTwoPi * (float)i / 1024.0f);
  // Tiefenfarbe: Oberflaeche hell tuerkis, tiefer dunkelblau
  static const ColorStop st[] = {{0, 140, 240, 255}, {25, 40, 190, 245}, {90, 10, 90, 210}, {180, 4, 40, 140}, {255, 2, 18, 90}};
  build_palette(pal_, st, 5, false);
}

void Water::update(uint32_t dt_ms) {
  float dt = dt_ms * 0.001f;
  if (dt > 0.05f) dt = 0.05f;
  t_ += dt;
  update_up();
  // Wasserspiegel: gedaempftes Federpendel um die echte Schwerkraftrichtung (schwappt nach dem Kippen)
  const float K = 22.0f, C = 1.8f;
  float speed2 = 0;
  for (int i = 0; i < 3; i++) {
    float acc = K * (up_[i] - u_[i]) - C * vel_[i];
    vel_[i] += acc * dt;
    u_[i] += vel_[i] * dt;
    speed2 += vel_[i] * vel_[i];
  }
  SkinGeo::normalize(u_);
  energy_ += (std::sqrt(speed2) * 0.55f + in_.shake * 3.0f) * dt;
  energy_ *= std::exp(-dt / 1.7f);
  if (energy_ > 1.5f) energy_ = 1.5f;
}

void Water::render(Frame &f) {
  uint8_t *out = f.raw();
  const float t = (float)t_;
  // Drei Wellen: Richtung, Wellenzahl (Umdrehungen je Einheit), Geschwindigkeit (Umdrehungen/s)
  struct W { float n[3]; float k, w; };
  static const W waves[3] = {{{0.8f, 0.2f, -0.55f}, 1.5f, 0.35f}, {{-0.4f, 0.9f, 0.3f}, 2.3f, -0.45f}, {{0.3f, -0.5f, 0.8f}, 3.4f, 0.6f}};
  const float amp = 0.014f + 0.11f * clampf(energy_, 0.0f, 1.0f);
  for (int fc = 0; fc < 6; fc++) {
    const SkinGeo::Face &g = skin_.g[fc];
    const float uc = SkinGeo::dot(u_, g.p0), uu = SkinGeo::dot(u_, g.ru), uv = SkinGeo::dot(u_, g.rv);
    uint32_t base[3], pu[3][FACE], pv[3][FACE];
    for (int w = 0; w < 3; w++) {
      float nl = std::sqrt(SkinGeo::dot(waves[w].n, waves[w].n));
      float n[3] = {waves[w].n[0] / nl, waves[w].n[1] / nl, waves[w].n[2] / nl};
      float c = SkinGeo::dot(n, g.p0), au = SkinGeo::dot(n, g.ru), av = SkinGeo::dot(n, g.rv);
      base[w] = turns_u32(std::fmod(waves[w].k * c + waves[w].w * t, 1.0f));
      for (int i = 0; i < FACE; i++) { pu[w][i] = turns_u32(waves[w].k * au * i); pv[w][i] = turns_u32(waves[w].k * av * i); }
    }
    const PanelMap &m = pm_[fc];
    SKIN_FACE_LOOP(m, {
      float s = uc + uu * u + uv * v;  // Hoehe ueber der Mitte, entlang "oben"
      float s0 = sin_[((base[0] + pu[0][u] + pv[0][v]) >> 6) & 1023];
      float s1 = sin_[((base[1] + pu[1][u] + pv[1][v]) >> 6) & 1023];
      float s2 = sin_[((base[2] + pu[2][u] + pv[2][v]) >> 6) & 1023];
      float d = kLevel + amp * (0.5f * s0 + 0.3f * s1 + 0.2f * s2) - s;  // > 0: unter Wasser
      if (d > 0) {
        int idx = (int)(d * 170.0f);
        const uint8_t *c = pal_[idx > 255 ? 255 : idx];
        float cau = 0.88f + 0.12f * s2 * s1;  // schimmernde Lichtmuster
        float foam = d < 0.05f ? (1.0f - d * 20.0f) : 0.0f;
        p[0] = to8(c[0] * cau + 190.0f * foam);
        p[1] = to8(c[1] * cau + 200.0f * foam);
        p[2] = to8(c[2] * cau + 170.0f * foam);
      } else {
        float near = d > -0.06f ? (1.0f + d * 16.67f) : 0.0f;  // Schaumsaum knapp ueber dem Spiegel, schwach
        p[0] = to8(2 + 70.0f * near);
        p[1] = to8(4 + 110.0f * near);
        p[2] = to8(12 + 150.0f * near);
      }
    });
  }
}

// ------------------------------------------------------------------- Murmeln

Marbles::Marbles(const CubeLayout &layout, uint32_t seed) {
  rng_ = seed * 2654435761U + 31337U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  for (int i = 0; i < kMarbles; i++) {
    Marble &m = m_[i];
    m.face = (int)(rbits() % 6);
    skin_.place(m.face, 8 + rnd() * 48, 8 + rnd() * 48, m.p);
    random_heading(rng_, m.face, m.v);
    for (int k = 0; k < 3; k++) m.v[k] *= 0.4f;
    m.hue = (uint8_t)(i * 256 / kMarbles);
  }
  ensure();
}

bool Marbles::ensure() {
  bool fresh;
  uint8_t *m = life_pool_acquire(this, fresh);
  if (!m) return false;
  tf_.inten = m;
  tf_.hue = m + SkinGeo::CELLS;
  return true;
}

void Marbles::draw(const Marble &m) {
  int c = skin_.cell_of(m.p, m.face);
  tf_.deposit(c, 255, m.hue);
  int nb[4];
  skin_.neighbors4(c, nb);
  for (int k = 0; k < 4; k++) {
    tf_.deposit(nb[k], 235, m.hue);
    int nb2[4];
    skin_.neighbors4(nb[k], nb2);
    for (int j = 0; j < 4; j++) tf_.deposit(nb2[j], 130, m.hue);
  }
}

void Marbles::update(uint32_t dt_ms) {
  if (!ensure()) return;
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  tf_.decay(std::exp(-dt / 0.45f));
  const int sub = dt > 0.03f ? 3 : 1;
  const float h = dt / sub;
  for (int s = 0; s < sub; s++) {
    for (int i = 0; i < kMarbles; i++) {
      Marble &m = m_[i];
      float gt[3];
      SkinGeo::tangent(in_.down, m.face, gt);  // Hangabtrieb: Schwerkraft in der Flaechenebene
      for (int k = 0; k < 3; k++) m.v[k] += gt[k] * 3.2f * h;
      if (in_.shake > 0.5f) for (int k = 0; k < 3; k++) m.v[k] += (rnd() - 0.5f) * 2.5f * h * 10.0f;
      float fr = std::exp(-0.55f * h);
      float sp2 = 0;
      for (int k = 0; k < 3; k++) { m.v[k] *= fr; sp2 += m.v[k] * m.v[k]; }
      if (sp2 > 3.5f * 3.5f) { float sc = 3.5f / std::sqrt(sp2); for (int k = 0; k < 3; k++) m.v[k] *= sc; }
    }
    // Murmeln stossen sich ab
    for (int i = 0; i < kMarbles; i++)
      for (int j = i + 1; j < kMarbles; j++) {
        float d[3] = {m_[i].p[0] - m_[j].p[0], m_[i].p[1] - m_[j].p[1], m_[i].p[2] - m_[j].p[2]};
        float r2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
        if (r2 < 0.14f * 0.14f && r2 > 1e-8f) {
          float r = std::sqrt(r2), push = (0.14f - r) / r * 14.0f * h;
          float ti[3], tj[3];
          SkinGeo::tangent(d, m_[i].face, ti);
          float nd[3] = {-d[0], -d[1], -d[2]};
          SkinGeo::tangent(nd, m_[j].face, tj);
          for (int k = 0; k < 3; k++) { m_[i].v[k] += ti[k] * push; m_[j].v[k] += tj[k] * push; }
        }
      }
    for (int i = 0; i < kMarbles; i++) {
      Marble &m = m_[i];
      move_on_skin(skin_, m.p, m.v, m.face, h);
    }
  }
  for (int i = 0; i < kMarbles; i++) draw(m_[i]);
}

void Marbles::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!ensure()) return;
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const uint8_t *t = tf_.inten + (fc << 12), *hu = tf_.hue + (fc << 12);
    SKIN_FACE_LOOP(m, {
      int k = (v << 6) | u;
      int val = t[k];
      const uint8_t *c = hp_.c[hu[k]];
      // heller Kern: oberhalb 200 Richtung Weiss mischen
      int white = val > 200 ? (val - 200) * 3 : 0;
      p[0] = (uint8_t)std::min(255, (c[0] * val >> 8) + white);
      p[1] = (uint8_t)std::min(255, (c[1] * val >> 8) + white);
      p[2] = (uint8_t)std::min(255, (c[2] * val >> 8) + white);
    });
  }
}

// ------------------------------------------------------------------- Schlange

Snake::Snake(const CubeLayout &layout, uint32_t seed) {
  rng_ = seed * 2654435761U + 5150U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  restart();
  ensure();
}

bool Snake::ensure() {
  bool fresh;
  uint8_t *m = life_pool_acquire(this, fresh);
  if (!m) return false;
  tf_.inten = m;
  tf_.hue = m + SkinGeo::CELLS;
  return true;
}

void Snake::restart() {
  face_ = (int)(rbits() % 6);
  skin_.place(face_, 16 + rnd() * 32, 16 + rnd() * 32, p_);
  random_heading(rng_, face_, h_);
  len_ = kStartLen;
  int c = skin_.cell_of(p_, face_);
  for (int i = 0; i < kMaxLen + 8; i++) hist_[i] = (uint16_t)c;
  head_ = 0;
  hue0_ = (uint8_t)(rbits() & 255);
  new_apple();
}

void Snake::new_apple() {
  for (int tries = 0; tries < 20; tries++) {
    apple_face_ = (int)(rbits() % 6);
    skin_.place(apple_face_, 6 + rnd() * 52, 6 + rnd() * 52, apple_);
    via_ = (int)(rbits() % 4);
    float d[3] = {apple_[0] - p_[0], apple_[1] - p_[1], apple_[2] - p_[2]};
    if (SkinGeo::dot(d, d) > 0.8f * 0.8f) break;
  }
}

void Snake::step_move(float dist) {
  // Ziel: Apfel, dazu ein Zug in Richtung Schwerkraft (Kippen zieht die Schlange zur Seite)
  float want[3];
  for (int i = 0; i < 3; i++) want[i] = apple_[i] - p_[i];
  float tw[3];
  SkinGeo::tangent(want, face_, tw);
  SkinGeo::normalize(tw);
  float pw[3];
  const bool human = in_.pad_on;
  if (human) {  // Spieler: Controller-Richtung (ohne Richtung geradeaus), der Apfel zieht nicht
    if (pad_heading(face_, in_.pad_dx, in_.pad_dy, pw)) for (int i = 0; i < 3; i++) want[i] = pw[i];
    else for (int i = 0; i < 3; i++) want[i] = h_[i];
  } else {
    for (int i = 0; i < 3; i++) want[i] = tw[i];
  }
  if (!human && apple_face_ != face_ && apple_face_ % 3 == face_ % 3) {
    // Apfel auf der Gegenseite: der gerade Weg ist unbestimmt, daher ueber eine feste Seitenkante (via_) gehen
    int ax = (face_ + 1 + via_ / 2) % 3 == face_ % 3 ? (face_ + 2) % 3 : (face_ + 1 + via_ / 2) % 3;
    if (ax == face_ % 3) ax = (ax + 1) % 3;
    want[ax] += (via_ & 1) ? -3.0f : 3.0f;
  }
  steer_heading(h_, face_, want, 8.0f * dist / 0.75f);
  move_on_skin(skin_, p_, h_, face_, dist);
  int c = skin_.cell_of(p_, face_);
  if (c != hist_[head_]) {
    head_ = (head_ + 1) % (kMaxLen + 8);
    hist_[head_] = (uint16_t)c;
  }
  float d[3] = {apple_[0] - p_[0], apple_[1] - p_[1], apple_[2] - p_[2]};
  if (SkinGeo::dot(d, d) < 0.17f * 0.17f) {
    eaten_++;
    len_ += 8;
    if (len_ > kMaxLen) { len_ = kStartLen; games_++; hue0_ += 70; }  // voll: von vorn mit anderer Farbe
    new_apple();
  }
}

void Snake::update(uint32_t dt_ms) {
  if (!ensure()) return;
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  t_ += dt;
  acc_ += 0.75f * dt;  // Geschwindigkeit: 0,75 Einheiten/s
  const float step = SkinGeo::kPitch;
  int guard = 0;
  while (acc_ >= step && guard++ < 12) { acc_ -= step; step_move(step); }
  // Zeichnen: Spurfeld neu aufbauen
  tf_.clear();
  const int total = kMaxLen + 8;
  for (int i = 0; i < len_; i++) {
    int c = hist_[(head_ - i + total * 2) % total];
    int inten = 255 - 170 * i / len_;
    tf_.deposit(c, inten, (uint8_t)(hue0_ + i * 2));
    if (i < 3) {
      int nb[4];
      skin_.neighbors4(c, nb);
      for (int k = 0; k < 4; k++) tf_.deposit(nb[k], inten * 6 / 10, (uint8_t)(hue0_ + i * 2));
    }
  }
  // Apfel: rot, pulsiert
  int ac = skin_.cell_of(apple_, apple_face_);
  int pulse = 170 + (int)(85.0f * (0.5f + 0.5f * std::sin(t_ * 7.0f)));
  tf_.deposit(ac, 255, 0);
  int nb[4];
  skin_.neighbors4(ac, nb);
  for (int k = 0; k < 4; k++) {
    tf_.deposit(nb[k], pulse, 0);
    int nb2[4];
    skin_.neighbors4(nb[k], nb2);
    for (int j = 0; j < 4; j++) tf_.deposit(nb2[j], pulse / 3, 0);
  }
}

void Snake::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!ensure()) return;
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const uint8_t *t = tf_.inten + (fc << 12), *hu = tf_.hue + (fc << 12);
    SKIN_FACE_LOOP(m, {
      int k = (v << 6) | u;
      int val = t[k];
      const uint8_t *c = hp_.c[hu[k]];
      p[0] = (uint8_t)(c[0] * val >> 8);
      p[1] = (uint8_t)(c[1] * val >> 8);
      p[2] = (uint8_t)(c[2] * val >> 8);
    });
  }
}

// ------------------------------------------------------------------- Schwarm

Boids::Boids(const CubeLayout &layout, uint32_t seed) {
  rng_ = seed * 2654435761U + 8086U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  for (int g = 0; g < 4; g++) {
    int face = (int)(rbits() % 6);
    float cu = 10 + rnd() * 44, cv = 10 + rnd() * 44;
    for (int i = 0; i < kBoids / 4; i++) {
      Boid &b = b_[g * (kBoids / 4) + i];
      b.face = face;
      b.group = (uint8_t)g;
      skin_.place(face, cu + (rnd() - 0.5f) * 8, cv + (rnd() - 0.5f) * 8, b.p);
      random_heading(rng_, face, b.h);
    }
  }
  pred_.face = (int)(rbits() % 6);
  skin_.place(pred_.face, 32, 32, pred_.p);
  random_heading(rng_, pred_.face, pred_.h);
  pred_.group = 255;
  ensure();
}

bool Boids::ensure() {
  bool fresh;
  uint8_t *m = life_pool_acquire(this, fresh);
  if (!m) return false;
  tf_.inten = m;
  tf_.hue = m + SkinGeo::CELLS;
  return true;
}

void Boids::update(uint32_t dt_ms) {
  if (!ensure()) return;
  float dt = dt_ms * 0.001f;
  if (dt > 0.08f) dt = 0.08f;
  tf_.decay(std::exp(-dt / 0.33f));
  const float R2 = 0.42f * 0.42f, S2 = 0.13f * 0.13f, PR2 = 0.55f * 0.55f;
  const float speed = 0.55f, maxturn = 3.4f * dt;
  // Raubfisch: wandert, folgt langsam der Schwerkraft nicht, schwenkt zufaellig
  pred_turn_ += (rnd() - 0.5f) * 6.0f * dt;
  pred_turn_ *= std::exp(-1.5f * dt);
  {
    float o[3];
    SkinGeo::rotate(pred_.h, pred_.face, std::cos(pred_turn_ * dt), std::sin(pred_turn_ * dt), o);
    SkinGeo::normalize(o);
    for (int i = 0; i < 3; i++) pred_.h[i] = o[i];
    // dem naechsten Schwarmmitglied nachsetzen, sobald es nah genug ist
    float best = 1e9f; int bi = -1;
    for (int i = 0; i < kBoids; i++) {
      float d[3] = {b_[i].p[0] - pred_.p[0], b_[i].p[1] - pred_.p[1], b_[i].p[2] - pred_.p[2]};
      float r2 = SkinGeo::dot(d, d);
      if (r2 < best) { best = r2; bi = i; }
    }
    if (bi >= 0 && best < 0.9f * 0.9f) {
      float want[3] = {b_[bi].p[0] - pred_.p[0], b_[bi].p[1] - pred_.p[1], b_[bi].p[2] - pred_.p[2]};
      steer_heading(pred_.h, pred_.face, want, 2.2f * dt);
    }
    move_on_skin(skin_, pred_.p, pred_.h, pred_.face, 0.62f * dt);
  }
  for (int i = 0; i < kBoids; i++) {
    Boid &b = b_[i];
    float align[3] = {0, 0, 0}, cent[3] = {0, 0, 0}, sep[3] = {0, 0, 0};
    int n = 0;
    for (int j = 0; j < kBoids; j++) {
      if (j == i) continue;
      const Boid &o = b_[j];
      float d[3] = {o.p[0] - b.p[0], o.p[1] - b.p[1], o.p[2] - b.p[2]};
      float r2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
      if (r2 > R2) continue;
      if (r2 < S2) { float k = 1.0f / (r2 + 0.003f); for (int c = 0; c < 3; c++) sep[c] -= d[c] * k; }
      if (o.group != b.group) continue;
      n++;
      for (int c = 0; c < 3; c++) { align[c] += o.h[c]; cent[c] += d[c]; }
    }
    float want[3] = {b.h[0] * 0.8f, b.h[1] * 0.8f, b.h[2] * 0.8f};
    if (n > 0) {
      float inv = 1.0f / n;
      for (int c = 0; c < 3; c++) want[c] += 1.0f * align[c] * inv + 1.3f * cent[c] * inv;
    }
    for (int c = 0; c < 3; c++) want[c] += 0.02f * sep[c];
    float dp[3] = {b.p[0] - pred_.p[0], b.p[1] - pred_.p[1], b.p[2] - pred_.p[2]};
    float pr2 = SkinGeo::dot(dp, dp);
    float mt = maxturn;
    if (pr2 < PR2) { float k = (1.0f - pr2 / PR2) * 5.0f / (std::sqrt(pr2) + 0.05f); for (int c = 0; c < 3; c++) want[c] += dp[c] * k; mt *= 1.8f; }
    for (int c = 0; c < 3; c++) want[c] += (rnd() - 0.5f) * 0.5f;
    steer_heading(b.h, b.face, want, mt);
    move_on_skin(skin_, b.p, b.h, b.face, speed * dt * (pr2 < PR2 ? 1.5f : 1.0f));
  }
  static const uint8_t group_hue[4] = {20, 95, 150, 215};  // Orange, Gruen, Tuerkis/Blau, Magenta
  for (int i = 0; i < kBoids; i++) {
    int c = skin_.cell_of(b_[i].p, b_[i].face);
    uint8_t hue = group_hue[b_[i].group & 3];
    tf_.deposit(c, 255, hue);
    int nb[4];
    skin_.neighbors4(c, nb);
    for (int k = 0; k < 4; k++) tf_.deposit(nb[k], 120, hue);
  }
  int pc = skin_.cell_of(pred_.p, pred_.face);
  tf_.deposit(pc, 255, 0);
  int nb[4];
  skin_.neighbors4(pc, nb);
  for (int k = 0; k < 4; k++) {
    tf_.deposit(nb[k], 255, 0);
    int nb2[4];
    skin_.neighbors4(nb[k], nb2);
    for (int j = 0; j < 4; j++) tf_.deposit(nb2[j], 150, 0);
  }
}

void Boids::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!ensure()) return;
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const uint8_t *t = tf_.inten + (fc << 12), *hu = tf_.hue + (fc << 12);
    SKIN_FACE_LOOP(m, {
      int k = (v << 6) | u;
      int val = t[k];
      const uint8_t *c = hp_.c[hu[k]];
      p[0] = (uint8_t)(c[0] * val >> 8);
      p[1] = (uint8_t)(c[1] * val >> 8);
      p[2] = (uint8_t)(c[2] * val >> 8);
    });
  }
}

}  // namespace cube
