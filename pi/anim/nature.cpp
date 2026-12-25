#include "nature.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace cube {

namespace {

constexpr float kTwoPi = 6.28318530718f;

// Sinus/Kosinus aus einer Tabelle (1024 Eintraege): schnell auf dem ESP, Eingang beliebig (|x| < 25)
struct SinTab {
  float t[1024];
  SinTab() { for (int i = 0; i < 1024; i++) t[i] = std::sin(kTwoPi * i / 1024.0f); }
};
const SinTab &sintab() { static const SinTab s; return s; }
inline float fsin(float x) { return sintab().t[(int)(x * 162.97466f + 8192.0f) & 1023]; }
inline float fcos(float x) { return fsin(x + 1.5707963f); }

}  // namespace

// ------------------------------------------------------------------ Stroemung

Flow::Flow(const CubeLayout &layout, uint32_t seed) {
  rng_ = seed * 2654435761U + 2024U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  pt_ = (P *)life_alloc(sizeof(P) * kParticles, false);
  if (pt_)
    for (int i = 0; i < kParticles; i++) { respawn(pt_[i]); pt_[i].age = (uint16_t)(rbits() % 600); }
  ensure();
}

Flow::~Flow() { life_free(pt_); }

bool Flow::ensure() {
  bool fresh;
  uint8_t *m = life_pool_acquire(this, fresh);
  if (!m) return false;
  tf_.inten = m;
  tf_.hue = m + SkinGeo::CELLS;
  return true;
}

void Flow::respawn(P &q) {
  q.face = (uint8_t)(rbits() % 6);
  skin_.place(q.face, 1 + rnd() * 62, 1 + rnd() * 62, q.p);
  q.hue = (uint8_t)(rbits() & 255);
  q.age = 0;
}

void Flow::flow_at(const float p[3], float v[3]) const {
  // ABC-Fluss (Arnold-Beltrami-Childress): geschlossene Wirbel in 3D; die Gewichte driften langsam
  const float A = 1.0f, B = 0.6f + 0.4f * std::sin(0.07f * t_), C = 0.5f + 0.5f * std::sin(0.05f * t_ + 1.0f);
  const float k = 2.4f, ph = 0.25f * t_;
  float x = p[0] * k + ph, y = p[1] * k - 0.7f * ph, z = p[2] * k + 0.5f * ph;
  v[0] = A * fsin(z) + C * fcos(y);
  v[1] = B * fsin(x) + A * fcos(z);
  v[2] = C * fsin(y) + B * fcos(x);
}

void Flow::update(uint32_t dt_ms) {
  if (!ensure() || !pt_) return;
  float dt = dt_ms * 0.001f;
  if (dt > 0.08f) dt = 0.08f;
  t_ += dt;
  tf_.decay(std::exp(-dt / 0.45f));
  const float gscale = 0.12f;
  for (int i = 0; i < kParticles; i++) {
    P &q = pt_[i];
    float v[3];
    flow_at(q.p, v);
    float vt[3], g[3];
    SkinGeo::tangent(v, q.face, vt);
    SkinGeo::tangent(in_.down, q.face, g);
    for (int k = 0; k < 3; k++) vt[k] += g[k] * gscale * 3.0f;
    float sp = std::sqrt(vt[0] * vt[0] + vt[1] * vt[1] + vt[2] * vt[2]);
    if (sp < 1e-4f) { respawn(q); continue; }
    float h[3] = {vt[0] / sp, vt[1] / sp, vt[2] / sp};
    float dist = sp * 0.30f * dt;
    int f = q.face;
    move_on_skin(skin_, q.p, h, f, dist);
    q.face = (uint8_t)f;
    int c = skin_.cell_of(q.p, q.face);
    // Helligkeit: schnelle Teilchen heller
    int inten = 150 + (int)std::min(105.0f, sp * 90.0f);
    uint8_t hue = (uint8_t)((int)(q.p[0] * 50.0f + q.p[1] * 70.0f + q.p[2] * 30.0f + t_ * 12.0f) + (q.hue >> 4));
    tf_.deposit(c, inten, hue);
    int nb[4];
    skin_.neighbors4(c, nb);
    for (int k = 0; k < 4; k++) tf_.deposit(nb[k], inten * 2 / 5, hue);
    if (++q.age > 700 + (i & 255)) respawn(q);  // ca. 12-16 s, dann neu verteilt
  }
}

