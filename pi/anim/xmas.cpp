#include "xmas.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace cube {

namespace {
constexpr float kTwoPi = 6.28318530718f;
}

// ------------------------------------------------------------------- Schneefall

Snowfall::Snowfall(const CubeLayout &layout, uint32_t seed) {
  rng_ = seed * 2654435761U + 1224U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  fl_ = (Flake *)life_alloc(sizeof(Flake) * kFlakes, false);
  if (fl_) for (int i = 0; i < kFlakes; i++) { respawn(fl_[i]); fl_[i].life = (uint16_t)(rbits() % 1200); }
  ensure();
}

Snowfall::~Snowfall() { life_free(fl_); }

bool Snowfall::ensure() {
  bool fresh;
  uint8_t *m = life_pool_acquire(this, fresh);
  if (!m) return false;
  tf_.inten = m;
  tf_.hue = m + SkinGeo::CELLS;
  return true;
}

void Snowfall::respawn(Flake &q) {
  update_up();
  // Startpunkt moeglichst weit oben: hoechster von 6 Zufallspunkten
  float best = -1e9f;
  for (int i = 0; i < 6; i++) {
    int f = (int)(rbits() % 6);
    float p[3];
    skin_.place(f, 1 + rnd() * 62, 1 + rnd() * 62, p);
    float h = SkinGeo::dot(p, up_) + rnd() * 0.6f;
    if (h > best) { best = h; q.face = (uint8_t)f; q.p[0] = p[0]; q.p[1] = p[1]; q.p[2] = p[2]; }
  }
  q.big = (uint8_t)(rnd() < 0.18f);
  q.life = 0;
  q.sway = rnd() * kTwoPi;
}

void Snowfall::update(uint32_t dt_ms) {
  if (!ensure() || !fl_) return;
  float dt = dt_ms * 0.001f;
  if (dt > 0.08f) dt = 0.08f;
  t_ += dt;
  update_up();
  tf_.decay(std::exp(-dt / 0.14f));
  for (int i = 0; i < kFlakes; i++) {
    Flake &q = fl_[i];
    float g[3];
    SkinGeo::tangent(in_.down, q.face, g);
    // Wehende Bewegung quer dazu, auf horizontalen Flaechen treibt die Flocke langsam
    float sw = std::sin(t_ * 1.3f + q.sway) * 0.5f + std::sin(t_ * 0.7f + 2.0f * q.sway) * 0.5f;
    float perp[3];  // senkrecht zu g in der Flaeche
    const int n = q.face % 3;
    float nn[3] = {0, 0, 0};
    nn[n] = SkinGeo::sign(q.face);
    perp[0] = nn[1] * g[2] - nn[2] * g[1];
    perp[1] = nn[2] * g[0] - nn[0] * g[2];
    perp[2] = nn[0] * g[1] - nn[1] * g[0];
    float v[3];
    for (int k = 0; k < 3; k++) v[k] = g[k] * 0.55f + perp[k] * sw * 0.18f;
    float gl = g[0] * g[0] + g[1] * g[1] + g[2] * g[2];
    if (gl < 0.05f) {  // fast waagerecht: freies Treiben
      float a = q.sway + t_ * 0.4f;
      float h0[3] = {0, 0, 0};
      h0[(n + 1) % 3] = std::cos(a);
      h0[(n + 2) % 3] = std::sin(a);
      for (int k = 0; k < 3; k++) v[k] += h0[k] * 0.12f;
    }
    float sp = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (sp > 1e-5f) {
      float h[3] = {v[0] / sp, v[1] / sp, v[2] / sp};
      int f = q.face;
      move_on_skin(skin_, q.p, h, f, sp * 0.4f * dt * (q.big ? 1.15f : 0.85f));
      q.face = (uint8_t)f;
    }
    int c = skin_.cell_of(q.p, q.face);
    tf_.deposit(c, q.big ? 255 : 200, 0);
    if (q.big) {
      int nb[4];
      skin_.neighbors4(c, nb);
      for (int k = 0; k < 4; k++) tf_.deposit(nb[k], 90, 0);
    }
    if (++q.life > 900 + (i & 255)) respawn(q);  // nach 15-19 s neu von oben
  }
}

