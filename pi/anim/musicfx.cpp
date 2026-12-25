#include "musicfx.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace cube {

namespace {

constexpr float kPi = 3.14159265f;

inline uint8_t clamp8(int v) { return v < 0 ? 0 : (v > 255 ? 255 : (uint8_t)v); }
inline float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
inline uint32_t hash32(uint32_t x) {
  x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
  return x;
}

// Sinus aus Tabelle (Eingabe im Bogenmass), fuer die Pixelschleifen
float g_sin[1025];
struct SinInit {
  SinInit() { for (int i = 0; i <= 1024; i++) g_sin[i] = std::sin((float)i * (2.0f * kPi / 1024.0f)); }
} g_sin_init;
inline float fsin(float x) {
  float u = x * 0.15915494f;
  u -= std::floor(u);
  const float f = u * 1024.0f;
  const int i = (int)f;
  const float fr = f - (float)i;
  return g_sin[i] + (g_sin[i + 1] - g_sin[i]) * fr;
}

const HuePalette &hue_pal() {
  static HuePalette h;
  return h;
}
inline int hue256(float deg) { return (int)(deg * (256.0f / 360.0f)) & 255; }

// Farbton (0..255) in Helligkeit val (0..1), white (0..1) mischt zu Weiss
inline void put_hv(uint8_t *p, const HuePalette &hp, int hue, float val, float white) {
  if (val > 1.0f) val = 1.0f;
  if (val <= 0.0f) { p[0] = p[1] = p[2] = 0; return; }
  const uint8_t *c = hp.c[hue & 255];
  p[0] = clamp8((int)((c[0] + (255 - c[0]) * white) * val));
  p[1] = clamp8((int)((c[1] + (255 - c[1]) * white) * val));
  p[2] = clamp8((int)((c[2] + (255 - c[2]) * white) * val));
}

// Raumlage und Winkel je Zelle der Wuerfelhaut (einmal berechnet, von allen Musik-Animationen genutzt)
struct MusicGeo {
  std::vector<float> x, y, z, t, phi, band;
  MusicGeo() {
    const int n = SkinGeo::CELLS;
    x.resize(n); y.resize(n); z.resize(n); t.resize(n); phi.resize(n); band.resize(n);
    SkinGeo sk;
    const float e1[3] = {0.70710678f, -0.70710678f, 0.0f}, e2[3] = {0.40824829f, 0.40824829f, -0.81649658f};
    for (int c = 0; c < n; c++) {
      float p[3];
      sk.cell_pos(c, p);
      x[c] = p[0]; y[c] = p[1]; z[c] = p[2];
      const float h = (p[0] + p[1] + p[2]) * 0.57735027f;   // -1.73 (untere Ecke) .. +1.73 (obere Ecke)
      t[c] = clamp01((h + 1.7320508f) / 3.4641016f);
      const float a = std::atan2(SkinGeo::dot(p, e2), SkinGeo::dot(p, e1));   // -pi..pi um die Raumdiagonale
      phi[c] = a / (2.0f * kPi) + 0.5f;
      band[c] = std::fabs(a) / kPi * 15.0f;   // gespiegelt, 0..15 wie bei Musik
    }
  }
};
const MusicGeo &mgeo() {
  static MusicGeo g;
  return g;
}

inline void norm3(float v[3]) {
  const float n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
  if (n > 1e-6f) { v[0] /= n; v[1] /= n; v[2] /= n; }
}

}  // namespace

// ------------------------------------------------------------------- Basis

void MusicFx::update(uint32_t dt_ms) {
  const float dt = std::min(0.1f, dt_ms * 0.001f);
  dt_ = dt;
  t_ += dt;
  for (int b = 0; b < 16; b++) {
    const float v = clamp01(in_.bands[b]);
    bar_[b] = v > bar_[b] ? bar_[b] + (v - bar_[b]) * std::min(1.0f, dt * 40.0f) : bar_[b] + (v - bar_[b]) * std::min(1.0f, dt * 8.0f);
    if (bar_[b] >= peak_[b]) { peak_[b] = bar_[b]; peak_hold_[b] = 0.3f; }
    else { peak_hold_[b] -= dt; if (peak_hold_[b] < 0) peak_[b] -= dt * 0.8f; if (peak_[b] < bar_[b]) peak_[b] = bar_[b]; }
  }
  float sb = 0, sm = 0, st = 0;
  for (int b = 0; b < 4; b++) sb += bar_[b];
  for (int b = 4; b < 10; b++) sm += bar_[b];
  for (int b = 10; b < 16; b++) st += bar_[b];
  bass_ = std::min(1.0f, sb / 4.0f * 1.3f);
  mid_ = std::min(1.0f, sm / 6.0f * 1.4f);
  treb_ = std::min(1.0f, st / 6.0f * 1.6f);
  const float lv = clamp01(in_.level);
  lvl_ += (lv - lvl_) * std::min(1.0f, dt * (lv > lvl_ ? 25.0f : 5.0f));
  beat_ = false;
  if (in_.beat_id != last_beat_) { last_beat_ = in_.beat_id; beat_ = true; beats_++; flash_ = 1.0f; hue_ += 37.0f; }
  flash_ *= std::exp(-dt / 0.13f);
  hue_ += dt * 18.0f;
  while (hue_ >= 360.0f) hue_ -= 360.0f;
  step(dt);
}

