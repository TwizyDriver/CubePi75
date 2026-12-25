// Simulierter Lagesensor, solange der echte IMU fehlt: Die Schwerkraftrichtung wandert langsam, ab und zu kippt der Wuerfel
// deutlich (Rollen auf eine andere Flaeche) und manchmal wird er kurz geschuettelt. Reines C++17, deterministisch je Startwert.
#pragma once
#include <cstdint>

namespace cube {

class MotionSim {
 public:
  explicit MotionSim(uint32_t seed = 1);
  void step(float dt_s);
  const float *down() const { return a_; }  // Beschleunigung in g (Richtung nach unten), Laenge 1 in Ruhe
  float shake() const { return shake_; }    // 0..1

 private:
  float rnd();  // 0..1
  uint32_t rng_;
  float d_[3];  // Richtung nach unten (Einheitsvektor)
  float w_[3];  // Winkelgeschwindigkeit (rad/s)
  float a_[3];
  float t_ = 0, tip_in_, shake_in_, shake_left_ = 0, shake_ = 0;
};

}  // namespace cube
