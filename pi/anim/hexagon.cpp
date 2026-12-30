#include "hexagon.h"

#include <algorithm>
#include <cmath>

#include "skin.h"

namespace cube {

namespace {

constexpr float kSqrt3 = 1.7320508f;

inline uint32_t hash3(int a, int b, uint32_t c) {
  uint32_t h = (uint32_t)a * 73856093u ^ (uint32_t)b * 19349663u ^ c * 83492791u;
  h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
  return h;
}
inline float unit(uint32_t h) { return (h & 0xffff) / 65535.0f; }
inline float clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

void hsv(float h, float s, float v, int &r, int &g, int &b) {
  h = h - std::floor(h);
  const float k = h * 6.0f;
  const int i = (int)k;
  const float f = k - i, p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
  float R, G, B;
  switch (i % 6) {
    case 0: R = v; G = t; B = p; break;
    case 1: R = q; G = v; B = p; break;
    case 2: R = p; G = v; B = t; break;
    case 3: R = p; G = q; B = v; break;
    case 4: R = t; G = p; B = v; break;
    default: R = v; G = p; B = q; break;
  }
  r = (int)(clamp01(R) * 255.0f); g = (int)(clamp01(G) * 255.0f); b = (int)(clamp01(B) * 255.0f);
}

// Farbbereiche: Grundton und Spanne
const float kPal[Hexagon::kPalettes][2] = {{0.00f, 1.00f},    // Regenbogen
                                          {0.45f, 0.20f},    // Eis: Tuerkis bis Blau
                                          {0.00f, 0.12f},    // Glut: Rot bis Orange
                                          {0.76f, 0.18f},    // Violett bis Magenta
                                          {0.28f, 0.22f}};   // Gruen bis Gelbgruen

}  // namespace

Hexagon::Hexagon(const CubeLayout &layout, uint32_t seed) : seed_(seed) {
  make_panel_maps(layout, pm_);   // Start immer im Regenbogen; Zufallsmodus (reshuffle) waehlt andere Farbbereiche
}

void Hexagon::cell_of(float x, float y, int &q, int &r, float &cx, float &cy) {
  const float qf = (kSqrt3 / 3.0f * x - y / 3.0f) / kR, rf = (2.0f / 3.0f * y) / kR;
  const float xf = qf, zf = rf, yf = -xf - zf;
  float rx = std::round(xf), ry = std::round(yf), rz = std::round(zf);
  const float dx = std::fabs(rx - xf), dy = std::fabs(ry - yf), dz = std::fabs(rz - zf);
  if (dx > dy && dx > dz) rx = -ry - rz;
  else if (dy > dz) ry = -rx - rz;
  else rz = -rx - ry;
  q = (int)rx; r = (int)rz;
  cx = kR * (kSqrt3 * q + kSqrt3 * 0.5f * r);
  cy = kR * 1.5f * r;
}

float Hexagon::edge_dist(float px, float py) {
  const float a = std::fabs(px), b = std::fabs(0.5f * px + 0.8660254f * py), c = std::fabs(-0.5f * px + 0.8660254f * py);
  return kR * 0.8660254f - std::max(a, std::max(b, c));
}

void Hexagon::render(Frame &f) {
  uint8_t *out = f.raw();
  const float t = t_;
  const float span = kPal[pal_][1], base = kPal[pal_][0];
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const float ox = ff_.ox[fc], ax = ff_.ax[fc], bx = ff_.bx[fc], oy = ff_.oy[fc], ay = ff_.ay[fc], by = ff_.by[fc];
    const float fphase = fc * 0.9f;
    SKIN_FACE_LOOP(m, {
      const float X = ox + ax * u + bx * v, Y = oy + ay * u + by * v;
      int q, rr;
      float cx, cy;
      cell_of(X, Y, q, rr, cx, cy);
      const float edge = edge_dist(X - cx, Y - cy);
      const float rc = std::sqrt(cx * cx + cy * cy);
      // Wellen: Ringe von der Mitte und eine schraege Welle
      const float w1 = 0.5f + 0.5f * std::sin(rc * 0.17f - t * 2.1f + fphase);
      const float w2 = 0.5f + 0.5f * std::sin((cx * 0.6f + cy * 0.8f) * 0.085f + t * 0.8f);
      const float val = w1 * 0.65f + w2 * 0.35f;
      // Aufblitzen: etwa jede zwanzigste Wabe pro Sekunde
      const uint32_t h = hash3(q, rr, (uint32_t)(seed_ * 7u + fc));
      const float cyc = t * 0.9f + unit(h) * 7.0f;
      const uint32_t n = (uint32_t)std::floor(cyc);
      const float fr = cyc - std::floor(cyc);
      const float spark = unit(hash3(q + 11, rr + 5, n + (uint32_t)fc * 977u)) < 0.07f ? (1.0f - fr) * (1.0f - fr) : 0.0f;
      float bright, sat;
      float hue = base + span * (0.5f + 0.5f * std::sin(rc * 0.05f - t * 0.45f + unit(h) * 1.2f));
      if (edge < 1.0f) {                      // Rand: helle Linie
        bright = 0.30f + 0.70f * val + spark * 0.6f;
        sat = 0.75f;
        hue += 0.06f;
      } else {                                // Innenflaeche: innen dunkler, zum Rand heller
        const float rim = clamp01(1.0f - (edge - 1.0f) / 3.4f);
        bright = (0.05f + 0.55f * val * val + spark) * (0.45f + 0.55f * rim);
        sat = 0.95f;
      }
      int r, g, b;
      hsv(hue, sat, clamp01(bright), r, g, b);
      p[0] = (uint8_t)r; p[1] = (uint8_t)g; p[2] = (uint8_t)b;
    });
  }
}

}  // namespace cube