// ------------------------------------------------------------------- Schockwelle

MusicShock::MusicShock(const CubeLayout &layout) : MusicFx(layout) { mgeo(); }

int MusicShock::active() const {
  int n = 0;
  for (const Wave &w : w_) n += w.on;
  return n;
}

void MusicShock::spawn(float amp, float speed) {
  int slot = -1;
  for (int i = 0; i < kWaves; i++) if (!w_[i].on) { slot = i; break; }
  if (slot < 0) {   // alle belegt: die aelteste (am weitesten unten) ersetzen
    slot = 0;
    for (int i = 1; i < kWaves; i++) if (w_[i].pos < w_[slot].pos) slot = i;
  }
  Wave &w = w_[slot];
  w.on = true; w.pos = 1.05f; w.amp = amp; w.speed = speed; w.hue = hue_;
}

void MusicShock::step(float dt) {
  for (Wave &w : w_) {
    if (!w.on) continue;
    w.pos -= w.speed * dt;
    if (w.pos < -0.32f) w.on = false;
  }
  if (beat_) {
    spawn(0.55f + 0.45f * std::min(1.0f, lvl_ * 1.6f), 0.85f + 0.9f * bass_);
    idle_ = 0;
  } else {
    idle_ += dt;
    if (lvl_ < 0.04f && idle_ > 2.6f) { spawn(0.42f, 0.7f); idle_ = 0; }   // ohne Ton: ab und zu eine sanfte Welle
  }
}

void MusicShock::render(Frame &f) {
  uint8_t *out = f.raw();
  const MusicGeo &g = mgeo();
  const HuePalette &hp = hue_pal();
  struct A { float pos, amp, hue, fw; } act[kWaves];
  int na = 0;
  for (const Wave &w : w_)
    if (w.on) act[na++] = {w.pos, w.amp, w.hue, 0.035f + 0.03f * w.amp};
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    SKIN_FACE_LOOP(m, {
      const int k = (fc << 12) | (v << 6) | u;
      const float t = g.t[k];
      float best = 0, front = 0, bh = hue_;
      for (int i = 0; i < na; i++) {
        const float e = t - act[i].pos;
        const float ae = e < 0 ? -e : e;
        float a = 0, fr = 0;
        if (ae < act[i].fw) fr = 1.0f - ae / act[i].fw;
        if (e > 0 && e < 0.30f) { const float q = 1.0f - e / 0.30f; a = q * q * 0.45f; }   // Schweif hinter der Front (oben)
        if (fr > a) a = fr;
        a *= act[i].amp;
        if (a > best) { best = a; front = fr * act[i].amp; bh = act[i].hue + e * 110.0f; }
      }
      float t5 = t * t; t5 = t5 * t5 * t;
      const float base = 0.02f + 0.30f * lvl_ * t5;   // obere Ecke glimmt mit dem Pegel
      const float val = (best > base ? best : base) + 0.10f * flash_ * t * t;
      put_hv(p, hp, hue256(best > base ? bh : hue_), val, front * front * 0.6f);
    });
  }
}

// ------------------------------------------------------------------- Wasserfall

MusicFall::MusicFall(const CubeLayout &layout) : MusicFx(layout) {
  mgeo();
  static const ColorStop st[] = {{0, 0, 0, 8}, {50, 30, 0, 110}, {110, 190, 20, 130}, {175, 255, 140, 30}, {230, 255, 235, 120}, {255, 255, 255, 230}};
  build_palette(pal_, st, 6, false);
}

void MusicFall::step(float dt) {
  if (beat_) pend_ = true;
  const float iv = 0.05f;   // 20 Zeilen je Sekunde
  acc_ += dt;
  while (acc_ >= iv) {
    acc_ -= iv;
    head_ = (head_ + kRows - 1) % kRows;
    // Ohne Ton laeuft ein schwaches, langsames Wellenmuster mit, damit der Wasserfall nicht ganz dunkel bleibt
    const float quiet = 1.0f - std::min(1.0f, lvl_ * 12.0f);
    for (int b = 0; b < 16; b++) hist_[head_][b] = std::max(std::min(1.0f, bar_[b] * 1.25f), quiet * 0.16f * std::pow(std::max(0.0f, std::sin(t_ * 1.1f + (float)b * 0.8f)), 2.0f));
    row_beat_[head_] = pend_ ? 1.0f : 0.0f;
    pend_ = false;
  }
  frac_ = acc_ / iv;
}

