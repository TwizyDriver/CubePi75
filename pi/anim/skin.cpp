#include "skin.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "life.h"

namespace cube {

SkinGeo::SkinGeo() {
  CubeGeom geom;
  for (int f = 0; f < 6; f++) {
    double a[3], b[3], c[3];
    geom.pixel_pos(f, 0, 0, a);
    geom.pixel_pos(f, 1, 0, b);
    geom.pixel_pos(f, 0, 1, c);
    for (int i = 0; i < 3; i++) {
      g[f].p0[i] = (float)a[i];
      g[f].ru[i] = (float)(b[i] - a[i]);
      g[f].rv[i] = (float)(c[i] - a[i]);
    }
    for (int e = 0; e < 4; e++)
      for (int p = 0; p < FACE; p++) edge[f][e][p] = (uint16_t)geom.edge_neighbor(f, e, p);
  }
}

void SkinGeo::settle(float p[3], float h[3], int &face) const {
  for (int it = 0; it < 2; it++) {
    int n = face % 3;
    float sn = face < 3 ? 1.0f : -1.0f;
    bool moved = false;
    for (int a = 0; a < 3; a++) {
      if (a == n) continue;
      if (p[a] > 1.0f || p[a] < -1.0f) {
        float s = p[a] > 0 ? 1.0f : -1.0f;
        float dl = std::fabs(p[a]) - 1.0f;
        float ho = std::fabs(h[a]);  // Anteil der Bewegung ueber die Kante, danach laeuft er auf der neuen Flaeche von der Kante weg
        p[a] = s;
        p[n] = sn * (1.0f - dl);
        h[a] = 0;
        h[n] = -sn * ho;
        face = a + (s > 0 ? 0 : 3);
        moved = true;
        break;
      }
    }
    if (!moved) break;
  }
}

int SkinGeo::cell_of(const float p[3], int face) const {
  const Face &f = g[face];
  float dx = p[0] - f.p0[0], dy = p[1] - f.p0[1], dz = p[2] - f.p0[2];
  const float inv = 1.0f / (kPitch * kPitch);
  float fu = (dx * f.ru[0] + dy * f.ru[1] + dz * f.ru[2]) * inv;
  float fv = (dx * f.rv[0] + dy * f.rv[1] + dz * f.rv[2]) * inv;
  int u = (int)(fu + 64.5f) - 64, v = (int)(fv + 64.5f) - 64;
  u = u < 0 ? 0 : (u > FACE - 1 ? FACE - 1 : u);
  v = v < 0 ? 0 : (v > FACE - 1 ? FACE - 1 : v);
  return (face << 12) | (v << 6) | u;
}

void SkinGeo::cell_pos(int cell, float out[3]) const {
  int f = cell >> 12, v = (cell >> 6) & 63, u = cell & 63;
  for (int i = 0; i < 3; i++) out[i] = g[f].p0[i] + u * g[f].ru[i] + v * g[f].rv[i];
}

void SkinGeo::neighbors4(int cell, int out[4]) const {
  int f = cell >> 12, v = (cell >> 6) & 63, u = cell & 63;
  out[0] = u > 0 ? cell - 1 : edge[f][2][v];
  out[1] = u < FACE - 1 ? cell + 1 : edge[f][0][v];
  out[2] = v > 0 ? cell - FACE : edge[f][3][u];
  out[3] = v < FACE - 1 ? cell + FACE : edge[f][1][u];
}

void SkinGeo::place(int face, float u, float v, float p[3]) const {
  for (int i = 0; i < 3; i++) p[i] = g[face].p0[i] + u * g[face].ru[i] + v * g[face].rv[i];
}

void SkinGeo::tangent(const float v[3], int face, float out[3]) {
  int n = face % 3;
  for (int i = 0; i < 3; i++) out[i] = v[i];
  out[n] = 0;
}

void SkinGeo::rotate(const float h[3], int face, float c, float s, float out[3]) {
  int n = face % 3;
  float sn = face < 3 ? 1.0f : -1.0f;
  float cr[3];
  if (n == 0) { cr[0] = 0; cr[1] = -h[2]; cr[2] = h[1]; }
  else if (n == 1) { cr[0] = h[2]; cr[1] = 0; cr[2] = -h[0]; }
  else { cr[0] = -h[1]; cr[1] = h[0]; cr[2] = 0; }
  for (int k = 0; k < 3; k++) out[k] = h[k] * c + sn * cr[k] * s;
}

void SkinGeo::normalize(float v[3]) {
  float l2 = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
  if (l2 < 1e-12f) return;
  float inv = 1.0f / std::sqrt(l2);
  for (int i = 0; i < 3; i++) v[i] *= inv;
}

void TrailField::decay(float factor) {
  if (!inten) return;
  uint32_t k = (uint32_t)(std::max(0.0f, std::min(1.0f, factor)) * 256.0f);
  for (int i = 0; i < SkinGeo::CELLS; i++) inten[i] = (uint8_t)((inten[i] * k) >> 8);
}

void TrailField::clear() {
  if (inten) std::memset(inten, 0, SkinGeo::CELLS);
}

void TrailField::deposit(int cell, int value, uint8_t h) {
  if (value > 255) value = 255;
  if (value >= inten[cell]) { inten[cell] = (uint8_t)value; hue[cell] = h; }
}

void build_palette(uint8_t pal[256][3], const ColorStop *s, int n, bool cyclic) {
  for (int i = 0; i < 256; i++) {
    int a = 0;
    while (a + 1 < n && s[a + 1].idx <= i) a++;
    ColorStop lo = s[a], hi = (a + 1 < n) ? s[a + 1] : (cyclic ? ColorStop{256, s[0].r, s[0].g, s[0].b} : s[a]);
    float f = hi.idx > lo.idx ? (float)(i - lo.idx) / (float)(hi.idx - lo.idx) : 0.0f;
    pal[i][0] = (uint8_t)(lo.r + (hi.r - lo.r) * f + 0.5f);
    pal[i][1] = (uint8_t)(lo.g + (hi.g - lo.g) * f + 0.5f);
    pal[i][2] = (uint8_t)(lo.b + (hi.b - lo.b) * f + 0.5f);
  }
}

Up2x::Up2x() {
  for (int u = 0; u < FACE; u++) {
    int k = u >> 1;
    int a = (u & 1) ? k : k - 1, b = (u & 1) ? k + 1 : k;
    i0[u] = (uint8_t)std::max(0, std::min(31, a));
    i1[u] = (uint8_t)std::max(0, std::min(31, b));
    w1[u] = (u & 1) ? 1 : 3;
  }
}
const Up2x &up2x() { static const Up2x t; return t; }

HuePalette::HuePalette() {
  for (int i = 0; i < 256; i++) {
    float h = i / 256.0f * 6.0f;
    int k = (int)h;
    float f = h - k;
    float q = 1.0f - f, t = f;
    float r, gc, b;
    switch (k % 6) {
      case 0: r = 1; gc = t; b = 0; break;
      case 1: r = q; gc = 1; b = 0; break;
      case 2: r = 0; gc = 1; b = t; break;
      case 3: r = 0; gc = q; b = 1; break;
      case 4: r = t; gc = 0; b = 1; break;
      default: r = 1; gc = 0; b = q; break;
    }
    c[i][0] = (uint8_t)(r * 255.0f + 0.5f);
    c[i][1] = (uint8_t)(gc * 255.0f + 0.5f);
    c[i][2] = (uint8_t)(b * 255.0f + 0.5f);
  }
}

}  // namespace cube
