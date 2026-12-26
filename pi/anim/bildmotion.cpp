#include "bildmotion.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include "skin.h"

namespace cube {
namespace bild {

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kD = 0.57735027f;   // Komponente der Raumdiagonale (1,1,1)/sqrt(3), "senkrechte" Achse des stehenden Wuerfels
constexpr int kBands = 128;         // Hoehenstreifen entlang der Diagonale (fuer Wellen, Wirbel, Glitch)

inline float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
inline float smooth(float x) { x = clamp01(x); return x * x * (3.0f - 2.0f * x); }
inline uint8_t clamp8(float v) { return v <= 0.0f ? 0 : (v >= 255.0f ? 255 : (uint8_t)(v + 0.5f)); }
inline uint32_t hash32(uint32_t x) {
  x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
  return x;
}
inline float hf(uint32_t x) { return (float)(hash32(x) >> 8) * (1.0f / 16777216.0f); }   // 0..1

// Zellgeometrie, einmal berechnet
struct Geo {
  SkinGeo sk;
  std::vector<float> pos, cr, dn, hn, sw, sh, rnd, ud, tn;
  std::vector<uint8_t> hb;
  Geo() {
    const int n = BildMotion::kCells;
    pos.resize((size_t)n * 3); cr.resize((size_t)n * 3); tn.resize((size_t)n * 3); ud.resize((size_t)n * 3); rnd.resize((size_t)n * 4);
    dn.resize(n); hn.resize(n); sw.resize(n); sh.resize(n); hb.resize(n);
    const float e[3] = {0.5f, -0.3f, 0.81f};                  // Richtung, in der ein Staub-Zerfall durchs Bild laeuft
    const float el = std::sqrt(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]);
    const float s2[3] = {0.62f, -0.35f, 0.70f};               // Richtung des Glanzstreifens
    const float sl = std::sqrt(s2[0] * s2[0] + s2[1] * s2[1] + s2[2] * s2[2]);
    for (int c = 0; c < n; c++) {
      float p[3];
      sk.cell_pos(c, p);
      for (int i = 0; i < 3; i++) pos[(size_t)c * 3 + i] = p[i];
      const float d = (p[0] + p[1] + p[2]) * kD;
      dn[c] = d;
      hn[c] = clamp01((d + 1.7320508f) / 3.4641016f);
      hb[c] = (uint8_t)std::min(kBands - 1, (int)(hn[c] * kBands));
      const float c3[3] = {kD * (p[2] - p[1]), kD * (p[0] - p[2]), kD * (p[1] - p[0])};   // Diagonale x Position
      for (int i = 0; i < 3; i++) cr[(size_t)c * 3 + i] = c3[i];
      const float cl = std::sqrt(c3[0] * c3[0] + c3[1] * c3[1] + c3[2] * c3[2]);
      for (int i = 0; i < 3; i++) tn[(size_t)c * 3 + i] = cl > 1e-4f ? c3[i] / cl : 0.0f;
      sw[c] = clamp01(((p[0] * e[0] + p[1] * e[1] + p[2] * e[2]) / el + 1.8f) / 3.6f);
      sh[c] = (p[0] * s2[0] + p[1] * s2[1] + p[2] * s2[2]) / sl;
      for (int i = 0; i < 4; i++) rnd[(size_t)c * 4 + i] = hf((uint32_t)c * 4u + (uint32_t)i + 12345u);
      float u[3] = {hf((uint32_t)c * 3u + 777u) - 0.5f, hf((uint32_t)c * 3u + 778u) - 0.5f, hf((uint32_t)c * 3u + 779u) - 0.5f};
      const float ul = std::sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]) + 1e-6f;
      for (int i = 0; i < 3; i++) ud[(size_t)c * 3 + i] = u[i] / ul;
    }
  }
};
const Geo &geo() {
  static Geo g;
  return g;
}