void MusicFall::render(Frame &f) {
  uint8_t *out = f.raw();
  const MusicGeo &g = mgeo();
  const float span = (float)(kRows - 3);
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    SKIN_FACE_LOOP(m, {
      const int k = (fc << 12) | (v << 6) | u;
      float idx = (1.0f - g.t[k]) * span - frac_;   // Zeilen unterhalb der neuesten
      if (idx < 0) idx = 0;
      const int i0 = (int)idx;
      const float fi = idx - (float)i0;
      const int r0 = (head_ + i0) % kRows, r1 = (head_ + i0 + 1) % kRows;
      const float bp = g.band[k];
      int b0 = (int)bp;
      if (b0 > 14) b0 = 14;
      const float fb = bp - (float)b0;
      const float a0 = hist_[r0][b0] + (hist_[r0][b0 + 1] - hist_[r0][b0]) * fb;
      const float a1 = hist_[r1][b0] + (hist_[r1][b0 + 1] - hist_[r1][b0]) * fb;
      float val = a0 + (a1 - a0) * fi;
      val = val * (1.4f - 0.4f * val);   // leicht nach oben gebogen, aber ohne die leisen Teile aufzublasen
      const int pi = (int)(val * 255.0f);
      const uint8_t *c = pal_[pi > 255 ? 255 : pi];
      const float rb = (row_beat_[r0] + (row_beat_[r1] - row_beat_[r0]) * fi) * 70.0f;
      p[0] = clamp8(c[0] + (int)rb); p[1] = clamp8(c[1] + (int)rb); p[2] = clamp8(c[2] + (int)rb);
    });
  }
}

// ------------------------------------------------------------------- Fluessigkeit

MusicLiquid::MusicLiquid(const CubeLayout &layout) : MusicFx(layout) {
  mgeo();
  level_ = -1.7320508f + 3.4641016f * fill_;
}

void MusicLiquid::step(float dt) {
  float d[3] = {in_.down[0], in_.down[1], in_.down[2]};
  const float n = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
  if (n > 0.2f) {
    // Ungeglaettet mitteln und erst danach normieren: so dreht sich die Richtung auch bei einer Umkehr um 180 Grad (der Mittelwert geht durch Null)
    const float k = std::min(1.0f, dt * 5.0f);
    for (int i = 0; i < 3; i++) gs_[i] += (d[i] / n - gs_[i]) * k;
    const float gn = std::sqrt(gs_[0] * gs_[0] + gs_[1] * gs_[1] + gs_[2] * gs_[2]);
    if (gn > 0.05f) for (int i = 0; i < 3; i++) gd_[i] = gs_[i] / gn;
  }
  slosh_ += (clamp01(in_.shake) - slosh_) * std::min(1.0f, dt * 8.0f);
  if (beat_) splash_ = 1.0f;
  splash_ *= std::exp(-dt / 0.3f);
  const float target = 0.36f + 0.42f * clamp01(lvl_ * 1.2f);
  fill_ += (target - fill_) * std::min(1.0f, dt * 2.5f);
  level_ = -1.7320508f + 3.4641016f * fill_;
  ph_[0] += dt * (1.4f + 4.0f * bass_);
  ph_[1] += dt * (2.6f + 6.0f * mid_);
  ph_[2] += dt * (5.0f + 11.0f * treb_);
  amp_[0] = 0.05f + 0.28f * bass_ + 0.12f * splash_ + 0.20f * slosh_;
  amp_[1] = 0.03f + 0.14f * mid_ + 0.08f * slosh_;
  amp_[2] = 0.015f + 0.08f * treb_;
  // Basis der Oberflaeche (senkrecht zur Schwerkraft)
  const float ref[3] = {std::fabs(gd_[0]) < 0.8f ? 1.0f : 0.0f, std::fabs(gd_[0]) < 0.8f ? 0.0f : 1.0f, 0.0f};
  e1_[0] = gd_[1] * ref[2] - gd_[2] * ref[1];
  e1_[1] = gd_[2] * ref[0] - gd_[0] * ref[2];
  e1_[2] = gd_[0] * ref[1] - gd_[1] * ref[0];
  norm3(e1_);
  e2_[0] = gd_[1] * e1_[2] - gd_[2] * e1_[1];
  e2_[1] = gd_[2] * e1_[0] - gd_[0] * e1_[2];
  e2_[2] = gd_[0] * e1_[1] - gd_[1] * e1_[0];
}

