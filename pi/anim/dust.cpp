#include "dust.h"

#include <algorithm>
#include <cmath>

#include "draw.h"

namespace cube {

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kFigR = 0.60f;      // Winkelradius der Figur (Bogenmass); a,b = +-1 liegen bei diesem Winkel
constexpr float kDur[5] = {2.5f, 6.0f, 7.0f, 4.5f, 1.0f};  // Staub, Sammeln, Halten, Zerfallen, Pause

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
inline float mix(float a, float b, float t) { return a + (b - a) * t; }
inline float smooth01(float x) { x = clampf(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

bool in_tri(float px, float py, float ax, float ay, float bx, float by, float cx, float cy) {
  const float d1 = (px - bx) * (ay - by) - (ax - bx) * (py - by);
  const float d2 = (px - cx) * (by - cy) - (bx - cx) * (py - cy);
  const float d3 = (px - ax) * (cy - ay) - (cx - ax) * (py - ay);
  const bool neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
  return !(neg && pos);
}

// Abstand zum regelmaessigen Stern (nach Inigo Quilez), Spitze nach oben; <0 = innen
float sd_star5(float x, float y, float r, float rf) {
  const float k1x = 0.809016994375f, k1y = -0.587785252292f, k2x = -k1x, k2y = k1y;
  x = std::fabs(x);
  float d = k1x * x + k1y * y;
  const float m1 = 2.0f * std::max(d, 0.0f);
  x -= m1 * k1x; y -= m1 * k1y;
  d = k2x * x + k2y * y;
  const float m2 = 2.0f * std::max(d, 0.0f);
  x -= m2 * k2x; y -= m2 * k2y;
  x = std::fabs(x);
  y -= r;
  const float bax = rf * (-k1y) - 0.0f, bay = rf * k1x - 1.0f;
  const float h = clampf((x * bax + y * bay) / (bax * bax + bay * bay), 0.0f, r);
  const float dx = x - bax * h, dy = y - bay * h;
  return std::sqrt(dx * dx + dy * dy) * ((y * bax - x * bay) > 0 ? 1.0f : -1.0f);
}

bool snow_inside(float a, float b) {
  const float r = std::sqrt(a * a + b * b);
  if (r > 0.97f) return false;
  if (r < 0.07f) return true;
  const float sector = kPi / 3.0f;
  float th = std::atan2(b, a);
  if (th < 0) th += 2.0f * kPi;
  float tm = std::fmod(th, sector);
  if (tm > sector * 0.5f) tm = sector - tm;
  const float s = r * std::cos(tm), q = r * std::sin(tm);
  if (q < 0.055f) return true;  // Arm
  static const float s0[2] = {0.38f, 0.66f};
  for (int k = 0; k < 2; k++) {  // Seitenaeste unter 60 Grad
    const float ds = s - s0[k];
    const float t = ds * 0.5f + q * 0.8660254f, pp = std::fabs(-ds * 0.8660254f + q * 0.5f);
    if (t >= 0 && t < 0.30f * (1.15f - s0[k]) && pp < 0.045f) return true;
  }
  return false;
}

// Farbe eines Korns in der Figur
void colour(int fig, float a, float b, float h1, float h2, float out[3]) {
  float c[3] = {255, 255, 255};
  switch (fig) {
    case 0: {  // Herz: rosa bis rot, ein paar goldene Funken
      const float t = clampf(0.5f + 0.5f * b + 0.25f * (h1 - 0.5f), 0, 1);
      c[0] = 255; c[1] = mix(60, 170, t * t); c[2] = mix(110, 170, t * 0.6f);
      if (h2 < 0.10f) { c[0] = 255; c[1] = 220; c[2] = 130; }
      break;
    }
    case 1: {  // Stern: Gold, innen heller
      const float rr = std::sqrt(a * a + b * b);
      c[0] = 255; c[1] = mix(235, 170, clampf(rr, 0, 1)); c[2] = mix(190, 60, clampf(rr * 1.1f, 0, 1));
      break;
    }
    case 2: {  // Mond: kuehles Weiss bis Hellblau
      const float t = clampf(0.5f + 0.5f * a + 0.3f * (h1 - 0.5f), 0, 1);
      c[0] = mix(255, 170, t); c[1] = mix(250, 205, t); c[2] = 255;
      break;
    }
    case 3: {  // Weihnachtsbaum: Gruen, Stamm braun, goldene Spitze, bunte Kugeln
      if (b < -0.72f) { c[0] = 190; c[1] = 115; c[2] = 55; }
      else if (b > 0.80f) { c[0] = 255; c[1] = 225; c[2] = 110; }
      else if (h2 < 0.07f) { c[0] = 255; c[1] = 60; c[2] = 60; }
      else if (h2 < 0.13f) { c[0] = 255; c[1] = 220; c[2] = 100; }
      else if (h2 < 0.17f) { c[0] = 110; c[1] = 170; c[2] = 255; }
      else { c[0] = mix(30, 90, h1); c[1] = mix(190, 255, h1); c[2] = mix(60, 110, h1); }
      break;
    }
    case 4: {  // Katze: warmes Orange/Weiss
      const float t = clampf(0.5f + 0.5f * b + 0.3f * (h1 - 0.5f), 0, 1);
      c[0] = 255; c[1] = mix(130, 215, t); c[2] = mix(60, 160, t);
      break;
    }
    default: {  // Schneeflocke: Eisblau, Kern weiss
      const float rr = std::sqrt(a * a + b * b);
      const float t = clampf(rr * 1.1f, 0, 1);
      c[0] = mix(255, 120, t); c[1] = mix(255, 190, t); c[2] = 255;
      break;
    }
  }
  for (int i = 0; i < 3; i++) out[i] = c[i];
}

}  // namespace

const char *StarDust::figure_name(int i) {
  static const char *n[kFigures] = {"Herz", "Stern", "Mond", "Weihnachtsbaum", "Katze", "Schneeflocke"};
  return (i >= 0 && i < kFigures) ? n[i] : "?";
}

bool StarDust::inside(int fig, float a, float b) {
  switch (fig) {
    case 0: {  // Herz
      const float x = a * 1.25f, y = b * 1.25f + 0.15f;
      const float q = x * x + y * y - 1.0f;
      return q * q * q - x * x * y * y * y <= 0.0f;
    }
    case 1:  // Stern
      return sd_star5(a, b + 0.10f, 0.98f, 0.46f) < 0.0f;
    case 2: {  // Mond (Sichel, oeffnet nach rechts)
      const float aa = a + 0.05f;
      const bool big = aa * aa + b * b <= 0.90f * 0.90f;
      const float cx = aa - 0.45f, cy = b - 0.10f;
      return big && cx * cx + cy * cy > 0.74f * 0.74f;
    }
    case 3: {  // Weihnachtsbaum: Stamm + drei Stufen
      if (std::fabs(a) < 0.11f && b >= -0.97f && b < -0.70f) return true;
      static const float base[3] = {-0.72f, -0.28f, 0.12f}, apex[3] = {0.0f, 0.45f, 0.95f}, hw[3] = {0.82f, 0.66f, 0.50f};
      for (int k = 0; k < 3; k++)
        if (b >= base[k] && b <= apex[k] && std::fabs(a) <= hw[k] * (apex[k] - b) / (apex[k] - base[k])) return true;
      return false;
    }
    case 4: {  // Katze: Kopf mit Ohren, Augen ausgespart
      const float hx = a / 0.80f, hy = (b + 0.12f) / 0.64f;
      bool in = hx * hx + hy * hy <= 1.0f;
      if (in_tri(a, b, -0.74f, 0.05f, -0.80f, 0.92f, -0.14f, 0.42f)) in = true;
      if (in_tri(a, b, 0.74f, 0.05f, 0.80f, 0.92f, 0.14f, 0.42f)) in = true;
      if (!in) return false;
      for (int s = -1; s <= 1; s += 2) {
        const float ex = a - 0.32f * s, ey = b - 0.0f;
        if ((ex * ex) / (0.10f * 0.10f) + (ey * ey) / (0.16f * 0.16f) <= 1.0f) return false;  // Augen
      }
      if (in_tri(a, b, -0.07f, -0.18f, 0.07f, -0.18f, 0.0f, -0.28f)) return false;  // Nase
      return true;
    }
    default:
      return snow_inside(a, b);
  }
}

StarDust::StarDust(const CubeLayout &layout, uint32_t seed) : SkinShow(layout, seed) {
  buf_.assign((size_t)SkinGeo::CELLS * 3, 0);
  star_.assign(SkinGeo::CELLS, 0);
  for (int c = 0; c < SkinGeo::CELLS; c++) {
    const uint32_t hh = hash32((uint32_t)c * 2246822519u + seed * 977u);
    if ((hh & 255) < 6) star_[c] = (uint8_t)(18 + ((hh >> 8) & 31));
  }
  g_.resize(kN);
  phase_ = Rest;
  phase_t_ = kDur[Rest];  // gleich mit der ersten Figur loslegen
  figure_ = -1;
  for (int f = 0; f < 6; f++) {
    skin_.cell_pos((f << 12) | (32 << 6) | 32, face_n_[f]);
    norm3(face_n_[f]);
  }
}

void StarDust::basis(float n[3], float r[3], float u[3]) const {
  static const int order[6] = {0, 2, 4, 1, 3, 5};
  const int k = started_ > 0 ? started_ - 1 : 0;  // Flaeche des laufenden Durchlaufs: jede Figur auf einer anderen, nach 6 Figuren versetzt
  const float *fn = face_n_[order[(k + k / 6) % 6]];
  for (int i = 0; i < 3; i++) n[i] = fn[i];
  float d = dot3(up_, n);
  for (int i = 0; i < 3; i++) u[i] = up_[i] - d * n[i];
  if (dot3(u, u) < 1e-4f) {  // Flaeche liegt waagerecht: "oben" ist dann beliebig
    d = dot3(e1_, n);
    for (int i = 0; i < 3; i++) u[i] = e1_[i] - d * n[i];
  }
  norm3(u);
  cross3(u, n, r);  // von aussen gesehen: rechts = oben x nach aussen
}

void StarDust::target(const Grain &gr, const float n[3], const float r[3], const float u[3], float out[3]) const {
  const float tr = std::tan(kFigR);
  for (int i = 0; i < 3; i++) out[i] = n[i] + tr * (gr.a * r[i] + gr.b * u[i]);
  norm3(out);
}

void StarDust::start_cycle() {
  if (figure_ >= 0) cycles_++;
  started_++;
  figure_ = (started_ - 1) % kFigures;
  cycle_t_ = 0;
  phase_t_ = 0;
  phase_ = Dust;
  float n[3], r[3], u[3];
  basis(n, r, u);
  for (int i = 0; i < 3; i++) centre_[i] = n[i];
  for (Grain &gr : g_) {
    float a = 0, b = 0;
    for (int tries = 0; tries < 60; tries++) {
      a = rnd() * 2.0f - 1.0f; b = rnd() * 2.0f - 1.0f;
      if (inside(figure_, a, b)) break;
    }
    gr.a = a; gr.b = b;
    target(gr, n, r, u, gr.tgt);
    colour(figure_, a, b, rnd(), rnd(), gr.base);
    gr.delay = 3.0f * rnd();
    gr.bright = 0.65f + 0.35f * rnd();
    gr.ph = rnd() * 2.0f * kPi;
    gr.arr = 0;
    // Startpunkt: das Ziel nach aussen verschoben (Staub fliegt von aussen herein)
    float out[3] = {gr.tgt[0] - n[0] * dot3(gr.tgt, n), gr.tgt[1] - n[1] * dot3(gr.tgt, n), gr.tgt[2] - n[2] * dot3(gr.tgt, n)};
    if (dot3(out, out) < 1e-6f) for (int i = 0; i < 3; i++) out[i] = r[i];
    norm3(out);
    for (int i = 0; i < 3; i++) out[i] += 0.45f * (rnd() - 0.5f);
    float t[3] = {gr.tgt[0], gr.tgt[1], gr.tgt[2]};
    const float dot = dot3(out, t);
    for (int i = 0; i < 3; i++) out[i] -= dot * t[i];
    norm3(out);
    const float dl = 0.25f + 0.95f * rnd();
    for (int i = 0; i < 3; i++) gr.p[i] = t[i] * std::cos(dl) + out[i] * std::sin(dl);
    norm3(gr.p);
    float sw[3];
    cross3(n, gr.p, sw);
    for (int i = 0; i < 3; i++) gr.v[i] = 0.18f * sw[i];
  }
}

void StarDust::burst() {
  float n[3], r[3], u[3];
  basis(n, r, u);
  for (Grain &gr : g_) {
    float out[3] = {gr.p[0] - n[0] * dot3(gr.p, n), gr.p[1] - n[1] * dot3(gr.p, n), gr.p[2] - n[2] * dot3(gr.p, n)};
    if (dot3(out, out) < 1e-6f) for (int i = 0; i < 3; i++) out[i] = r[i];
    norm3(out);
    const float sp = 0.45f + 1.1f * rnd();
    float sw[3];
    cross3(n, gr.p, sw);
    for (int i = 0; i < 3; i++) gr.v[i] += out[i] * sp + sw[i] * 0.5f + 0.35f * (rnd() - 0.5f);
    const float d = dot3(gr.v, gr.p);
    for (int i = 0; i < 3; i++) gr.v[i] -= d * gr.p[i];
  }
}

int StarDust::formed() const {
  int n = 0;
  for (const Grain &gr : g_) {
    float d[3] = {gr.p[0] - gr.tgt[0], gr.p[1] - gr.tgt[1], gr.p[2] - gr.tgt[2]};
    if (dot3(d, d) < 0.04f * 0.04f) n++;
  }
  return n;
}

void StarDust::tick(float dt) {
  decay_ = std::exp(-dt / 0.09f);
  if (figure_ < 0) start_cycle();
  cycle_t_ += dt;
  phase_t_ += dt;
  while (phase_t_ >= kDur[phase_]) {  // naechste Phase
    phase_t_ -= kDur[phase_];
    if (phase_ == Rest) { start_cycle(); phase_t_ = 0; break; }
    phase_ = (Phase)(phase_ + 1);
    if (phase_ == Disperse) burst();
  }
  // Schuetteln: Figur zerstiebt sofort
  if (in_.shake > 0.5f && (phase_ == Gather || phase_ == Hold) && cycle_t_ > 4.0f) {
    phase_ = Disperse; phase_t_ = 0;
    burst();
  }
  switch (phase_) {
    case Dust: fade_ = smooth01(cycle_t_ / 1.8f); break;
    case Gather: case Hold: fade_ = 1.0f; break;
    case Disperse: fade_ = 1.0f - smooth01(phase_t_ / 3.8f); break;
    default: fade_ = 0.0f; break;
  }
  float n[3], r[3], u[3];
  basis(n, r, u);
  for (int i = 0; i < 3; i++) centre_[i] = n[i];
  const int subs = std::max(1, (int)std::ceil(dt / 0.025f));
  const float h = dt / (float)subs;
  const float level = in_.level;
  for (Grain &gr : g_) {
    target(gr, n, r, u, gr.tgt);
    for (int s = 0; s < subs; s++) {
      float gate = 0, K = 0, C = 0.6f;
      if (phase_ == Hold) { gate = 1; K = 30.0f; C = 8.8f; }
      else if (phase_ == Gather) {
        gate = smooth01((phase_t_ - gr.delay) / 1.2f);
        K = 12.0f * gate;
        C = 0.6f * (1.0f - gate) + 5.9f * gate;
      } else if (phase_ == Disperse || phase_ == Rest) C = 0.55f;
      float tg[3] = {gr.tgt[0], gr.tgt[1], gr.tgt[2]};
      if (phase_ == Hold) {  // leichtes Zittern der Figur
        const float j = 0.004f * (1.0f + 1.5f * level);
        tg[0] += j * std::sin(t_ * 2.1f + gr.ph); tg[1] += j * std::sin(t_ * 1.7f + gr.ph * 2.3f); tg[2] += j * std::sin(t_ * 2.6f + gr.ph * 1.1f);
      }
      float a[3] = {0, 0, 0};
      if (K > 0) for (int i = 0; i < 3; i++) a[i] = K * (tg[i] - gr.p[i]);
      if (phase_ == Dust || phase_ == Gather) {
        const float free = 1.0f - gate;
        float sw[3];
        cross3(n, gr.p, sw);
        for (int i = 0; i < 3; i++) a[i] += free * 0.10f * sw[i];
        a[0] += free * 0.18f * std::sin(t_ * 1.3f + gr.ph * 7.0f);
        a[1] += free * 0.18f * std::sin(t_ * 1.1f + gr.ph * 3.0f);
        a[2] += free * 0.18f * std::sin(t_ * 0.9f + gr.ph * 5.0f);
      }
      for (int i = 0; i < 3; i++) { gr.v[i] += (a[i] - C * gr.v[i]) * h; gr.p[i] += gr.v[i] * h; }
      norm3(gr.p);
      const float d = dot3(gr.v, gr.p);
      for (int i = 0; i < 3; i++) gr.v[i] -= d * gr.p[i];
    }
    float d[3] = {gr.p[0] - gr.tgt[0], gr.p[1] - gr.tgt[1], gr.p[2] - gr.tgt[2]};
    gr.arr = (phase_ == Disperse || phase_ == Rest) ? gr.arr * std::exp(-dt / 1.5f) : clampf(1.0f - std::sqrt(dot3(d, d)) / 0.30f, 0.0f, 1.0f);
  }
}

void StarDust::plotc(const float d[3], float r, float g, float b) {
  int face;
  float p[3];
  if (!project_dir(d, face, p)) return;
  const int c = skin_.cell_of(p, face);
  uint8_t *o = &buf_[3 * (size_t)c];
  o[0] = std::max(o[0], to8(r)); o[1] = std::max(o[1], to8(g)); o[2] = std::max(o[2], to8(b));
  int nb[4];
  skin_.neighbors4(c, nb);
  for (int k = 0; k < 4; k++) {
    uint8_t *q = &buf_[3 * (size_t)nb[k]];
    q[0] = std::max(q[0], to8(r * 0.25f)); q[1] = std::max(q[1], to8(g * 0.25f)); q[2] = std::max(q[2], to8(b * 0.25f));
  }
}

void StarDust::draw() {
  for (uint8_t &v : buf_) v = (uint8_t)(v * decay_);
  const float level = in_.level;
  if (fade_ > 0.001f) {
    for (const Grain &gr : g_) {
      const float tw = 0.65f + 0.35f * std::sin(t_ * (2.0f + 0.7f * gr.ph) + gr.ph * 9.0f);
      const float s = std::sin(t_ * (3.0f + 0.4f * gr.ph) + gr.ph * 17.0f);
      float fl = s > 0 ? std::pow(s, 12.0f) : 0.0f;  // kurzes Aufblitzen
      fl *= 0.6f + 0.8f * level;
      const float w = gr.arr;
      float c[3];
      for (int i = 0; i < 3; i++) {
        const float dust = i == 0 ? 255.0f : (i == 1 ? 225.0f : 170.0f);
        c[i] = mix(dust, gr.base[i], w);
        c[i] = mix(c[i], 255.0f, 0.8f * fl);
      }
      const float br = gr.bright * tw * fade_ * (0.9f + 0.7f * fl) * (0.55f + 0.45f * w);
      plotc(gr.p, c[0] * br, c[1] * br, c[2] * br);
    }
  }
  for (int c = 0; c < SkinGeo::CELLS; c++) {
    const uint8_t *o = &buf_[3 * (size_t)c];
    float r = 1.0f + o[0], g = 2.0f + o[1], b = 6.0f + o[2];
    if (star_[c]) {
      const float s = star_[c] * (0.6f + 0.4f * std::sin(t_ * 1.7f + (float)c * 0.37f));
      r += s * 0.8f; g += s * 0.85f; b += s;
    }
    rgb_[3 * (size_t)c] = to8(r); rgb_[3 * (size_t)c + 1] = to8(g); rgb_[3 * (size_t)c + 2] = to8(b);
  }
}

}  // namespace cube