// Raumpunkt q (beliebig, ausser nahe 0) auf die Haut projizieren: Flaeche und Bruchteil-Koordinaten (u, v) in 0..63
inline bool locate(const Geo &g, const float q[3], int &face, float &fu, float &fv) {
  const float a0 = std::fabs(q[0]), a1 = std::fabs(q[1]), a2 = std::fabs(q[2]);
  int ax = 0;
  float m = a0;
  if (a1 > m) { ax = 1; m = a1; }
  if (a2 > m) { ax = 2; m = a2; }
  if (m < 1e-4f) return false;
  face = ax + (q[ax] < 0.0f ? 3 : 0);
  const float s = 1.0f / m;
  const SkinGeo::Face &fc = g.sk.g[face];
  const float r0 = q[0] * s - fc.p0[0], r1 = q[1] * s - fc.p0[1], r2 = q[2] * s - fc.p0[2];
  constexpr float ip2 = 1.0f / (SkinGeo::kPitch * SkinGeo::kPitch);
  fu = (r0 * fc.ru[0] + r1 * fc.ru[1] + r2 * fc.ru[2]) * ip2;
  fv = (r0 * fc.rv[0] + r1 * fc.rv[1] + r2 * fc.rv[2]) * ip2;
  fu = fu < 0.0f ? 0.0f : (fu > 63.0f ? 63.0f : fu);
  fv = fv < 0.0f ? 0.0f : (fv > 63.0f ? 63.0f : fv);
  return true;
}

struct Cyc { float hold, out, gap, in; };
Cyc cyc_of(int e) {
  switch (e) {
    case kMvDust: return {3.0f, 3.8f, 0.6f, 3.6f};
    case kMvExplode: return {3.0f, 1.6f, 0.7f, 2.4f};
    case kMvSwirl: return {3.0f, 2.2f, 0.4f, 2.2f};
    default: return {3.2f, 1.8f, 0.5f, 1.6f};   // Glitch
  }
}
inline bool is_cycle(int e) { return e == kMvDust || e == kMvExplode || e == kMvSwirl || e == kMvGlitch; }

constexpr float kSpinRate = 0.9f;                           // rad/s
constexpr float kSpinLen = 2.0f * kPi / kSpinRate;          // eine volle Runde
constexpr float kSwayLen = 11.0f, kWaveLen = 9.0f, kPulseLen = 8.4f, kShineLen = 8.4f;

}  // namespace

const char *mv_name(int mv) {
  static const char *const n[kMvCount] = {"Keine", "Drehen", "Wippen", "Staub", "Explosion", "Wirbel", "Glitch", "Wellen", "Pulsieren", "Glanz", "Zufall"};
  return mv >= 0 && mv < kMvCount ? n[mv] : n[0];
}

BildMotion::BildMotion() { geo(); }

void BildMotion::set(int mv, uint32_t seed) {
  mv_ = (mv < 0 || mv >= kMvCount) ? 0 : mv;
  t_ = 0;
  cycle_ = 0;
  rng_ = seed ? seed * 2654435761u + 1u : 1u;
  last_scene_ = 0;
  scene_ = mv_;
  if (mv_ == kMvRandom) next_scene();
}

void BildMotion::next_scene() {
  static const int all[9] = {kMvSpin, kMvSway, kMvDust, kMvExplode, kMvSwirl, kMvGlitch, kMvWave, kMvPulse, kMvShine};
  int pick;
  do {
    rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
    pick = all[rng_ % 9u];
  } while (pick == last_scene_);
  last_scene_ = scene_ = pick;
  t_ = 0;
  cycle_++;
}

float BildMotion::scene_length() const {
  switch (scene_) {
    case kMvSpin: return kSpinLen;
    case kMvSway: return kSwayLen;
    case kMvWave: return kWaveLen;
    case kMvPulse: return kPulseLen;
    case kMvShine: return kShineLen;
    case kMvDust: case kMvExplode: case kMvSwirl: case kMvGlitch: { const Cyc c = cyc_of(scene_); return c.hold + c.out + c.gap + c.in; }
    default: return 1.0f;
  }
}

void BildMotion::step(float dt) {
  if (mv_ == 0 || dt <= 0) return;
  if (dt > 0.1f) dt = 0.1f;
  t_ += dt;
  if (mv_ == kMvRandom) {
    if (t_ >= scene_length()) next_scene();
  } else if (is_cycle(scene_)) {
    const float L = scene_length();
    if (t_ >= L) { t_ -= L; cycle_++; }
  } else if (t_ > 600.0f) {
    t_ -= 600.0f;
  }
}