void MusicLiquid::render(Frame &f) {
  uint8_t *out = f.raw();
  const MusicGeo &g = mgeo();
  const HuePalette &hp = hue_pal();
  const float loud = 0.7f + 0.3f * std::min(1.0f, lvl_ * 2.0f);
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    SKIN_FACE_LOOP(m, {
      const int k = (fc << 12) | (v << 6) | u;
      const float x = g.x[k], y = g.y[k], z = g.z[k];
      const float up = -(x * gd_[0] + y * gd_[1] + z * gd_[2]);
      const float px = x * e1_[0] + y * e1_[1] + z * e1_[2];
      const float py = x * e2_[0] + y * e2_[1] + z * e2_[2];
      const float surf = level_ + amp_[0] * fsin(2.4f * px + ph_[0]) + amp_[1] * fsin(4.6f * py - ph_[1] + 1.3f) + amp_[2] * fsin(9.0f * (px + py) + ph_[2]);
      const float depth = surf - up;
      if (depth > 0) {
        const float dn = std::min(1.0f, depth / 2.0f);
        float val = (0.92f - 0.55f * dn) * (0.88f + 0.12f * fsin(6.0f * px + 4.0f * py + ph_[1] * 1.3f)) * loud;
        float white = 0;
        if (depth < 0.08f) { const float fo = 1.0f - depth / 0.08f; white = fo * 0.7f; val = std::min(1.0f, val + 0.2f * fo); }   // Schaumkante
        put_hv(p, hp, hue256(hue_ + 40.0f * dn + 25.0f * px + 150.0f), val, white);
      } else {
        p[0] = p[1] = p[2] = 0;
      }
    });
  }
}

// ------------------------------------------------------------------- Sternenflug

MusicWarp::MusicWarp(const CubeLayout &layout) : MusicFx(layout) { mgeo(); }

void MusicWarp::step(float dt) {
  const float target = 0.9f + 7.0f * bass_ + 4.0f * flash_;
  speed_ += (target - speed_) * std::min(1.0f, dt * 6.0f);
  scroll_ += speed_ * dt;
}

void MusicWarp::render(Frame &f) {
  uint8_t *out = f.raw();
  const MusicGeo &g = mgeo();
  const HuePalette &hp = hue_pal();
  const float len = 0.25f + 0.5f * std::min(1.0f, speed_ / 6.0f);
  struct Layer { float n, sc, seed; } L[2] = {{36.0f, scroll_, 17.0f}, {72.0f, scroll_ * 0.55f + 5.0f, 91.0f}};
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    SKIN_FACE_LOOP(m, {
      const int k = (fc << 12) | (v << 6) | u;
      const float s = 1.0f - g.t[k];   // 0 = obere Ecke (Fluchtpunkt), 1 = untere Ecke
      float best = 0, bh = hue_;
      for (int j = 0; j < 2; j++) {
        const float zf = s * 14.0f - L[j].sc;
        const float fl = std::floor(zf);
        const float fz = zf - fl;
        const float pn = g.phi[k] * L[j].n;
        const float pf = std::floor(pn);
        const uint32_t h = hash32((uint32_t)(int)pf * 73856093u ^ (uint32_t)(int)fl * 19349663u ^ (uint32_t)(L[j].seed * 1000.0f));
        if ((h & 255) >= 105) continue;   // etwa 40 % der Gitterzellen haben einen Stern
        const float head = 0.25f + 0.7f * (float)((h >> 8) & 255) / 255.0f;
        const float tail = head - fz;
        if (tail < 0 || tail > len) continue;
        const float cx = 0.25f + 0.5f * (float)((h >> 16) & 255) / 255.0f;
        const float dx = std::fabs(pn - pf - cx);
        if (dx > 0.28f) continue;
        const float a = std::min(1.0f, 1.5f * (1.0f - tail / len)) * (1.0f - dx / 0.28f);
        if (a > best) { best = a; bh = hue_ + (float)((h >> 24) & 63) * 2.0f; }
      }
      const float pers = std::min(1.0f, 0.25f + s * 2.2f);
      float val = best * (0.35f + 0.65f * pers) * 1.25f + 0.04f * (1.0f - s);
      const float glow = (1.0f - s) * (1.0f - s);
      val += flash_ * 0.6f * glow * glow;
      put_hv(p, hp, hue256(bh), val, 0.55f + 0.4f * flash_ * glow);
    });
  }
}

// ------------------------------------------------------------------- Mandala

MusicMandala::MusicMandala(const CubeLayout &layout) : MusicFx(layout) {
  mgeo();
  for (int i = 0; i <= kBins; i++) prof_[i] = 0.2f;
}

float MusicMandala::petal(float a) const {
  a = std::max(0.0f, std::min(1.0f, a)) * kBins;
  const int i = std::min(kBins - 1, (int)a);
  return prof_[i] + (prof_[i + 1] - prof_[i]) * (a - (float)i);
}

void MusicMandala::step(float dt) {
  rot_ += dt * (0.02f + 0.20f * treb_ + 0.05f * lvl_);
  rot_ -= std::floor(rot_);
  const float quiet = 1.0f - std::min(1.0f, lvl_ * 12.0f);
  for (int i = 0; i <= kBins; i++) {
    const float a = (float)i / kBins;
    const float x = a * 15.0f;
    const int k = std::min(14, (int)x);
    float fr = x - (float)k;
    fr = fr * fr * (3.0f - 2.0f * fr);
    const float bv = bar_[k] + (bar_[k + 1] - bar_[k]) * fr;
    prof_[i] = 0.16f + 0.80f * std::min(1.0f, bv * 1.25f) + quiet * (0.10f + 0.06f * std::sin(t_ * 1.5f + a * 8.0f)) + 0.05f * flash_;
    if (prof_[i] > 1.0f) prof_[i] = 1.0f;
  }
}

