#include "scenes2.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace cube {

namespace {

inline float sclamp(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
inline float ssmooth(float a, float b, float x) {
  float t = sclamp((x - a) / (b - a), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}
inline uint32_t ihash2(int a, int b, int c) {
  uint32_t h = (uint32_t)a * 374761393u + (uint32_t)b * 668265263u + (uint32_t)c * 2147483647u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return h ^ (h >> 16);
}

const HuePalette &huepal() {
  static const HuePalette p;
  return p;
}

// Rechts- und Querrichtung zur Schwerkraft (wie beim Himmel)
void horiz_basis(const float up[3], float e1[3], float e2[3]) {
  float ref[3] = {0.70710678f, -0.70710678f, 0};
  float dr = SkinGeo::dot(ref, up);
  if (std::fabs(dr) > 0.97f) { ref[0] = 0; ref[1] = 1; ref[2] = 0; dr = SkinGeo::dot(ref, up); }
  for (int i = 0; i < 3; i++) e1[i] = ref[i] - up[i] * dr;
  SkinGeo::normalize(e1);
  e2[0] = up[1] * e1[2] - up[2] * e1[1];
  e2[1] = up[2] * e1[0] - up[0] * e1[2];
  e2[2] = up[0] * e1[1] - up[1] * e1[0];
}

}  // namespace

// ------------------------------------------------------------------ Kamin

namespace {
struct HearthPal {
  uint8_t c[256][3];
  HearthPal() {
    const ColorStop st[] = {{0, 0, 0, 0}, {40, 38, 2, 0}, {90, 150, 22, 0}, {140, 235, 80, 4}, {190, 255, 150, 20}, {230, 255, 205, 80}, {255, 255, 240, 170}};
    build_palette(c, st, 7, false);
  }
};
const HearthPal &hearth_pal() {
  static const HearthPal p;
  return p;
}
}  // namespace

Hearth::Hearth(const CubeLayout &layout, uint32_t seed) : Fire(layout, seed) {
  make_panel_maps(layout, pm2_);
  r_ = seed * 2654435761U + 6151U;
  if (!r_) r_ = 1;
}

uint32_t Hearth::rb() {
  r_ ^= r_ << 13; r_ ^= r_ >> 17; r_ ^= r_ << 5;
  return r_;
}

void Hearth::update(uint32_t dt_ms) {
  Fire::update(dt_ms);
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  t_ += dt;
  spark_timer_ -= dt;
  if (spark_timer_ <= 0) {
    spark_timer_ = 0.15f + rf() * 0.4f;
    for (Spark &s : spark_) {
      if (s.on) continue;
      s.on = true;
      s.face = 3 + (int)(rb() % 3);
      const float sum = 104.0f + rf() * 20.0f;     // nahe an der untersten Ecke (u+v = 126)
      s.u = std::min(62.0f, std::max(sum - 62.0f, sum * (0.35f + 0.3f * rf())));   // beide Koordinaten innerhalb der Flaeche
      s.v = sum - s.u;
      const float sp = 9.0f + rf() * 9.0f;
      const float side = (rf() - 0.5f) * 7.0f;
      s.du = -sp + side; s.dv = -sp - side;
      s.max_life = s.life = 0.8f + rf() * 0.9f;
      break;
    }
  }
  for (Spark &s : spark_) {
    if (!s.on) continue;
    s.life -= dt;
    s.u += s.du * dt; s.v += s.dv * dt;
    s.du += (rf() - 0.5f) * 40.0f * dt; s.dv += (rf() - 0.5f) * 40.0f * dt;
    if (s.life <= 0 || s.u < 0 || s.v < 0) s.on = false;
  }
}

void Hearth::render(Frame &f) {
  const HearthPal &pal = hearth_pal();
  uint8_t *out = f.raw();
  const float flick = 0.90f + 0.10f * sin_turns(t_ * 1.3f) * sin_turns(t_ * 2.9f + 0.3f);
  const int gain = (int)(flick * 256.0f);
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm2_[fc];
    const uint8_t *hh = heat_ + (fc << 12);
    const bool low = fc >= 3;
    SKIN_FACE_LOOP(m, {
      int hv = hh[(v << 6) | u] - 26;
      if (hv < 0) hv = 0;
      const uint8_t *c = pal.c[hv * 255 / 229];
      int r = c[0], g = c[1], b = c[2];
      if (low) {
        const int sum = u + v;
        if (sum >= 96) {
          // Glutbett: jede 2x2-Gruppe glimmt in eigenem Takt
          const float w = ssmooth(96.0f, 122.0f, (float)sum);
          const uint32_t hs = ihash2(fc, u >> 1, v >> 1);
          float e = 0.5f + 0.5f * sin_turns(t_ * (0.12f + (hs & 7) * 0.02f) + ((hs >> 8) & 255) * (1.0f / 256.0f));
          e = w * (0.30f + 0.70f * e * e);
          const int er = (int)(190.0f * e), eg = (int)(40.0f * e), eb = (int)(4.0f * e);
          if (er > r) r = er;
          if (eg > g) g = eg;
          if (eb > b) b = eb;
        }
      }
      p[0] = (uint8_t)std::min(255, r * gain >> 8);
      p[1] = (uint8_t)std::min(255, g * gain >> 8);
      p[2] = (uint8_t)std::min(255, b * gain >> 8);
    });
  }
  // Funken
  for (const Spark &s : spark_) {
    if (!s.on) continue;
    const int u = (int)(s.u + 0.5f), v = (int)(s.v + 0.5f);
    if (u < 0 || u >= FACE || v < 0 || v >= FACE) continue;
    const float k = s.life / s.max_life;   // 1 = frisch
    const PanelMap &m = pm2_[s.face];
    uint8_t *p = out + m.base + u * m.du + v * m.dv;
    const int r = 255, g = (int)(60 + 170 * k * k), b = (int)(10 + 90 * k * k * k);
    p[0] = (uint8_t)std::max<int>(p[0], r * (0.4f + 0.6f * k));
    p[1] = (uint8_t)std::max<int>(p[1], g);
    p[2] = (uint8_t)std::max<int>(p[2], b);
  }
}

// ------------------------------------------------------------------ Unterwasser

Aquarium::Aquarium(const CubeLayout &layout, uint32_t seed) : spl_(layout) {
  rng_ = seed * 2654435761U + 2021U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  t_ = rnd() * 100.0f;
  for (Bubble &b : bub_) respawn_bubble(b, true);
  const uint8_t hues[kJellies] = {215, 130, 190, 20};   // rosa, tuerkis, violett, orange
  for (int i = 0; i < kJellies; i++) {
    Jelly &j = jel_[i];
    j.face = (int)(rbits() % 6);
    sk_.place(j.face, 12.0f + rnd() * 40.0f, 12.0f + rnd() * 40.0f, j.p);
    float d[3] = {rnd() - 0.5f, rnd() - 0.5f, rnd() - 0.5f};
    SkinGeo::tangent(d, j.face, j.h);
    j.phase = rnd();
    j.hue = hues[i];
    j.acc = 0;
    for (int k = 0; k < kTrail; k++) for (int c = 0; c < 3; c++) j.trail[k][c] = j.p[c];
  }
}

void Aquarium::respawn_bubble(Bubble &b, bool anywhere) {
  for (int tries = 0; tries < 8; tries++) {
    b.face = (int)(rbits() % 6);
    sk_.place(b.face, 2.0f + rnd() * 60.0f, 2.0f + rnd() * 60.0f, b.p);
    const float height = SkinGeo::dot(b.p, up_);
    if (anywhere || height < -0.4f) break;   // neue Blasen steigen unten auf
  }
  for (int i = 0; i < 3; i++) b.h[i] = 0;
  b.phase = rnd() * 6.28f;
  b.speed = 0.28f + rnd() * 0.35f;
  b.life = 2.5f + rnd() * 4.0f;
}

void Aquarium::update(uint32_t dt_ms) {
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  t_ += dt;
  update_up();
  horiz_basis(up_, e1_, e2_);
  // Blasen steigen entlang der Haut nach oben und wackeln seitlich
  for (Bubble &b : bub_) {
    b.life -= dt;
    float rise[3];
    SkinGeo::tangent(up_, b.face, rise);
    const int n = b.face % 3;
    float nrm[3] = {0, 0, 0};
    nrm[n] = b.face < 3 ? 1.0f : -1.0f;
    const float perp[3] = {nrm[1] * rise[2] - nrm[2] * rise[1], nrm[2] * rise[0] - nrm[0] * rise[2], nrm[0] * rise[1] - nrm[1] * rise[0]};
    const float wob = 0.10f * sin_turns(t_ * 0.45f + b.phase);
    for (int k = 0; k < 3; k++) b.p[k] += (rise[k] * b.speed + perp[k] * wob) * dt;
    float hh[3] = {rise[0], rise[1], rise[2]};
    sk_.settle(b.p, hh, b.face);
    for (int k = 0; k < 3; k++) b.h[k] = hh[k];
    if (b.life <= 0 || SkinGeo::dot(b.p, up_) > 1.35f) respawn_bubble(b, false);
  }
  // Quallen: pulsieren, gleiten ruckweise vorwaerts und drehen sich langsam
  for (int i = 0; i < kJellies; i++) {
    Jelly &j = jel_[i];
    const float pulse = 0.5f + 0.5f * sin_turns(t_ / 2.6f + j.phase);
    const float speed = 0.02f + 0.17f * pulse * pulse;
    const float turn = 0.35f * sin_turns(t_ * 0.017f + j.phase * 5.0f) * dt;
    float hr[3];
    SkinGeo::rotate(j.h, j.face, std::cos(turn), std::sin(turn), hr);
    for (int k = 0; k < 3; k++) { j.h[k] = hr[k]; j.p[k] += j.h[k] * speed * dt; }
    sk_.settle(j.p, j.h, j.face);
    j.acc += dt;
    if (j.acc >= 0.12f) {
      j.acc = 0;
      for (int k = kTrail - 1; k > 0; k--) std::memcpy(j.trail[k], j.trail[k - 1], sizeof j.trail[k]);
      for (int c = 0; c < 3; c++) j.trail[0][c] = j.p[c];
    }
  }
}

void Aquarium::render(Frame &f) {
  uint8_t *out = f.raw();
  const float t = t_;
  const float sr = 18, sg = 150, sb = 172, dr = 2, dg = 12, db = 46;   // Oberflaeche / Tiefe
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const float *dirf = dir_.face(fc);
    SKIN_FACE_LOOP(m, {
      const float *d = dirf + (v * 64 + u) * 3;
      const float dx = d[0], dy = d[1], dz = d[2];
      const float e = dx * up_[0] + dy * up_[1] + dz * up_[2];
      const float k = 0.5f + 0.5f * e;
      const float kk = k * std::sqrt(k);
      float r = dr + (sr - dr) * kk, g = dg + (sg - dg) * kk, b = db + (sb - db) * kk;
      const float w = ssmooth(-0.15f, 0.8f, e);
      if (w > 0.01f) {
        // Kaustiken: Netz heller Linien aus drei verwobenen Wellenfeldern
        const float r1 = 1.0f - std::fabs(sin_turns(dx * 3.1f + 0.4f * sin_turns(dy * 2.3f + t * 0.05f) + t * 0.03f));
        const float r2 = 1.0f - std::fabs(sin_turns(dy * 2.7f + 0.4f * sin_turns(dz * 3.3f - t * 0.04f) - t * 0.025f));
        const float r3 = 1.0f - std::fabs(sin_turns(dz * 2.9f + 0.4f * sin_turns(dx * 2.1f + t * 0.045f) + t * 0.02f));
        float net = r1 * r2 + r2 * r3 + r3 * r1;
        net = net * net * net * 0.55f;
        if (net > 1.0f) net = 1.0f;
        const float cw = net * w * 0.6f;
        r += 90 * cw; g += 220 * cw; b += 220 * cw;
        // Lichtstrahlen von der Oberflaeche
        const float xh = dx * e1_[0] + dy * e1_[1] + dz * e1_[2], yh = dx * e2_[0] + dy * e2_[1] + dz * e2_[2];
        float ray = 0.5f + 0.5f * sin_turns(xh * 3.2f + yh * 1.7f + t * 0.02f + 0.5f * sin_turns(yh * 2.0f + t * 0.03f));
        ray = ray * ray * ray * w * 0.3f;
        r += 50 * ray; g += 110 * ray; b += 120 * ray;
      }
      p[0] = clamp8i((int)r); p[1] = clamp8i((int)g); p[2] = clamp8i((int)b);
    });
  }
  // Luftblasen
  const float bub[3] = {190, 235, 255};
  for (const Bubble &b : bub_) spl_.add(f, b.p, 1.05f, bub, 0.8f);
  // Quallen
  const HuePalette &hp = huepal();
  for (const Jelly &j : jel_) {
    const float pulse = 0.5f + 0.5f * sin_turns(t_ / 2.6f + j.phase);
    const uint8_t *c = hp.c[j.hue];
    const float rgb[3] = {(float)c[0], (float)c[1], (float)c[2]};
    for (int k = kTrail - 1; k >= 1; k--) {
      const float age = (float)k / kTrail;
      spl_.add(f, j.trail[k], 1.5f + 0.8f * (1.0f - age), rgb, 0.40f * (1.0f - age));
    }
    spl_.add(f, j.p, 4.2f + 1.8f * pulse, rgb, 0.65f);
    const float white[3] = {255, 255, 255};
    spl_.add(f, j.p, 2.0f + 0.6f * pulse, white, 0.42f);
  }
}