float BildMotion::progress() const {
  if (forced_p_ >= 0.0f) return forced_p_;
  if (mv_ == 0 || !is_cycle(scene_)) return 0.0f;
  const Cyc c = cyc_of(scene_);
  float t = t_;
  if (t < c.hold) return 0.0f;
  t -= c.hold;
  if (t < c.out) return t / c.out;
  t -= c.out;
  if (t < c.gap) return 1.0f;
  t -= c.gap;
  if (t < c.in) return 1.0f - t / c.in;
  return 0.0f;
}

float BildMotion::envelope() const {
  if (mv_ != kMvRandom) return 1.0f;   // einzelner Effekt: volle Staerke
  const float L = scene_length();
  return std::min(smooth(t_ / 0.8f), smooth((L - t_) / 0.8f));
}

// Drehung um die Raumdiagonale, Winkel je Hoehenstreifen (cs/sn), Quelle mit bilinearer Abtastung
void BildMotion::warp(const uint8_t *src, uint8_t *dst, const float *cs, const float *sn, const float *gain, int chmask, bool clear) {
  const Geo &g = geo();
  if (clear) std::memset(dst, 0, (size_t)kCells * 3);
  for (int c = 0; c < kCells; c++) {
    const int b = g.hb[c];
    const float ct = cs[b], st = sn[b];
    const float *p = &g.pos[(size_t)c * 3];
    const float *cr = &g.cr[(size_t)c * 3];
    const float k = g.dn[c] * kD * (1.0f - ct);
    const float q[3] = {p[0] * ct + cr[0] * st + k, p[1] * ct + cr[1] * st + k, p[2] * ct + cr[2] * st + k};
    int face;
    float fu, fv;
    if (!locate(g, q, face, fu, fv)) continue;
    int u0 = (int)(fu + 0.0001f), v0 = (int)(fv + 0.0001f);
    if (u0 > 62) u0 = 62;
    if (v0 > 62) v0 = 62;
    float wu = fu - (float)u0, wv = fv - (float)v0;
    wu = clamp01(wu); wv = clamp01(wv);
    const size_t i00 = ((size_t)face << 12) + (size_t)v0 * 64 + (size_t)u0;
    const uint8_t *s00 = &src[i00 * 3], *s01 = s00 + 3, *s10 = s00 + 64 * 3, *s11 = s10 + 3;
    const float w00 = (1 - wu) * (1 - wv), w01 = wu * (1 - wv), w10 = (1 - wu) * wv, w11 = wu * wv;
    const float gn = gain ? gain[b] : 1.0f;
    uint8_t *o = &dst[(size_t)c * 3];
    for (int ch = 0; ch < 3; ch++)
      if (chmask & (1 << ch)) o[ch] = clamp8((s00[ch] * w00 + s01[ch] * w01 + s10[ch] * w10 + s11[ch] * w11) * gn);
  }
}

// Helligkeit und Glanzstreifen je Zelle
void BildMotion::shade(const uint8_t *src, uint8_t *dst, float gain, float shine) {
  const Geo &g = geo();
  for (int c = 0; c < kCells; c++) {
    const uint8_t *s = &src[(size_t)c * 3];
    uint8_t *o = &dst[(size_t)c * 3];
    float b = 0.0f;
    if (shine > -9.0f) {
      const float x = (g.sh[c] - shine) * (1.0f / 0.30f);
      if (x > -1.0f && x < 1.0f) { const float q = 1.0f - x * x; b = q * q; }
    }
    const int lit = std::max(s[0], std::max(s[1], s[2]));
    for (int ch = 0; ch < 3; ch++) {
      float v = s[ch] * gain;
      if (b > 0.0f && lit > 12) v = v * (1.0f + 1.4f * b) + 70.0f * b;
      o[ch] = clamp8(v);
    }
  }
}