void Snowfall::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!ensure()) return;
  // Schneehaube an der unteren Ecke, atmet leicht
  const int pile = (int)((90.0f + 14.0f * std::sin(t_ * 0.3f)) * 64.0f);
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const uint8_t *t = tf_.inten + (fc << 12);
    const int h0 = hm_.h0[fc], hu = hm_.hu[fc], hv = hm_.hv[fc];
    SKIN_FACE_LOOP(m, {
      int val = t[(v << 6) | u];
      int h = h0 + hu * u + hv * v;
      int r = 1, g = 3, b = 12 + (h >> 11);  // Nachthimmel, nach oben etwas heller
      if (h < pile) {
        int a = 120 + ((pile - h) >> 9);
        r = g = a; b = a + 25;
      }
      r += val * 235 >> 8; g += val * 242 >> 8; b += val;
      p[0] = clamp8i(r); p[1] = clamp8i(g); p[2] = clamp8i(b);
    });
  }
}

// ------------------------------------------------------------------- Lichterkette

FairyLights::FairyLights(const CubeLayout &layout, uint32_t seed) {
  rng_ = seed * 2654435761U + 2412U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  for (int s = 0; s < kStrands; s++) {
    int face = (int)(rbits() % 6);
    float p[3], h[3];
    skin_.place(face, 6 + rnd() * 52, 6 + rnd() * 52, p);
    random_heading(rng_, face, h);
    float turn = 0;
    for (int i = 0; i < kPath; i++) {
      turn += (rnd() - 0.5f) * 0.10f;
      turn *= 0.93f;
      float o[3];
      SkinGeo::rotate(h, face, std::cos(turn * 0.35f), std::sin(turn * 0.35f), o);
      SkinGeo::normalize(o);
      for (int k = 0; k < 3; k++) h[k] = o[k];
      move_on_skin(skin_, p, h, face, SkinGeo::kPitch);
      path_[s][i] = (uint16_t)skin_.cell_of(p, face);
    }
  }
  ensure();
}

bool FairyLights::ensure() {
  bool fresh;
  uint8_t *m = life_pool_acquire(this, fresh);
  if (!m) return false;
  tf_.inten = m;
  tf_.hue = m + SkinGeo::CELLS;
  return true;
}

float FairyLights::bulb(int s, int i) const {
  switch (mode_) {
    case 0: return 0.85f + 0.15f * std::sin(t_ * 1.2f + i * 0.5f);              // ruhig, leichtes Atmen
    case 1: {                                                                    // Lauflicht
      float ph = std::fmod(t_ * 0.9f - i * 0.09f - s * 0.31f, 1.0f);
      if (ph < 0) ph += 1.0f;
      return 0.12f + 0.88f * (ph < 0.4f ? 1.0f - ph / 0.4f : 0.0f);
    }
    case 2: {                                                                    // Funkeln
      uint32_t h = hash32((uint32_t)(s * 131 + i) * 977U);
      float ph = std::fmod(t_ * (0.35f + (h & 15) * 0.03f) + (h >> 8 & 255) / 255.0f, 1.0f);
      return 0.08f + 0.92f * (ph < 0.5f ? ph * 2.0f : 2.0f - ph * 2.0f);
    }
    default: return std::sin(t_ * 2.4f + (i & 1) * 3.14159f) > 0 ? 1.0f : 0.1f;  // Wechselblinken
  }
}

void FairyLights::update(uint32_t dt_ms) {
  if (!ensure()) return;
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  t_ += dt;
  mode_ = ((int)(t_ / 12.0f)) & 3;
  tf_.clear();
  static const uint8_t pal[4] = {20, 90, 160, 8};  // Gelb/Gold, Gruen, Blau, Rot (Farbtonindex der HuePalette)
  for (int s = 0; s < kStrands; s++) {
    for (int i = 0; i < kPath; i++) tf_.deposit(path_[s][i], 26, 70);  // Draht, dunkelgruen
    for (int b = 0; b < kBulbs; b++) {
      int c = path_[s][b * kEvery + kEvery / 2];
      float br = bulb(s, b);
      uint8_t hue = pal[(b + s) & 3];
      tf_.deposit(c, (int)(255 * br), hue);
      int nb[4];
      skin_.neighbors4(c, nb);
      for (int k = 0; k < 4; k++) {
        tf_.deposit(nb[k], (int)(150 * br), hue);
        int n2[4];
        skin_.neighbors4(nb[k], n2);
        for (int j = 0; j < 4; j++) tf_.deposit(n2[j], (int)(55 * br), hue);
      }
    }
  }
}