// ------------------------------------------------------------------ Fraktal

JuliaSphere::JuliaSphere(const CubeLayout &layout, uint32_t seed) {
  rng_ = seed * 2654435761U + 7777U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  FaceVec fv[6];
  face_vectors(fv);
  for (int fc = 0; fc < 6; fc++)
    for (int cv = 0; cv < N; cv++)
      for (int cu = 0; cu < N; cu++) {
        float q[3];
        for (int k = 0; k < 3; k++) q[k] = fv[fc].p0[k] + fv[fc].ru[k] * (2 * cu + 0.5f) + fv[fc].rv[k] * (2 * cv + 0.5f);
        const float inv = 1.0f / std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
        float *d = &cdir_[((fc * N + cv) * N + cu) * 3];
        for (int k = 0; k < 3; k++) d[k] = q[k] * inv;
      }
  const ColorStop st[] = {{0, 10, 10, 90}, {40, 20, 120, 230}, {80, 120, 240, 255}, {120, 255, 255, 230}, {160, 255, 190, 60}, {200, 220, 40, 120}, {230, 100, 20, 160}};
  build_palette(pal_, st, 7, true);
  t_ = rnd() * 60.0f;
  std::memset(rgb_, 0, sizeof rgb_);
  compute();
}

void JuliaSphere::compute() {
  const float kTwoPi = 6.28318530718f;
  const float theta = t_ * 0.018f;          // Umdrehungen
  const float ct = std::cos(kTwoPi * theta), st = std::sin(kTwoPi * theta);
  const float ang = t_ * 0.045f;
  cre_ = 0.7885f * std::cos(ang);
  cim_ = 0.7885f * std::sin(ang);
  const float n0 = 0.57735027f;             // Drehachse: Raumdiagonale
  const float shift = t_ * 14.0f;
  for (int i = 0; i < CELLS; i++) {
    const float *d = &cdir_[i * 3];
    const float dotn = (d[0] + d[1] + d[2]) * n0;
    const float cx = n0 * (d[2] - d[1]);   // n x d, Komponenten einzeln
    const float cy = n0 * d[0] - n0 * d[2];
    const float cz = n0 * d[1] - n0 * d[0];
    float q[3];
    q[0] = d[0] * ct + cx * st + n0 * dotn * (1 - ct);
    q[1] = d[1] * ct + cy * st + n0 * dotn * (1 - ct);
    q[2] = d[2] * ct + cz * st + n0 * dotn * (1 - ct);
    const float den = 1.25f - q[2];
    float zx = 1.05f * q[0] / den, zy = 1.05f * q[1] / den;
    int n = 0;
    float r2 = zx * zx + zy * zy;
    while (n < kMaxIter && r2 <= 16.0f) {
      const float x2 = zx * zx - zy * zy + cre_;
      zy = 2.0f * zx * zy + cim_;
      zx = x2;
      r2 = zx * zx + zy * zy;
      n++;
    }
    uint8_t *o = &rgb_[i * 3];
    if (n >= kMaxIter) {
      // innen: dunkle Faerbung nach dem Winkel des Orbits
      const int idx = (int)((std::atan2(zy, zx) + 3.14159265f) * 40.7f) & 255;
      for (int k = 0; k < 3; k++) o[k] = (uint8_t)(pal_[idx][k] * 55 >> 8);
    } else {
      const float mu = (float)n + 1.0f - std::log2(std::max(1e-6f, 0.5f * std::log(r2)));
      const int idx = ((int)(mu * 14.0f + shift)) & 255;
      const float br = 0.35f + 0.65f * ssmooth(1.0f, 5.0f, mu);
      for (int k = 0; k < 3; k++) o[k] = (uint8_t)(pal_[idx][k] * br);
    }
  }
}

void JuliaSphere::update(uint32_t dt_ms) {
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  t_ += dt;
  acc_ += dt;
  if (acc_ >= 0.08f) { acc_ = 0; compute(); }
}

void JuliaSphere::render(Frame &f) {
  uint8_t *out = f.raw();
  const Up2x &U = up2x();
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const uint8_t *a = rgb_ + fc * N * N * 3;
    SKIN_FACE_LOOP(m, {
      const uint8_t *r0 = a + U.i0[v] * N * 3, *r1 = a + U.i1[v] * N * 3;
      const int fu = U.w1[u], fv = U.w1[v];
      const int i0 = U.i0[u] * 3, i1 = U.i1[u] * 3;
      for (int k = 0; k < 3; k++) {
        const int top = (4 - fu) * r0[i0 + k] + fu * r0[i1 + k];
        const int bot = (4 - fu) * r1[i0 + k] + fu * r1[i1 + k];
        p[k] = (uint8_t)(((4 - fv) * top + fv * bot) >> 4);
      }
    });
  }
}

}  // namespace cube