// Staub und Explosion: jede helle Zelle ist ein Teilchen, das ab seiner Startzeit davonfliegt und verblasst
void BildMotion::particles(const uint8_t *src, uint8_t *dst, bool explode, float p) {
  const Geo &g = geo();
  std::memset(dst, 0, (size_t)kCells * 3);
  // Mittelpunkt der Explosion: eine Ecke oder Flaechenmitte, je Durchlauf anders
  static const float centers[14][3] = {{1, 1, 1}, {-1, -1, -1}, {1, 1, -1}, {-1, -1, 1}, {1, -1, 1}, {-1, 1, -1}, {-1, 1, 1}, {1, -1, -1},
                                       {1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {-1, 0, 0}, {0, -1, 0}, {0, 0, -1}};
  const float *cc = centers[hash32(cycle_ * 7u + 3u) % 14u];
  const float rmax = explode ? 0.10f : 0.55f;
  const float inv = 1.0f / (1.0f - rmax);
  for (int c = 0; c < kCells; c++) {
    const uint8_t *s = &src[(size_t)c * 3];
    if (std::max(s[0], std::max(s[1], s[2])) < 4) continue;
    const float *rn = &g.rnd[(size_t)c * 4];
    const float rel = explode ? 0.10f * rn[0] : 0.55f * (0.4f * rn[0] + 0.6f * g.sw[c]);
    const float sp = clamp01((p - rel) * inv);
    int dest = c;
    float a = 1.0f;
    if (sp > 0.0f) {
      const float *pos = &g.pos[(size_t)c * 3];
      float q[3];
      if (explode) {
        float d[3] = {pos[0] - cc[0], pos[1] - cc[1], pos[2] - cc[2]};
        float dl = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (dl < 0.05f) { for (int i = 0; i < 3; i++) d[i] = g.ud[(size_t)c * 3 + i]; dl = 1.0f; }
        const float L = 2.8f * (0.35f + 0.9f * rn[1]) * std::sqrt(sp) / dl;
        for (int i = 0; i < 3; i++) q[i] = pos[i] + d[i] * L;
        a = (1.0f - sp) * (1.0f - sp) * (1.0f + 1.2f * std::max(0.0f, 1.0f - sp * 6.0f));
      } else {
        const float *tn = &g.tn[(size_t)c * 3], *ud = &g.ud[(size_t)c * 3];
        const float L = 2.6f * sp * (0.4f + 0.6f * sp) * (0.5f + rn[3]);
        const float tw = 0.8f * (0.2f + rn[1]);
        for (int i = 0; i < 3; i++) q[i] = pos[i] + L * (0.8f * kD + tw * tn[i] + 0.5f * ud[i]);
        const float tl = 1.0f - 0.45f * (1.0f - rn[2]) * smooth(sp * 4.0f);   // je Korn etwas dunkler
        a = (1.0f - sp) * (1.0f - 0.5f * sp) * tl;
      }
      if (a <= 0.004f) continue;
      int face;
      float fu, fv;
      if (!locate(g, q, face, fu, fv)) continue;
      dest = (face << 12) | ((int)(fv + 0.5f) << 6) | (int)(fu + 0.5f);
    }
    uint8_t *o = &dst[(size_t)dest * 3];
    for (int ch = 0; ch < 3; ch++) {
      const uint8_t v = clamp8(s[ch] * a);
      if (v > o[ch]) o[ch] = v;
    }
  }
}

void BildMotion::transition(int mv, float p, float t, uint32_t cyc, const uint8_t *src, uint8_t *dst) {
  if (!(mv == kMvDust || mv == kMvExplode || mv == kMvSwirl || mv == kMvGlitch) || p <= 0.0f) { std::memcpy(dst, src, (size_t)kCells * 3); return; }
  const int smv = mv_, sscene = scene_;
  const float st = t_;
  const uint32_t scyc = cycle_;
  mv_ = scene_ = mv;
  t_ = t;
  cycle_ = cyc;
  forced_p_ = p > 1.0f ? 1.0f : p;
  apply(src, dst);
  forced_p_ = -1.0f;
  mv_ = smv; scene_ = sscene; t_ = st; cycle_ = scyc;
}

void BildMotion::apply(const uint8_t *src, uint8_t *dst) {
  const int e = scene_;
  if (mv_ == 0 || e == 0) { std::memcpy(dst, src, (size_t)kCells * 3); return; }
  const Geo &g = geo();
  (void)g;
  float cs[kBands], sn[kBands], gn[kBands];
  const float env = envelope();
  switch (e) {
    case kMvSpin:
    case kMvSway: {
      const float th = e == kMvSpin ? kSpinRate * t_ : 0.7f * std::sin(2.0f * kPi * t_ / 5.5f);
      const float c = std::cos(th), s = std::sin(th);
      for (int b = 0; b < kBands; b++) { cs[b] = c; sn[b] = s; }
      warp(src, dst, cs, sn, nullptr, 7, false);
      break;
    }
    case kMvWave: {
      for (int b = 0; b < kBands; b++) {
        const float tb = (b + 0.5f) / kBands;
        const float th = 0.34f * env * std::sin(2.0f * kPi * 1.7f * tb - 3.0f * t_);
        cs[b] = std::cos(th); sn[b] = std::sin(th);
      }
      warp(src, dst, cs, sn, nullptr, 7, false);
      break;
    }
    case kMvPulse: {
      const float x = std::fmod(t_, 1.4f) / 1.4f;
      const float a1 = (x - 0.10f) / 0.07f, a2 = (x - 0.30f) / 0.08f;
      const float beat = std::min(1.0f, std::exp(-a1 * a1) + 0.6f * std::exp(-a2 * a2));
      const float gain = 1.0f - env * (1.0f - (0.5f + 0.5f * beat));
      shade(src, dst, gain, -99.0f);
      break;
    }
    case kMvShine: {
      const float ph = std::fmod(t_, 4.2f) / 1.4f;
      const float pos = -2.2f + 4.4f * clamp01(ph);
      shade(src, dst, 1.0f, ph < 1.0f ? pos : -99.0f);
      break;
    }
    case kMvDust:
    case kMvExplode: {
      const float p = progress();
      if (p <= 0.0f) std::memcpy(dst, src, (size_t)kCells * 3);
      else particles(src, dst, e == kMvExplode, p);
      break;
    }
    case kMvSwirl: {
      const float p = progress();
      if (p <= 0.0f) { std::memcpy(dst, src, (size_t)kCells * 3); break; }
      const float p2 = p * p;
      for (int b = 0; b < kBands; b++) {
        const float tb = (b + 0.5f) / kBands;
        const float th = 9.0f * p2 * (tb - 0.5f) * 2.0f;
        cs[b] = std::cos(th); sn[b] = std::sin(th);
        gn[b] = clamp01(1.0f - p);
      }
      warp(src, dst, cs, sn, gn, 7, false);
      break;
    }
    case kMvGlitch: {
      const float gi = progress();
      float burst = 0.0f;
      if (gi <= 0.0f) {   // im Stand ab und zu ein kurzer Aussetzer
        const float ph = std::fmod(t_, 2.6f);
        if (ph > 1.9f && ph < 2.1f) burst = 0.35f;
      }
      const float gg = std::max(gi, burst);
      if (gg <= 0.0f) { std::memcpy(dst, src, (size_t)kCells * 3); break; }
      const uint32_t slot = (uint32_t)(t_ * 14.0f);
      for (int b = 0; b < kBands; b++) {
        const uint32_t gb = (uint32_t)(b / 4);
        const float r = hf(slot * 977u + gb * 131u + cycle_ * 7919u);
        const float th = r < 0.45f + 0.4f * gg ? (hf(slot * 313u + gb * 17u + cycle_ * 31u) - 0.5f) * 1.4f * gg : 0.0f;
        cs[b] = std::cos(th); sn[b] = std::sin(th);
        const bool drop = hf(slot * 61u + gb * 7u + cycle_ * 13u) < 0.35f * gi;
        gn[b] = drop ? 0.0f : clamp01(1.0f - std::pow(gi, 1.5f));
      }
      warp(src, dst, cs, sn, gn, 7, false);
      if (gg > 0.12f) {   // Farbsaeume: Rot und Blau etwas gegeneinander verschoben (innerhalb der Flaeche)
        const int sh = gg > 0.5f ? 3 : 2;
        std::vector<uint8_t> tmp(dst, dst + (size_t)kCells * 3);
        for (int f = 0; f < 6; f++)
          for (int v = 0; v < 64; v++)
            for (int u = 0; u < 64; u++) {
              const size_t c = ((size_t)f << 12) + (size_t)v * 64 + (size_t)u;
              const int ur = std::min(63, u + sh), ub = std::max(0, u - sh);
              dst[c * 3] = tmp[(((size_t)f << 12) + (size_t)v * 64 + (size_t)ur) * 3];
              dst[c * 3 + 2] = tmp[(((size_t)f << 12) + (size_t)v * 64 + (size_t)ub) * 3 + 2];
            }
      }
      break;
    }
    default: std::memcpy(dst, src, (size_t)kCells * 3); break;
  }
}

}  // namespace bild
}  // namespace cube