void FairyLights::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!ensure()) return;
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const uint8_t *t = tf_.inten + (fc << 12), *hu = tf_.hue + (fc << 12);
    SKIN_FACE_LOOP(m, {
      int k = (v << 6) | u;
      int val = t[k];
      const uint8_t *c = hp_.c[hu[k]];
      int white = val > 215 ? (val - 215) * 3 : 0;
      p[0] = clamp8i((c[0] * val >> 8) + white);
      p[1] = clamp8i((c[1] * val >> 8) + white);
      p[2] = clamp8i((c[2] * val >> 8) + white);
    });
  }
}

// ------------------------------------------------------------------- Sternenhimmel

Starfield::Starfield(const CubeLayout &layout, uint32_t seed) {
  rng_ = seed * 2654435761U + 1225U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  for (int i = 0; i < kBig; i++) big_[i] = (uint16_t)(rbits() % SkinGeo::CELLS);
  for (int i = 0; i < 256; i++) { float x = i / 255.0f * 2.2f; band_[i] = std::exp(-x * x * 2.2f); }
  ensure();
}

bool Starfield::ensure() {
  bool fresh;
  uint8_t *m = life_pool_acquire(this, fresh);
  if (!m) return false;
  tf_.inten = m;
  tf_.hue = m + SkinGeo::CELLS;
  return true;
}

void Starfield::update(uint32_t dt_ms) {
  if (!ensure()) return;
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  t_ += dt;
  tf_.decay(std::exp(-dt / 0.28f));
  next_meteor_ -= dt;
  if (next_meteor_ <= 0) {
    next_meteor_ = 2.5f + rnd() * 4.0f;
    for (Meteor &m : m_) {
      if (m.on) continue;
      m.on = true;
      m.face = (int)(rbits() % 6);
      skin_.place(m.face, 4 + rnd() * 56, 4 + rnd() * 56, m.p);
      random_heading(rng_, m.face, m.h);
      m.life = 0.8f + rnd() * 0.8f;
      break;
    }
  }
  for (Meteor &m : m_) {
    if (!m.on) continue;
    m.life -= dt;
    if (m.life <= 0) { m.on = false; continue; }
    // in kleinen Schritten, damit keine Zelle uebersprungen wird
    float total = 1.7f * dt;
    int n = std::max(1, (int)(total / SkinGeo::kPitch));
    for (int i = 0; i < n; i++) {
      move_on_skin(skin_, m.p, m.h, m.face, total / n);
      int c = skin_.cell_of(m.p, m.face);
      tf_.deposit(c, 255, 40);
    }
  }
}