void MusicMandala::render(Frame &f) {
  uint8_t *out = f.raw();
  const MusicGeo &g = mgeo();
  const HuePalette &hp = hue_pal();
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    SKIN_FACE_LOOP(m, {
      const int k = (fc << 12) | (v << 6) | u;
      const float t = g.t[k];
      const float rho = 2.0f * (t < 1.0f - t ? t : 1.0f - t);   // 0 an beiden Ecken, 1 am Aequator
      float a6 = (g.phi[k] + rot_) * 6.0f;
      a6 -= std::floor(a6);
      const float a = std::fabs(2.0f * a6 - 1.0f);   // 0 = Blattachse (Bass), 1 = Luecke (Hoehen)
      const float R = petal(a);
      float val, white = 0;
      int hue;
      if (rho < R) {
        const float q = rho / R;
        val = 0.18f + 0.62f * q * q + 0.2f * q;
        hue = hue256(hue_ + a * 160.0f + rho * 120.0f);
      } else {
        val = 0.07f + 0.07f * fsin(rho * 26.0f - t_ * 2.5f + a * 6.0f);
        hue = hue256(hue_ + 180.0f + rho * 60.0f);
      }
      const float dr = std::fabs(rho - R);
      if (dr < 0.045f) { val = 1.0f; white = 0.5f * (1.0f - dr / 0.045f); hue = hue256(hue_ + a * 160.0f); }   // Blattrand
      if (rho < 0.07f + 0.06f * flash_) { val = 1.0f; white = 0.8f; }                                           // Mitte
      val += 0.10f * flash_;
      put_hv(p, hp, hue, val, white);
    });
  }
}

// ------------------------------------------------------------------- Feuerwerk

MusicBurst::MusicBurst(const CubeLayout &layout) : MusicFx(layout) {}

static uint32_t MusicBurst_xs(uint32_t &s) {
  s ^= s << 13; s ^= s >> 17; s ^= s << 5;
  return s;
}
float MusicBurst::rnd() { return (float)(MusicBurst_xs(rng_) & 0xFFFFFF) / 16777216.0f; }

int MusicBurst::active() const {
  int n = 0;
  for (const Burst &b : b_) n += b.on;
  return n;
}

void MusicBurst::spawn(float size) {
  int slot = -1;
  for (int i = 0; i < kBursts; i++) if (!b_[i].on) { slot = i; break; }
  if (slot < 0) {
    slot = 0;
    for (int i = 1; i < kBursts; i++) if (b_[i].age > b_[slot].age) slot = i;   // die aelteste ersetzen
  }
  Burst &b = b_[slot];
  b.on = true; b.age = 0; b.size = size; b.life = 1.5f + 0.6f * rnd();
  for (int i = 0; i < 3; i++) b.c[i] = (rnd() * 2.0f - 1.0f) * 0.5f;
  b.hue = hue_ + rnd() * 60.0f;
  b.seed = MusicBurst_xs(rng_);
}

void MusicBurst::step(float dt) {
  const float d[3] = {in_.down[0], in_.down[1], in_.down[2]};
  const float n = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
  if (n > 0.2f) {
    // Ungeglaettet mitteln und erst danach normieren: so dreht sich die Richtung auch bei einer Umkehr um 180 Grad (der Mittelwert geht durch Null)
    const float k = std::min(1.0f, dt * 5.0f);
    for (int i = 0; i < 3; i++) gs_[i] += (d[i] / n - gs_[i]) * k;
    const float gn = std::sqrt(gs_[0] * gs_[0] + gs_[1] * gs_[1] + gs_[2] * gs_[2]);
    if (gn > 0.05f) for (int i = 0; i < 3; i++) gd_[i] = gs_[i] / gn;
  }
  for (Burst &b : b_) {
    if (!b.on) continue;
    b.age += dt;
    if (b.age > b.life) b.on = false;
  }
  if (beat_) {
    spawn(0.95f + 0.9f * std::min(1.0f, lvl_ * 1.8f));
    if (bass_ > 0.75f) spawn(0.7f);   // harter Schlag: zweite, kleinere Kugel
    idle_ = 0;
  } else {
    idle_ += dt;
    if (lvl_ < 0.04f && idle_ > 2.2f) { spawn(0.9f); idle_ = 0; }
  }
}