void Flow::render(Frame &f) {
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

// ------------------------------------------------------------------ Gluehwuermchen

Fireflies::Fireflies(const CubeLayout &layout, uint32_t seed) {
  rng_ = seed * 2654435761U + 6174U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  for (Fly &q : fl_) {
    q.face = (int)(rbits() % 6);
    skin_.place(q.face, 4 + rnd() * 56, 4 + rnd() * 56, q.p);
    random_heading(rng_, q.face, q.h);
    q.phase = rnd();
    q.freq = 0.39f + rnd() * 0.03f;
    q.hue = (uint8_t)(48 + (rbits() % 24));  // gelbgruen
  }
  ensure();
}

bool Fireflies::ensure() {
  bool fresh;
  uint8_t *m = life_pool_acquire(this, fresh);
  if (!m) return false;
  tf_.inten = m;
  tf_.hue = m + SkinGeo::CELLS;
  return true;
}

float Fireflies::sync_order() const {
  float c = 0, s = 0;
  for (const Fly &q : fl_) { c += std::cos(kTwoPi * q.phase); s += std::sin(kTwoPi * q.phase); }
  return std::sqrt(c * c + s * s) / kFlies;
}

void Fireflies::update(uint32_t dt_ms) {
  if (!ensure()) return;
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  tf_.decay(std::exp(-dt / 0.16f));
  bool flashed[kFlies];
  for (int i = 0; i < kFlies; i++) {
    Fly &q = fl_[i];
    q.phase += q.freq * dt;
    flashed[i] = false;
    if (q.phase >= 1.0f) { q.phase -= 1.0f; flashed[i] = true; }
    // langsam herumtreiben
    float want[3] = {q.h[0] + (rnd() - 0.5f) * 1.2f, q.h[1] + (rnd() - 0.5f) * 1.2f, q.h[2] + (rnd() - 0.5f) * 1.2f};
    steer_heading(q.h, q.face, want, 2.0f * dt);
    float sp = 0.16f * (in_.shake > 0.5f ? 3.0f : 1.0f);
    move_on_skin(skin_, q.p, q.h, q.face, sp * dt);
  }
  // Pulskopplung: wer in der Naehe blinkt, schiebt den eigenen Takt etwas vor
  for (int i = 0; i < kFlies; i++) {
    if (!flashed[i]) continue;
    for (int j = 0; j < kFlies; j++) {
      if (j == i) continue;
      float d[3] = {fl_[j].p[0] - fl_[i].p[0], fl_[j].p[1] - fl_[i].p[1], fl_[j].p[2] - fl_[i].p[2]};
      if (d[0] * d[0] + d[1] * d[1] + d[2] * d[2] < 0.9f * 0.9f) {
        // Phasenantwort: wer kurz nach dem letzten Blitz liegt (Phase < 0,5), wird gebremst, wer kurz davor liegt, beschleunigt -> Gleichtakt
        float &ph = fl_[j].phase;
        ph -= 0.035f * std::sin(kTwoPi * ph);
        if (ph >= 1.0f) { ph = 0.0f; flashed[j] = flashed[j] || (j > i); }
        if (ph < 0.0f) ph = 0.0f;
      }
    }
  }
  if (in_.shake > 0.6f) for (Fly &q : fl_) q.phase = rnd();  // aufgescheucht: Takt weg
  for (Fly &q : fl_) {
    // Blitz: beim Phasenanfang hell, klingt ueber ca. 0,35 Phasen ab; dazwischen schwaches Glimmen
    float b = q.phase < 0.35f ? 1.0f - q.phase / 0.35f : 0.0f;
    b = b * b;
    int c = skin_.cell_of(q.p, q.face);
    int inten = 45 + (int)(210.0f * b);
    tf_.deposit(c, inten, q.hue);
    int nb[4];
    skin_.neighbors4(c, nb);
    for (int k = 0; k < 4; k++) tf_.deposit(nb[k], (int)(20 + 120 * b), q.hue);
    if (b > 0.5f)
      for (int k = 0; k < 4; k++) {
        int n2[4];
        skin_.neighbors4(nb[k], n2);
        for (int j = 0; j < 4; j++) tf_.deposit(n2[j], (int)(70 * b), q.hue);
      }
  }
}

void Fireflies::render(Frame &f) {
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

// ------------------------------------------------------------------ Galaxie

Galaxy::Galaxy(const CubeLayout &layout, uint32_t seed) {
  (void)seed;
  make_panel_maps(layout, pm_);
  for (int i = 0; i < 256; i++) sin_[i] = std::sin(kTwoPi * i / 256.0f);
  static const ColorStop st[] = {{0, 0, 0, 6}, {50, 20, 10, 70}, {110, 80, 40, 170}, {170, 200, 90, 190}, {220, 255, 190, 150}, {255, 255, 250, 235}};
  build_palette(pal_, st, 6, false);
  for (int i = 0; i < 256; i++) tinv_[i] = 1.0f / (2.5f + 4.0f * (float)i / 255.0f);
}

void Galaxy::update(uint32_t dt_ms) {
  float dt = dt_ms * 0.001f;
  t_ += dt;
  ts_ += dt;
  spin_ += dt * 0.55f / kTwoPi * 256.0f * 0.4f;  // ca. 0,09 U/s
  if (spin_ > 1e6f) spin_ -= 1e6f;
}

void Galaxy::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!az_.ok()) return;
  const int spin = (int)spin_;
  const double ts = ts_;
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const uint8_t *an = az_.face(fc);
    const int h0 = hm_.h0[fc], hu = hm_.hu[fc], hv = hm_.hv[fc];
    SKIN_FACE_LOOP(m, {
      int k = (v << 6) | u;
      int h = (h0 + hu * u + hv * v) >> 6;  // 0..1024
      int hn = h < 512 ? h : 1024 - h;      // Abstand zur naeheren Ecke (0..512)
      // Spirale: zwei Arme, der Winkel dreht sich mit der Entfernung vom Kern (Fixpunkt: 256 = volle Runde)
      int ph = (2 * (an[k] - spin) + (hn * 5 >> 2)) & 255;  // 2 Arme: doppelte Frequenz
      float arm = 0.5f + 0.5f * sin_[ph];
      arm *= arm;
      int core = hn < 140 ? (140 - hn) * 255 / 140 : 0;
      float env = 1.0f - hn * (1.0f / 600.0f);
      if (env < 0.12f) env = 0.12f;
      int val = (int)(arm * env * env * 200.0f) + core * core / 255;
      // Sternenstaub: jeder Pixel hat eine eigene Dauer und Phase. In jedem Durchgang entscheidet ein Zufallswert, ob dort ein Stern
      // aufglimmt; die Helligkeit folgt einer weichen Glocke (0 am Anfang und am Ende), also springt nichts, und der naechste Stern
      // kann an einer anderen Stelle erscheinen. Die Arme machen die Sterne heller, aendern aber nicht, ob einer da ist.
      const uint32_t hs = hash32((uint32_t)(fc << 12 | k) * 2654435761U + 0x9E3779B9U);
      const float tinv = tinv_[hs & 255];
      const double cyc = ts * (double)tinv + (double)((hs >> 8) & 0xFFFF) * (1.0 / 65536.0);
      const long long n = (long long)cyc;
      const float x = (float)(cyc - (double)n);  // Rest in double gerechnet: auch nach Tagen Laufzeit noch glatt
      const uint32_t hh = hash32(hs ^ ((uint32_t)n * 0x85EBCA6Bu));
      if ((hh & 255) < 9) {
        const float s = sin_[(int)(x * 128.0f) & 255];  // sin(pi * x): 0 .. 1 .. 0
        const float amp = (0.3f + 0.7f * arm) * s * s;
        val += (int)((70 + ((hh >> 8) & 63)) * amp);
      }
      if (val > 255) val = 255;
      const uint8_t *c = pal_[val];
      p[0] = c[0]; p[1] = c[1]; p[2] = c[2];
    });
  }
}