void Starfield::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!ensure()) return;
  const int tt = (int)(t_ * 24.0f);
  // Ebene der Milchstrasse (Einheitsnormale)
  const float n[3] = {0.35f, 0.88f, -0.32f};
  const float nl = 1.0f / std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const SkinGeo::Face &g = skin_.g[fc];
    float c0 = SkinGeo::dot(n, g.p0) * nl, cu = SkinGeo::dot(n, g.ru) * nl, cv = SkinGeo::dot(n, g.rv) * nl;
    const uint8_t *t = tf_.inten + (fc << 12);
    SKIN_FACE_LOOP(m, {
      int k = (v << 6) | u;
      uint32_t h = hash32((uint32_t)((fc << 12) | k) * 2246822519U + 374761393U);
      float s = c0 + cu * u + cv * v;  // Abstand von der Milchstrassenebene
      int bi = (int)(std::fabs(s) * 255.0f / 1.0f);
      float band = band_[bi > 255 ? 255 : bi];
      int dust = (int)(band * (10.0f + (float)((h >> 20) & 15)));
      int r = 1 + dust / 2, g2 = 2 + dust / 2, b = 8 + dust;
      // Sterne: ca. 1 von 40 Zellen, in der Milchstrasse etwas mehr
      uint32_t thr = 6 + (uint32_t)(band * 8.0f);
      if ((h & 255) < thr) {
        int ph = (int)((h >> 8) & 255);
        int tw = 150 + (int)(105.0f * std::sin((tt * (1 + ((h >> 16) & 3)) + ph) * 0.0245f));  // 0.0245 = 2pi/256
        int hs = (int)((h >> 24) & 15);
        int br = tw * (80 + (int)((h >> 4) & 127)) >> 8;
        if (hs < 10) { r += br * 215 >> 8; g2 += br * 225 >> 8; b += br; }              // weiss-blau
        else if (hs < 14) { r += br; g2 += br * 220 >> 8; b += br * 120 >> 8; }          // gelb
        else { r += br; g2 += br * 110 >> 8; b += br * 70 >> 8; }                        // orange
      }
      int mt = t[k];
      if (mt) { r += mt; g2 += mt * 235 >> 8; b += mt * 200 >> 8; }
      p[0] = clamp8i(r); p[1] = clamp8i(g2); p[2] = clamp8i(b);
    });
  }
  // grosse Sterne mit Kreuz, atmen
  for (int i = 0; i < kBig; i++) {
    int c = big_[i];
    float tw = 0.6f + 0.4f * std::sin(t_ * (0.9f + (i % 5) * 0.2f) + i);
    int fcc = c >> 12, v = (c >> 6) & 63, u = c & 63;
    uint8_t *p = out + pm_[fcc].base + u * pm_[fcc].du + v * pm_[fcc].dv;
    p[0] = clamp8i((int)(255 * tw)); p[1] = clamp8i((int)(250 * tw)); p[2] = clamp8i((int)(235 * tw));
    int nb[4];
    skin_.neighbors4(c, nb);
    for (int k = 0; k < 4; k++) {
      int f2 = nb[k] >> 12, v2 = (nb[k] >> 6) & 63, u2 = nb[k] & 63;
      uint8_t *q = out + pm_[f2].base + u2 * pm_[f2].du + v2 * pm_[f2].dv;
      q[0] = clamp8i(q[0] + (int)(90 * tw)); q[1] = clamp8i(q[1] + (int)(90 * tw)); q[2] = clamp8i(q[2] + (int)(110 * tw));
    }
  }
}

// ------------------------------------------------------------------- Zuckerstange

CandyCane::CandyCane(const CubeLayout &layout, uint32_t seed) {
  (void)seed;
  make_panel_maps(layout, pm_);
  for (int i = 0; i < 256; i++) sin_[i] = std::sin(kTwoPi * i / 256.0f);
}

void CandyCane::update(uint32_t dt_ms) {
  float dt = dt_ms * 0.001f;
  t_ += dt;
  spin_ += dt * 22.0f * (0.7f + 0.3f * std::sin(t_ * 0.21f));  // Fixpunkt-Umdrehung (256 = eine Runde je Streifen)
  if (spin_ > 1e6f) spin_ -= 1e6f;
}

void CandyCane::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!az_.ok()) return;
  const int spin = (int)spin_;
  const int twist = 380 + (int)(120.0f * std::sin(t_ * 0.17f));  // Streifen pro Hoehe: Drehung der Spirale
  // Farbpaare im Wechsel alle 30 s: rot/weiss, gruen/weiss, rot/gruen
  static const uint8_t pal[3][2][3] = {{{225, 20, 35}, {245, 245, 240}}, {{15, 150, 50}, {245, 245, 240}}, {{225, 20, 35}, {15, 150, 50}}};
  const int pi = ((int)(t_ / 30.0f)) % 3;
  const uint8_t *ca = pal[pi][0], *cb = pal[pi][1];
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const uint8_t *an = az_.face(fc);
    const int h0 = hm_.h0[fc], hu = hm_.hu[fc], hv = hm_.hv[fc];
    SKIN_FACE_LOOP(m, {
      int h = (h0 + hu * u + hv * v) >> 6;  // 0..1024
      int ph = (an[(v << 6) | u] * 5 + ((h * twist) >> 9) - spin) & 255;  // 5 Streifenpaare um den Umfang
      float s = sin_[ph];
      float w = 0.5f + 2.2f * s;           // weiche Kante
      w = w < 0 ? 0 : (w > 1 ? 1 : w);
      float shade = 0.78f + 0.22f * sin_[(ph + 64) & 255];  // leichte Wolbung
      int r = (int)((ca[0] + (cb[0] - ca[0]) * w) * shade);
      int g = (int)((ca[1] + (cb[1] - ca[1]) * w) * shade);
      int b = (int)((ca[2] + (cb[2] - ca[2]) * w) * shade);
      p[0] = clamp8i(r); p[1] = clamp8i(g); p[2] = clamp8i(b);
    });
  }
}

}  // namespace cube