void MusicBurst::render(Frame &f) {
  uint8_t *out = f.raw();
  const MusicGeo &g = mgeo();
  const HuePalette &hp = hue_pal();
  struct A { float c[3], R, inner2, outer2, tail, fade, hue; uint32_t seed; } act[kBursts];
  int na = 0;
  for (const Burst &b : b_) {
    if (!b.on) continue;
    A &a = act[na++];
    const float sh = 0.35f * b.age * b.age;   // Funken sinken mit der Schwerkraft
    for (int i = 0; i < 3; i++) a.c[i] = b.c[i] + gd_[i] * sh;
    a.R = b.size * (1.0f - std::exp(-b.age * 3.4f));
    a.tail = 0.15f * b.size + 0.07f;
    const float in = std::max(0.0f, a.R - a.tail);
    a.inner2 = in * in;
    a.outer2 = (a.R + 0.05f) * (a.R + 0.05f);
    a.fade = std::pow(std::max(0.0f, 1.0f - b.age / b.life), 1.3f);
    a.hue = b.hue;
    a.seed = b.seed;
  }
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    SKIN_FACE_LOOP(m, {
      const int k = (fc << 12) | (v << 6) | u;
      const float x = g.x[k], y = g.y[k], z = g.z[k];
      float best = 0, white = 0, bh = 0;
      for (int i = 0; i < na; i++) {
        const A &a = act[i];
        const float dx = x - a.c[0], dy = y - a.c[1], dz = z - a.c[2];
        const float d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < a.inner2 || d2 > a.outer2 || d2 < 1e-6f) continue;
        const float d = std::sqrt(d2);
        const float e = (a.R - d) / a.tail;   // 0 = Kopf des Funkens, 1 = Ende des Schweifs
        const float ec = e < 0 ? 0 : e;
        const float inv = 1.0f / d;
        const uint32_t qx = (uint32_t)(int)std::floor(dx * inv * 9.0f + 12.0f), qy = (uint32_t)(int)std::floor(dy * inv * 9.0f + 12.0f), qz = (uint32_t)(int)std::floor(dz * inv * 9.0f + 12.0f);
        const uint32_t h = hash32(qx * 73856093u ^ qy * 19349663u ^ qz * 83492791u ^ a.seed);
        if ((h & 7) >= 4) continue;   // die Haelfte der Strahlen bleibt dunkel
        const float ray = 0.5f + 0.5f * (float)((h >> 8) & 255) / 255.0f;
        const float br = (1.0f - ec) * std::sqrt(1.0f - ec) * ray * a.fade;
        if (br > best) { best = br; bh = a.hue + (float)((h >> 16) & 31) * 2.0f; white = e < 0.25f ? 0.7f * (1.0f - (e < 0 ? 0 : e) / 0.25f) : 0.0f; }
      }
      put_hv(p, hp, hue256(bh), best, white);
    });
  }
}

// ------------------------------------------------------------------- Bassdrum

MusicBass::MusicBass(const CubeLayout &layout) : MusicFx(layout) {
  const float c = (FACE - 1) * 0.5f;
  for (int v = 0; v < FACE; v++)
    for (int u = 0; u < FACE; u++) rad_[(v << 6) | u] = std::sqrt((u - c) * (u - c) + (v - c) * (v - c));
}

void MusicBass::step(float dt) {
  bs_ += (bass_ - bs_) * std::min(1.0f, dt * 18.0f);
  cone_ = 5.0f + 17.0f * bs_ + 7.0f * flash_;
  phase_ += dt * (0.9f + 6.0f * bs_);
}

void MusicBass::render(Frame &f) {
  uint8_t *out = f.raw();
  const HuePalette &hp = hue_pal();
  static thread_local uint8_t iv[FACE * FACE], ih[FACE * FACE], iw[FACE * FACE];
  const float wid = 0.16f + 0.22f * bs_;
  for (int k = 0; k < FACE * FACE; k++) {
    const float r = rad_[k];
    float val = 0, white = 0;
    if (r < cone_) {
      const float q = r / cone_;
      val = 0.30f + 0.55f * q * q + 0.18f * flash_;
      if (r > cone_ - 1.4f) { val = 1.0f; white = 0.6f; }   // Membranrand
    } else {
      const float x = (r - cone_) / 9.0f - phase_;
      const float fr = x - std::floor(x);
      float a = 1.0f - std::fabs(fr - 0.5f) / wid;
      if (a < 0) a = 0;
      const float fade = std::max(0.0f, 1.0f - (r - cone_) / 34.0f);
      val = a * a * fade * (0.55f + 0.45f * bs_);
    }
    if (std::fabs(r - 29.5f) < 0.9f) val = std::max(val, 0.15f + 0.7f * treb_);   // duenner Aussenring, folgt den Hoehen
    iv[k] = clamp8((int)(val * 255.0f));
    iw[k] = clamp8((int)(white * 255.0f));
    ih[k] = (uint8_t)hue256(hue_ + r * 3.0f);
  }
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const int off = fc * 43;   // jede Flaeche etwas anders gefaerbt
    SKIN_FACE_LOOP(m, {
      const int k = (v << 6) | u;
      put_hv(p, hp, ih[k] + off, iv[k] * (1.0f / 255.0f), iw[k] * (1.0f / 255.0f));
    });
  }
}

// ------------------------------------------------------------------- Plasma

MusicPlasma::MusicPlasma(const CubeLayout &layout) : MusicFx(layout) { mgeo(); }

void MusicPlasma::step(float dt) {
  p1_ += dt * (0.5f + 3.2f * bass_);
  p2_ += dt * (0.8f + 2.2f * treb_);
  scale_ += ((2.0f + 3.2f * mid_) - scale_) * std::min(1.0f, dt * 4.0f);
  bright_ += ((0.38f + 0.62f * std::min(1.0f, lvl_ * 1.7f)) - bright_) * std::min(1.0f, dt * 10.0f);
}