// ------------------------------------------------------------------ Wellenwanne

Ripples::Ripples(const CubeLayout &layout, uint32_t seed) : graph(N, 1.15f) {
  rng_ = seed * 2654435761U + 1717U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  static const ColorStop st[] = {{0, 0, 0, 12}, {60, 0, 6, 50}, {96, 2, 24, 90}, {150, 20, 110, 200}, {210, 150, 225, 255}, {255, 255, 255, 255}};
  build_palette(pal_, st, 6, false);
  ensure();
}

Ripples::~Ripples() {}

bool Ripples::ensure() {
  bool fresh;
  uint8_t *m = life_pool_acquire(this, fresh);
  if (!m) return false;
  h_ = (int16_t *)m;
  v_ = h_ + CELLS;
  if (fresh) {
    for (int i = 0; i < 6; i++) drop((int)(rbits() % CELLS), 6000);
  }
  return true;
}

void Ripples::drop(int cell, int amp) {
  if (!h_) return;
  // Weicher Buckel (Mitte, Nachbarn, Nachbarn der Nachbarn): regt nur langsame Wellen an. Die Masse wird in step() wieder ausgeglichen.
  auto add = [&](int c, int a) { h_[c] = (int16_t)std::max(-30000, std::min(30000, h_[c] + a)); };
  add(cell, amp);
  for (uint32_t k = graph.off[cell]; k < graph.off[cell + 1]; k++) {
    int j = graph.idx[k];
    add(j, amp * 3 / 4);
    for (uint32_t k2 = graph.off[j]; k2 < graph.off[j + 1]; k2++) {
      int j2 = graph.idx[k2];
      if (j2 != cell) add(j2, amp / 3);
    }
  }
}

