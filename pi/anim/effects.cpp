#include "effects.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#if defined(ESP_PLATFORM)
#include "esp_heap_caps.h"
#include "esp_log.h"
#endif

namespace cube {

namespace {

constexpr float kPi = 3.14159265358979f;

inline uint8_t clamp8(float x) { return x <= 0 ? 0 : (x >= 255 ? 255 : (uint8_t)x); }

// Farbton 0..1, volle Saettigung und Helligkeit
Rgb hue_rgb(float h) {
  h -= std::floor(h);
  float x = h * 6.0f;
  int s = (int)x;
  float f = x - s;
  float r, g, b;
  switch (s) {
    case 0: r = 1; g = f; b = 0; break;
    case 1: r = 1 - f; g = 1; b = 0; break;
    case 2: r = 0; g = 1; b = f; break;
    case 3: r = 0; g = 1 - f; b = 1; break;
    case 4: r = f; g = 0; b = 1; break;
    default: r = 1; g = 0; b = 1 - f; break;
  }
  return {clamp8(r * 255), clamp8(g * 255), clamp8(b * 255)};
}

// Flammenfarbe je Hitze (0..255): schwarz -> dunkelrot -> rot -> orange -> gelb -> fast weiss
struct FirePalette {
  uint8_t c[256][3];
  FirePalette() {
    for (int h = 0; h < 256; h++) {
      float r = std::min(255.0f, h * 2.4f);
      float g = std::min(255.0f, std::max(0.0f, (h - 105) * 2.0f));
      float b = std::min(255.0f, std::max(0.0f, (h - 225) * 8.0f));
      if (h < 12) { float k = h / 12.0f; r *= k; }  // ganz unten weich ausblenden
      c[h][0] = clamp8(r); c[h][1] = clamp8(g); c[h][2] = clamp8(b);
    }
  }
};

const FirePalette &fire_palette() {
  static const FirePalette p;
  return p;
}

}  // namespace

void make_panel_maps(const CubeLayout &lay, PanelMap out[6]) {
  for (int f = 0; f < 6; f++) {
    int panel = f < 3 ? lay.upper[f] : lay.lower[f - 3];
    int uc = lay.up_corner[panel];
    int x0, y0, x1, y1, x2, y2;
    canon_to_phys(uc, 0, 0, x0, y0);
    canon_to_phys(uc, 1, 0, x1, y1);
    canon_to_phys(uc, 0, 1, x2, y2);
    out[f].base = ((y0 * W) + panel * FACE + x0) * 3;
    out[f].du = ((y1 - y0) * W + (x1 - x0)) * 3;
    out[f].dv = ((y2 - y0) * W + (x2 - x0)) * 3;
  }
}

// ------------------------------------------------------------------------ Fire

uint32_t Fire::rbits() {
  rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
  return rng_;
}

Fire::Fire(const CubeLayout &layout, uint32_t seed) : rng_(seed * 2654435761U + 4242U) {
  if (rng_ == 0) rng_ = 1;
  make_panel_maps(layout, pm_);
  const size_t n = CELLS;
#if defined(ESP_PLATFORM)
  heat_ = (uint8_t *)heap_caps_calloc(1, n, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  bool internal = heat_ != nullptr;
  if (!heat_) heat_ = (uint8_t *)heap_caps_calloc(1, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  ESP_LOGI("feuer", "Hitzefeld (%u KB) im %s", (unsigned)(n / 1024), internal ? "internen RAM" : (heat_ ? "PSRAM (langsamer)" : "FEHLER: kein Speicher"));
#else
  heat_ = (uint8_t *)std::calloc(1, n);
#endif

  // Nachbarn "darunter" fuer die Zellen am Rand der Flaeche (u=63 oder v=63): gerade (+1,+1), rechts (+1,0), links (0,+1)
  auto nb = [&](int f, int u, int v, int du, int dv) -> int {
    int nu = u + du, nv = v + dv;
    bool ou = nu >= FACE, ov = nv >= FACE;
    if (!ou && !ov) return cell_index(f, nu, nv);
    if (ou && ov) return -1;  // ueber die Ecke: nicht verbunden
    return ou ? geom_.edge_neighbor(f, 0, nv) : geom_.edge_neighbor(f, 1, nu);
  };
  int e = 0;
  for (int f = 0; f < 6; f++) {
    for (int k = 0; k < 2 * FACE - 1; k++) {
      int u, v;
      if (k < FACE) { u = FACE - 1; v = k; } else { u = k - FACE; v = FACE - 1; }
      EdgeCell &c = edge_[e++];
      c.idx = (uint16_t)cell_index(f, u, v);
      int s0 = nb(f, u, v, 1, 1), s1 = nb(f, u, v, 1, 0), s2 = nb(f, u, v, 0, 1);
      if (s1 < 0) s1 = s2;  // (nie beide -1: Ecke 63,63 hat (64,63) und (63,64) als Kantennachbarn)
      if (s2 < 0) s2 = s1;
      if (s0 < 0) s0 = s1;
      c.src[0] = (uint16_t)s0; c.src[1] = (uint16_t)s1; c.src[2] = (uint16_t)s2;
    }
  }
  n_ignite_ = 0;
  for (int f = 3; f < 6; f++)
    for (int v = 0; v < FACE; v++)
      for (int u = 0; u < FACE; u++)
        if (u + v >= kBase && n_ignite_ < kIgniteCells) ignite_[n_ignite_++] = (uint16_t)cell_index(f, u, v);
  std::memset(edge_new_, 0, sizeof edge_new_);
}

Fire::~Fire() {
#if defined(ESP_PLATFORM)
  heap_caps_free(heat_);
#else
  std::free(heat_);
#endif
}

float Fire::cool_now() const {
  const float t = t_ms_ * 0.001f;
  // zwei langsame Wellen ergeben Boeen: mal flackert es niedrig, mal schlaegt eine hohe Flamme bis ueber den Aequator
  float g = 0.5f + 0.5f * (0.6f * std::sin(2.0f * kPi * t / 3.7f) + 0.4f * std::sin(2.0f * kPi * t / 1.45f + 1.3f));
  return kCoolMax - (kCoolMax - kCoolMin) * g;
}

void Fire::step() {
  // Abkuehlung: Produkt zweier Zufallsbytes (viele kleine, wenige grosse Werte -> Zungen und Luecken in den Flammen),
  // cool = b1*b2*cmax >> 24 mit cmax = 4*cool_now()*256, im Mittel gleich cool_now()
  const uint32_t cmax = (uint32_t)(4.0f * cool_now() * 256.0f);
  // 1) Kantenzellen aus dem alten Zustand berechnen (sie lesen ueber die Kante in andere Flaechen)
  for (int e = 0; e < kEdgeCells; e++) {
    uint32_t r = rbits();
    uint32_t pick = r & 3;
    int s = edge_[e].src[pick < 2 ? 0 : (pick == 2 ? 1 : 2)];
    uint32_t c = ((((r >> 8) & 255) * ((r >> 16) & 255)) * cmax) >> 24;
    int h = heat_[s];
    edge_new_[e] = (uint8_t)(h > (int)c ? h - (int)c : 0);
  }
  // 2) Innere Zellen an Ort und Stelle von oben nach unten: die Zellen darunter sind noch alt, die Hitze steigt je Schritt um eine Zelle
  for (int f = 0; f < 6; f++) {
    uint8_t *h = heat_ + (f << 12);
    for (int v = 0; v < FACE - 1; v++) {
      uint8_t *row = h + (v << 6);
      for (int u = 0; u < FACE - 1; u++) {
        uint32_t r = rbits();
        uint32_t pick = r & 3;
        int off = pick < 2 ? 65 : (pick == 2 ? 1 : 64);
        uint32_t c = ((((r >> 8) & 255) * ((r >> 16) & 255)) * cmax) >> 24;
        int hv = row[u + off];
        row[u] = (uint8_t)(hv > (int)c ? hv - (int)c : 0);
      }
    }
  }
  for (int e = 0; e < kEdgeCells; e++) heat_[edge_[e].idx] = edge_new_[e];
  // 3) Zuendzone: flackernd heiss
  for (int i = 0; i < n_ignite_; i++) heat_[ignite_[i]] = (uint8_t)(200 + ((rbits() >> 24) * 56 >> 8));
}

void Fire::update(uint32_t dt_ms) {
  t_ms_ += dt_ms;
  acc_ms_ += dt_ms;
  int n = 0;
  while (acc_ms_ >= kStepMs && n < 3) { step(); acc_ms_ -= kStepMs; n++; }
  if (acc_ms_ >= kStepMs) acc_ms_ = 0;
}

void Fire::render(Frame &f) {
  const FirePalette &pal = fire_palette();
  uint8_t *out = f.raw();
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const uint8_t *h = heat_ + (fc << 12);
    // Innere Schleife entlang der Bildzeile (kleinerer Byte-Schritt): ist das Panel gedreht, laufen u und v sonst
    // quer durch den Bildspeicher, und im PSRAM kostet jeder Sprung in eine andere Zeile Zeit.
    if (std::abs(m.du) <= std::abs(m.dv)) {
      for (int v = 0; v < FACE; v++) {
        uint8_t *p = out + m.base + v * m.dv;
        const uint8_t *hr = h + (v << 6);
        for (int u = 0; u < FACE; u++, p += m.du) {
          const uint8_t *c = pal.c[hr[u]];
          p[0] = c[0]; p[1] = c[1]; p[2] = c[2];
        }
      }
    } else {
      for (int u = 0; u < FACE; u++) {
        uint8_t *p = out + m.base + u * m.du;
        const uint8_t *hc = h + u;
        for (int v = 0; v < FACE; v++, p += m.dv) {
          const uint8_t *c = pal.c[hc[v << 6]];
          p[0] = c[0]; p[1] = c[1]; p[2] = c[2];
        }
      }
    }
  }
}

// ------------------------------------------------------------------- Fireworks

uint32_t Fireworks::rbits() {
  rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
  return rng_;
}

float Fireworks::rnd() { return (rbits() & 0xFFFFFF) / 16777216.0f; }

void Fireworks::world_to_cube(float x, float y, float z, float out[3]) {
  // Welt: z = Raumdiagonale (1,1,1)/sqrt3 nach oben, x = (1,-1,0)/sqrt2, y = (1,1,-2)/sqrt6
  constexpr float a = 0.57735027f, b = 0.70710678f, c = 0.40824829f, d = 0.81649658f;
  out[0] = b * x + c * y + a * z;
  out[1] = -b * x + c * y + a * z;
  out[2] = -d * y + a * z;
}

Fireworks::Fireworks(const CubeLayout &layout, uint32_t seed) : lay_(layout), rng_(seed * 2654435761U + 9001U) {
  if (rng_ == 0) rng_ = 1;
  make_panel_maps(layout, pm_);
  for (int i = 0; i < kShots; i++) { shots_[i].state = Idle; shots_[i].wait = 0.35f * i + rnd() * 0.5f; }
}

bool Fireworks::project(const float q[3], int &face, int &u, int &v) const {
  float ax = std::fabs(q[0]), ay = std::fabs(q[1]), az = std::fabs(q[2]);
  int a = 0;
  float m = ax;
  if (ay > m) { a = 1; m = ay; }
  if (az > m) { a = 2; m = az; }
  if (m < 1e-5f) return false;
  face = q[a] > 0 ? a : a + 3;
  const FaceFrame &fr = geom_.face(face);
  float su = (q[0] * fr.r[0] + q[1] * fr.r[1] + q[2] * fr.r[2]) / m;
  float sv = (q[0] * fr.d[0] + q[1] * fr.d[1] + q[2] * fr.d[2]) / m;
  u = (int)((su + 1.0f) * 32.0f);
  v = (int)((sv + 1.0f) * 32.0f);
  u = u < 0 ? 0 : (u > FACE - 1 ? FACE - 1 : u);
  v = v < 0 ? 0 : (v > FACE - 1 ? FACE - 1 : v);
  return true;
}

void Fireworks::add_px(Frame &f, int face, int u, int v, int r, int g, int b) const {
  const PanelMap &m = pm_[face];
  uint8_t *p = f.raw() + m.base + u * m.du + v * m.dv;
  int x;
  x = p[0] + r; p[0] = (uint8_t)(x > 255 ? 255 : x);
  x = p[1] + g; p[1] = (uint8_t)(x > 255 ? 255 : x);
  x = p[2] + b; p[2] = (uint8_t)(x > 255 ? 255 : x);
}

void Fireworks::start_rocket(Shot &s) {
  float ph = rnd() * 2.0f * kPi;
  s.hx = std::cos(ph); s.hy = std::sin(ph);
  s.rho = 0.42f + 0.36f * rnd();
  s.z0 = -1.45f;                    // tief unten, nahe der untersten Ecke
  s.z1 = -0.25f + 1.05f * rnd();    // Hoehe des Platzens
  s.dur = 0.85f + 0.5f * rnd();
  s.age = 0;
  s.state = Rocket;
}

void Fireworks::start_burst(Shot &s) {
  s.state = Burst;
  s.age = 0;
  float r = rnd();
  s.type = r < 0.45f ? Peony : (r < 0.68f ? Ring : (r < 0.84f ? Willow : Double));
  float h1 = rnd();
  s.c1 = hue_rgb(h1);
  s.c2 = s.c1;
  switch (s.type) {
    case Peony:
      s.n = 96 + (int)(rnd() * 28); s.speed = 1.05f + 0.35f * rnd(); s.drag = 2.1f; s.grav = 0.5f; s.life = 2.0f + 0.5f * rnd();
      break;
    case Ring:
      s.n = 72; s.speed = 1.1f + 0.3f * rnd(); s.drag = 2.0f; s.grav = 0.35f; s.life = 2.1f + 0.4f * rnd();
      break;
    case Willow:
      s.n = 100; s.speed = 0.85f + 0.2f * rnd(); s.drag = 1.5f; s.grav = 1.0f; s.life = 3.0f + 0.6f * rnd();
      s.c1 = s.c2 = {255, 170, 40};
      break;
    default:  // Double
      s.n = 120; s.speed = 1.1f + 0.3f * rnd(); s.drag = 2.0f; s.grav = 0.45f; s.life = 2.3f + 0.4f * rnd();
      s.c2 = hue_rgb(h1 + 0.45f);
      break;
  }
  if (s.n > kMaxSparks) s.n = kMaxSparks;
  if (s.type == Ring) {
    // Ring in einer zufaelligen Ebene
    float nz = 2 * rnd() - 1, ph = rnd() * 2 * kPi, rr = std::sqrt(std::max(0.0f, 1 - nz * nz));
    float nx = rr * std::cos(ph), ny = rr * std::sin(ph);
    float tx = std::fabs(nz) < 0.9f ? 0.0f : 1.0f, ty = 0.0f, tz = std::fabs(nz) < 0.9f ? 1.0f : 0.0f;
    float ax = ny * tz - nz * ty, ay = nz * tx - nx * tz, az = nx * ty - ny * tx;
    float la = std::sqrt(ax * ax + ay * ay + az * az);
    ax /= la; ay /= la; az /= la;
    float bx = ny * az - nz * ay, by = nz * ax - nx * az, bz = nx * ay - ny * ax;
    for (int i = 0; i < s.n; i++) {
      float a = 2 * kPi * (i + 0.3f * rnd()) / s.n;
      float ca = std::cos(a), sa = std::sin(a);
      s.dir[i][0] = ax * ca + bx * sa; s.dir[i][1] = ay * ca + by * sa; s.dir[i][2] = az * ca + bz * sa;
      s.sp[i] = 0.92f + 0.08f * rnd();
    }
  } else {
    for (int i = 0; i < s.n; i++) {
      float z = 2 * rnd() - 1, ph = rnd() * 2 * kPi, rr = std::sqrt(std::max(0.0f, 1 - z * z));
      s.dir[i][0] = rr * std::cos(ph); s.dir[i][1] = rr * std::sin(ph); s.dir[i][2] = z;
      s.sp[i] = 0.7f + 0.3f * rnd();
    }
  }
}

void Fireworks::update(uint32_t dt_ms) {
  t_ms_ += dt_ms;
  const float dt = dt_ms * 0.001f;
  for (Shot &s : shots_) {
    switch (s.state) {
      case Idle:
        s.wait -= dt;
        if (s.wait <= 0) start_rocket(s);
        break;
      case Rocket:
        s.age += dt;
        if (s.age >= s.dur) start_burst(s);
        break;
      case Burst:
        s.age += dt;
        if (s.age >= s.life) { s.state = Idle; s.wait = 0.3f + 1.6f * rnd(); }
        break;
    }
  }
}

void Fireworks::render(Frame &f) {
  f.clear();
  constexpr float kDt = 0.035f;  // Abstand der Schweifpunkte (s)
  for (const Shot &s : shots_) {
    if (s.state == Idle) continue;
    float q[3];
    int face, u, v;
    if (s.state == Rocket) {
      // Aufstieg mit Abbremsen; der Schweif sind fruehere Zeitpunkte des gleichen Weges
      for (int k = 0; k < 7; k++) {
        float t = s.age - k * 0.03f;
        if (t < 0) break;
        float p = t / s.dur;
        if (p > 1) p = 1;
        float e = 1 - (1 - p) * (1 - p);
        float z = s.z0 + (s.z1 - s.z0) * e;
        world_to_cube(s.hx * s.rho, s.hy * s.rho, z, q);
        if (!project(q, face, u, v)) continue;
        float w = k == 0 ? 1.0f : (1.0f - k / 7.0f) * (1.0f - k / 7.0f) * 0.7f;
        if (k == 0) add_px(f, face, u, v, 255, 235, 170);
        else add_px(f, face, u, v, (int)(255 * w), (int)(130 * w), (int)(30 * w));
      }
      continue;
    }
    // Platzen: Blitz in den ersten 0,12 s
    const float t = s.age;
    float cx = s.hx * s.rho, cy = s.hy * s.rho, cz = s.z1;
    if (t < 0.12f) {
      float w = 1.0f - t / 0.12f;
      world_to_cube(cx, cy, cz, q);
      if (project(q, face, u, v)) {
        for (int dv = -1; dv <= 1; dv++)
          for (int du = -1; du <= 1; du++) {
            int uu = u + du, vv = v + dv;
            if (uu < 0 || uu >= FACE || vv < 0 || vv >= FACE) continue;
            float k = (du == 0 && dv == 0) ? 1.0f : 0.5f;
            int c = (int)(255 * w * k);
            add_px(f, face, uu, vv, c, c, c);
          }
      }
    }
    // Zeitpunkte des Schweifs: Hoehe der Funken (Abbremsen durch Luftwiderstand, Absinken durch Schwerkraft) und Helligkeit/Farbe
    float tau[kTrail], drop[kTrail], bri[kTrail];
    int cr[2][kTrail], cg[2][kTrail], cb[2][kTrail];
    int nt = 0;
    for (int k = 0; k < kTrail; k++) {
      float tk = t - k * kDt;
      if (tk < 0) break;
      float lf = tk / s.life;
      if (lf >= 1) { bri[k] = 0; tau[k] = drop[k] = 0; nt = k + 1; continue; }
      tau[k] = (1.0f - std::exp(-s.drag * tk)) / s.drag * s.speed;
      drop[k] = 0.5f * s.grav * tk * tk;
      float b = lf < 0.45f ? 1.0f : (1.0f - lf) / 0.55f;
      float tail = 1.0f - (float)k / kTrail;
      bri[k] = b * b * tail * tail;
      float white = std::max(0.0f, 1.0f - tk / 0.3f);  // am Anfang weissgluehend
      float warm_g = 1.0f - 0.35f * lf, warm_b = 1.0f - 0.7f * lf;
      for (int c = 0; c < 2; c++) {
        const Rgb &base = c == 0 ? s.c1 : s.c2;
        cr[c][k] = (int)((base.r * (1 - white) + 255 * white) * bri[k]);
        cg[c][k] = (int)((base.g * warm_g * (1 - white) + 255 * white) * bri[k]);
        cb[c][k] = (int)((base.b * warm_b * (1 - white) + 255 * white) * bri[k]);
      }
      nt = k + 1;
    }
    const uint32_t tick = (uint32_t)(t * 25.0f);
    const bool late = t > 0.5f * s.life;
    for (int i = 0; i < s.n; i++) {
      float tw = 1.0f;
      if (late && ((((uint32_t)i * 2654435761u) >> 20) + tick * 13u) % 4u == 0) tw = 0.3f;  // Funkeln gegen Ende
      const float *d = s.dir[i];
      const int cs = (s.type == Double) ? (i & 1) : 0;
      for (int k = 0; k < nt; k++) {
        if (bri[k] <= 0.002f) continue;
        float m = s.sp[i] * tau[k];
        world_to_cube(cx + d[0] * m, cy + d[1] * m, cz + d[2] * m - drop[k], q);
        if (!project(q, face, u, v)) continue;
        add_px(f, face, u, v, (int)(cr[cs][k] * tw), (int)(cg[cs][k] * tw), (int)(cb[cs][k] * tw));
      }
    }
  }
}

}  // namespace cube
