// Gemeinsame Bausteine fuer Animationen auf der Wuerfelhaut, die Eingaben (Schwerkraft, Ton, Uhrzeit ...) nutzen.
// Reines C++17, ohne Hardware.
#pragma once
#include <cmath>
#include <cstdint>

#include "anim.h"
#include "effects.h"
#include "skin.h"

namespace cube {

inline float clampf(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
inline uint8_t to8(float x) { return x <= 0 ? 0 : (x >= 255 ? 255 : (uint8_t)x); }
inline uint8_t clamp8i(int v) { return v < 0 ? 0 : (v > 255 ? 255 : (uint8_t)v); }
inline uint32_t hash32(uint32_t x) {
  x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
  return x;
}

// Richtung h (3D, in der Flaechenebene von face) zur Richtung want drehen, hoechstens max_turn Bogenmass
void steer_heading(float h[3], int face, const float want[3], float max_turn);
// Laeufer ein Stueck weiter (Kanten beachten); danach liegt p auf der Flaechenebene und h in ihr
void move_on_skin(const SkinGeo &sk, float p[3], float h[3], int &face, float dist);
// Zufallsrichtung in der Flaechenebene; rng ist ein xorshift-Zustand
void random_heading(uint32_t &rng, int face, float h[3]);

// Basis fuer Animationen mit Eingaben (Schwerkraft, Schuetteln, ...)
class InputAnimation : public Animation {
 public:
  void set_inputs(const Inputs &in) override { in_ = in; }
  Inputs in_;

 protected:
  // Richtung nach oben (Einheitsvektor) aus der Beschleunigung; bei fast Schwerelosigkeit bleibt die letzte Richtung
  void update_up();
  float up_[3] = {0.57735027f, 0.57735027f, 0.57735027f};
  uint32_t rng_ = 1;
  uint32_t rbits() { rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5; return rng_; }
  float rnd() { return (rbits() & 0xFFFFFF) / 16777216.0f; }
};

// Hoehe (0 = untere Ecke, 1 = obere Ecke der Diagonale (1,1,1)) je Pixel als Fixpunkt (0..1024, 6 Bit Nachkomma):
// h(u,v) = h0[f] + hu[f]*u + hv[f]*v
struct HeightMap {
  int h0[6], hu[6], hv[6];
  HeightMap();
};

// Winkel um die Diagonale (1,1,1), 0..255 je Zelle (Tabelle im PSRAM, 24 KB). Bezug: e1 = (1,-1,0)/sqrt2, e2 = (1,1,-2)/sqrt6.
class AzimuthMap {
 public:
  AzimuthMap();
  ~AzimuthMap();
  AzimuthMap(const AzimuthMap &) = delete;
  AzimuthMap &operator=(const AzimuthMap &) = delete;
  const uint8_t *face(int f) const { return ang_ + (f << 12); }
  uint8_t at(int cell) const { return ang_ ? ang_[cell] : 0; }
  bool ok() const { return ang_ != nullptr; }

 private:
  uint8_t *ang_ = nullptr;
};

// Pixelschleife ueber eine Flaeche (siehe skin.h SKIN_FACE_LOOP), gleiche Parameter
}  // namespace cube