void MusicPlasma::render(Frame &f) {
  uint8_t *out = f.raw();
  const MusicGeo &g = mgeo();
  const HuePalette &hp = hue_pal();
  const float s = scale_;
  const float hoff = hue_ * 0.7111f;
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    SKIN_FACE_LOOP(m, {
      const int k = (fc << 12) | (v << 6) | u;
      const float x = g.x[k], y = g.y[k], z = g.z[k];
      const float q = fsin(x * s * 1.3f + p1_) + fsin(y * s * 1.1f - p2_ * 0.8f) + fsin(z * s * 0.9f + p1_ * 0.6f) + fsin((x + y + z) * s * 0.8f + p2_);
      const float val = bright_ * (0.55f + 0.45f * (0.5f + 0.5f * fsin(q * 2.0f + t_)));
      put_hv(p, hp, (int)(q * 38.0f + hoff), val, flash_ * 0.4f);
    });
  }
}

// ------------------------------------------------------------------- Lebensspiel

MusicLife::MusicLife(const CubeLayout &layout) : MusicFx(layout), graph_(N, 1.5f) {
  alive_.assign(CELLS, 0); age_.assign(CELLS, 0); ghost_.assign(CELLS, 0); next_.assign(CELLS, 0);
  cpos_.resize(CELLS * 3);
  SkinGeo sk;
  for (int fc = 0; fc < 6; fc++)
    for (int v = 0; v < N; v++)
      for (int u = 0; u < N; u++) {
        float a[3], b[3];
        sk.cell_pos((fc << 12) | ((2 * v) << 6) | (2 * u), a);
        sk.cell_pos((fc << 12) | ((2 * v + 1) << 6) | (2 * u + 1), b);
        const int c = fc * N * N + v * N + u;
        for (int i = 0; i < 3; i++) cpos_[c * 3 + i] = 0.5f * (a[i] + b[i]);
      }
  for (int i = 0; i < CELLS; i++) { const bool on = (rbits() % 100) < 25; alive_[i] = on; age_[i] = on ? 1 : 0; }
  mgeo();
}

uint32_t MusicLife::rbits() {
  rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
  return rng_;
}

int MusicLife::population() const {
  int n = 0;
  for (int i = 0; i < CELLS; i++) n += alive_[i];
  return n;
}

void MusicLife::seed_at(int cell, float radius, int percent) {
  const float *c = &cpos_[cell * 3];
  const float r2 = radius * radius;
  for (int i = 0; i < CELLS; i++) {
    const float dx = cpos_[i * 3] - c[0], dy = cpos_[i * 3 + 1] - c[1], dz = cpos_[i * 3 + 2] - c[2];
    if (dx * dx + dy * dy + dz * dz < r2 && (int)(rbits() % 100) < percent) { alive_[i] = 1; if (!age_[i]) age_[i] = 1; }
  }
}

void MusicLife::life_step() {
  int changes = 0;
  for (int i = 0; i < CELLS; i++) {
    int n = 0;
    for (uint32_t k = graph_.off[i]; k < graph_.off[i + 1]; k++) n += alive_[graph_.idx[k]];
    const bool a = alive_[i];
    const bool nx = a ? (n == 2 || n == 3) : (n == 3);
    next_[i] = nx;
    if (nx != a) changes++;
    if (a && !nx) ghost_[i] = 200;
    age_[i] = nx ? (a ? (age_[i] < 255 ? age_[i] + 1 : 255) : 1) : 0;
  }
  alive_.swap(next_);
  gen_++;
  if (changes < 6 || changes == last_changes_) calm_++; else calm_ = 0;
  last_changes_ = changes;
}

void MusicLife::step(float dt) {
  acc_ += dt * (4.5f + 9.0f * lvl_);
  int n = (int)acc_;
  acc_ -= (float)n;
  if (n > 3) n = 3;
  for (int i = 0; i < n; i++) life_step();
  for (int i = 0; i < CELLS; i++) if (!alive_[i]) ghost_[i] = (uint8_t)(ghost_[i] * 7 / 8);
  if (beat_) seed_at((int)(rbits() % CELLS), 0.22f + 0.30f * bass_, 55);
  if (treb_ > 0.5f) for (int k = 0; k < 6; k++) { const int c = (int)(rbits() % CELLS); alive_[c] = 1; if (!age_[c]) age_[c] = 1; }   // Funken bei starken Hoehen
  if (calm_ > 25 || population() < CELLS / 60) {
    for (int i = 0; i < CELLS; i++) { const bool on = (rbits() % 100) < 25; alive_[i] = on; age_[i] = on ? 1 : 0; }
    calm_ = 0;
  }
}