void Ripples::step() {
  if (!ensure()) return;
  const uint32_t *off = graph.off;
  const uint16_t *idx = graph.idx;
  for (int i = 0; i < CELLS; i++) {
    int s = 0;
    const uint32_t a = off[i], b = off[i + 1];
    for (uint32_t k = a; k < b; k++) s += h_[idx[k]];
    int lap = s - (int)(b - a) * h_[i];
    int v = v_[i] + (lap * 7) / 32;  // c^2 = 7/32 = 0,22; Division (zur Null gerundet) statt Shift: kein Drift
    v -= v / 90;                     // Daempfung: Wellen laufen in ca. 8 s aus, Rundungsrauschen verschwindet
    if (v > 30000) v = 30000;  // nur Sicherung: bei Begrenzung geht Masse verloren
    if (v < -30000) v = -30000;
    v_[i] = (int16_t)v;
  }
  for (int i = 0; i < CELLS; i++) {
    int h = h_[i] + v_[i];
    h -= h / 1024;
    if (h > 30000) h = 30000;
    if (h < -30000) h = -30000;
    h_[i] = (int16_t)h;
  }
  long sum = 0;
  for (int i = 0; i < CELLS; i++) sum += h_[i];
  const int mean = (int)(sum / CELLS);
  if (mean != 0) for (int i = 0; i < CELLS; i++) h_[i] = (int16_t)(h_[i] - mean);  // Wasserspiegel bleibt im Mittel auf Null
}

int Ripples::energy() {
  if (!ensure()) return 0;
  long s = 0;
  for (int i = 0; i < CELLS; i++) s += std::abs((int)h_[i]);
  return (int)(s / CELLS);
}

void Ripples::update(uint32_t dt_ms) {
  if (!ensure()) return;
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  shake_cool_ -= dt;
  rain_ -= dt;
  if (rain_ <= 0) { rain_ = 0.4f + rnd() * 0.9f; drop((int)(rbits() % CELLS), 2500 + (int)(rnd() * 2500)); }
  if (in_.shake > 0.5f && shake_cool_ <= 0) {
    shake_cool_ = 0.25f;
    for (int i = 0; i < 4; i++) drop((int)(rbits() % CELLS), 8000);
  }
  step_acc_ += 42.0f * dt;
  int n = (int)step_acc_;
  step_acc_ -= (float)n;
  if (n > 4) n = 4;
  for (int i = 0; i < n; i++) step();
}

void Ripples::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!ensure()) return;
  const Up2x &U = up2x();
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const int16_t *a = h_ + fc * N * N;
    SKIN_FACE_LOOP(m, {
      const int16_t *r0 = a + U.i0[v] * N, *r1 = a + U.i1[v] * N;
      int fu = U.w1[u], fv = U.w1[v];
      int top = r0[U.i0[u]] * (4 - fu) + r0[U.i1[u]] * fu;
      int bot = r1[U.i0[u]] * (4 - fu) + r1[U.i1[u]] * fu;
      int val = (top * (4 - fv) + bot * fv) >> 4;  // -30000..30000
      int idx = 96 + (val >> 3);                   // Ruhe = dunkles Blau, Wellenberge hell
      if (idx < 0) idx = 0;
      if (idx > 255) idx = 255;
      const uint8_t *c = pal_[idx];
      p[0] = c[0]; p[1] = c[1]; p[2] = c[2];
    });
  }
}

}  // namespace cube
