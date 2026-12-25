#include "walk.h"

#include "life.h"

namespace cube {


// h in der Flaechenebene (Flaeche face) zur Richtung want drehen, hoechstens max_turn Bogenmass
void steer_heading(float h[3], int face, const float want[3], float max_turn) {
  float d[3];
  SkinGeo::tangent(want, face, d);
  float l2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
  if (l2 < 1e-10f) return;
  float inv = 1.0f / std::sqrt(l2);
  for (int i = 0; i < 3; i++) d[i] *= inv;
  const int n = face % 3;
  const float sn = SkinGeo::sign(face);
  float cr[3] = {h[1] * d[2] - h[2] * d[1], h[2] * d[0] - h[0] * d[2], h[0] * d[1] - h[1] * d[0]};
  float s = sn * cr[n];
  float c = SkinGeo::dot(h, d);
  float phi = clampf(std::atan2(s, c), -max_turn, max_turn);
  float out[3];
  SkinGeo::rotate(h, face, std::cos(phi), std::sin(phi), out);
  SkinGeo::normalize(out);
  for (int i = 0; i < 3; i++) h[i] = out[i];
}

// Laeufer ein Stueck weiter, Kanten beachten; danach liegt p auf der Flaechenebene und h in ihr (Betrag bleibt)
void move_on_skin(const SkinGeo &sk, float p[3], float h[3], int &face, float dist) {
  for (int i = 0; i < 3; i++) p[i] += h[i] * dist;
  sk.settle(p, h, face);
  int n = face % 3;
  p[n] = SkinGeo::sign(face);
  h[n] = 0;
}

void random_heading(uint32_t &rng, int face, float h[3]) {
  auto r = [&]() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (rng & 0xFFFFFF) / 16777216.0f - 0.5f; };
  h[0] = r(); h[1] = r(); h[2] = r();
  h[face % 3] = 0;
  float l2 = h[0] * h[0] + h[1] * h[1] + h[2] * h[2];
  if (l2 < 1e-6f) { h[(face + 1) % 3] = 1.0f; l2 = 1.0f; }
  float inv = 1.0f / std::sqrt(l2);
  for (int i = 0; i < 3; i++) h[i] *= inv;
}


void InputAnimation::update_up() {
  const float *d = in_.down;
  float l2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
  if (l2 > 0.04f) {
    float inv = 1.0f / std::sqrt(l2);
    for (int i = 0; i < 3; i++) up_[i] = -d[i] * inv;
  }
}

HeightMap::HeightMap() {
  SkinGeo sk;
  const float inv = 1.0f / 1.7320508f;
  for (int f = 0; f < 6; f++) {
    const SkinGeo::Face &g = sk.g[f];
    float c = ((g.p0[0] + g.p0[1] + g.p0[2]) * inv + 1.7320508f) / 3.4641016f * 1024.0f;
    float du = (g.ru[0] + g.ru[1] + g.ru[2]) * inv / 3.4641016f * 1024.0f;
    float dv = (g.rv[0] + g.rv[1] + g.rv[2]) * inv / 3.4641016f * 1024.0f;
    h0[f] = (int)std::lround(c * 64.0f);
    hu[f] = (int)std::lround(du * 64.0f);
    hv[f] = (int)std::lround(dv * 64.0f);
  }
}

AzimuthMap::AzimuthMap() {
  ang_ = (uint8_t *)life_alloc(SkinGeo::CELLS, false);
  if (!ang_) return;
  SkinGeo sk;
  const float e1[3] = {0.70710678f, -0.70710678f, 0.0f}, e2[3] = {0.40824829f, 0.40824829f, -0.81649658f};
  for (int c = 0; c < SkinGeo::CELLS; c++) {
    float p[3];
    sk.cell_pos(c, p);
    float a = std::atan2(SkinGeo::dot(p, e2), SkinGeo::dot(p, e1));  // -pi..pi
    int v = (int)std::lround((a + 3.14159265f) * (256.0f / 6.28318531f));
    ang_[c] = (uint8_t)(v & 255);
  }
}

AzimuthMap::~AzimuthMap() { life_free(ang_); }

}  // namespace cube