void MusicLife::render(Frame &f) {
  uint8_t *out = f.raw();
  const HuePalette &hp = hue_pal();
  const int hb = hue256(hue_);
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const uint8_t *ag = age_.data() + fc * N * N;
    const uint8_t *gh = ghost_.data() + fc * N * N;
    SKIN_FACE_LOOP(m, {
      const int c = (v >> 1) * N + (u >> 1);
      const int a = ag[c];
      const bool edge = ((u & 1) == 1) && ((v & 1) == 1);   // schmaler dunkler Rand: Zellen bleiben einzeln erkennbar
      if (a) {
        float val = a < 3 ? 1.0f : std::max(0.5f, 1.0f - a * 0.01f);
        if (edge) val *= 0.25f;
        put_hv(p, hp, hb + a, val, a < 3 ? 0.6f * (1.0f - a / 3.0f) : 0.0f);
      } else if (gh[c]) {
        put_hv(p, hp, hb + 90, gh[c] * (0.35f / 255.0f), 0);   // Nachleuchten gestorbener Zellen
      } else {
        p[0] = p[1] = p[2] = 0;
      }
    });
  }
}

// ------------------------------------------------------------------- Oszilloskop

MusicScope::MusicScope(const CubeLayout &layout) : MusicFx(layout) {
  const float c = (FACE - 1) * 0.5f, inv = 0.70710678f;
  for (int v = 0; v < FACE; v++)
    for (int u = 0; u < FACE; u++) {
      const float dx = u - c, dy = v - c;
      ax_[(v << 6) | u] = (dx - dy) * inv;   // quer zur Fallrichtung
      al_[(v << 6) | u] = (dx + dy) * inv;   // laengs der Fallrichtung (positiv = unten)
    }
}

float MusicScope::wave_at(float x) const {
  float fx = (x + 45.0f) * ((float)kCols / 90.0f);
  if (fx < 0) fx = 0;
  if (fx > kCols - 1) fx = (float)(kCols - 1);
  const int i = (int)fx;
  return col_[i] + (col_[i + 1] - col_[i]) * (fx - (float)i);
}

void MusicScope::step(float dt) {
  for (int b = 0; b < 16; b++) ph_[b] += dt * (1.2f + 0.8f * (float)b);
  const float quiet = 1.0f - std::min(1.0f, lvl_ * 12.0f);
  for (int i = 0; i <= kCols; i++) {
    const float x = -45.0f + 90.0f * (float)i / kCols;
    float sum = 0;
    for (int b = 0; b < 16; b++) sum += bar_[b] * fsin(2.0f * kPi * (1.0f + 0.62f * (float)b) / 64.0f * x + ph_[b]);
    sum += quiet * (0.18f * fsin(x * 0.11f + t_ * 1.3f) + 0.10f * fsin(x * 0.27f - t_ * 2.1f));
    col_[i] = 26.0f * std::tanh(0.63f * sum);
  }
  const float decay = std::exp(-dt / 0.10f);
  const float thick = 1.0f + 0.9f * flash_ + 0.5f * lvl_;
  const float cps = (float)kCols / 90.0f;
  for (int k = 0; k < FACE * FACE; k++) {
    glow_[k] *= decay;
    const float fx = (ax_[k] + 45.0f) * cps;
    if (fx < 0) continue;
    const int i = (int)fx;
    if (i >= kCols) continue;
    const float fr = fx - (float)i;
    const float y = col_[i] + (col_[i + 1] - col_[i]) * fr;
    const float slope = (col_[i + 1] - col_[i]) * cps;
    const float d = std::fabs(al_[k] + y) / std::sqrt(1.0f + slope * slope);
    float a = 1.0f - d / thick;
    if (a <= 0) continue;
    a = std::min(1.0f, a * a * 1.2f);
    if (a > glow_[k]) { glow_[k] = a; ghue_[k] = (uint8_t)hue256(hue_ + (ax_[k] + 45.0f) * 2.5f); }
  }
}

void MusicScope::render(Frame &f) {
  uint8_t *out = f.raw();
  const HuePalette &hp = hue_pal();
  static thread_local uint8_t img[FACE * FACE * 3];
  for (int k = 0; k < FACE * FACE; k++) {
    float val = glow_[k];
    int hue = ghue_[k];
    float white = 0.15f + 0.25f * flash_;
    if (val < 0.12f) {   // Raster und Mittellinie, ganz schwach
      const float gx = std::fabs(std::fmod(ax_[k] + 90.0f, 15.0f)), gy = std::fabs(std::fmod(al_[k] + 90.0f, 15.0f));
      const bool grid = gx < 0.5f || gx > 14.5f || gy < 0.5f || gy > 14.5f;
      const float base = std::fabs(al_[k]) < 0.6f ? 0.12f : (grid ? 0.06f : 0.0f);
      if (base > val) { val = base; hue = 90; white = 0.0f; }
    }
    put_hv(&img[k * 3], hp, hue, val, white);
  }
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    SKIN_FACE_LOOP(m, {
      const uint8_t *s = img + ((v << 6) | u) * 3;
      p[0] = s[0]; p[1] = s[1]; p[2] = s[2];
    });
  }
}

}  // namespace cube
