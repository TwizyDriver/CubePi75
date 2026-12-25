#include "motion_sim.h"

#include <cmath>

namespace cube {

MotionSim::MotionSim(uint32_t seed) : rng_(seed * 2654435761U + 12345U) {
  if (rng_ == 0) rng_ = 1;
  d_[0] = d_[1] = d_[2] = -0.57735027f;
  w_[0] = w_[1] = w_[2] = 0;
  tip_in_ = 6.0f + rnd() * 8.0f;
  shake_in_ = 14.0f + rnd() * 10.0f;
  for (int i = 0; i < 3; i++) a_[i] = d_[i];
}

float MotionSim::rnd() {
  rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
  return (rng_ & 0xFFFFFF) / 16777216.0f;
}

void MotionSim::step(float dt) {
  if (dt <= 0) return;
  if (dt > 0.2f) dt = 0.2f;
  t_ += dt;
  // Winkelgeschwindigkeit: gedaempftes Zufallsrauschen (Ornstein-Uhlenbeck), Betrag meist um 0,5 rad/s
  const float k = std::sqrt(dt);
  for (int i = 0; i < 3; i++) w_[i] += -0.9f * w_[i] * dt + 0.9f * (rnd() - 0.5f) * 2.0f * k;
  // Kippen: kurzer kraeftiger Schubs, der Wuerfel rollt auf eine andere Seite
  tip_in_ -= dt;
  if (tip_in_ <= 0) {
    tip_in_ = 7.0f + rnd() * 10.0f;
    float ax[3] = {rnd() - 0.5f, rnd() - 0.5f, rnd() - 0.5f};
    float l = std::sqrt(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]) + 1e-6f;
    for (int i = 0; i < 3; i++) w_[i] += ax[i] / l * 2.2f;
  }
  // d um w drehen: d += (w x d) dt, wieder normieren
  float cr[3] = {w_[1] * d_[2] - w_[2] * d_[1], w_[2] * d_[0] - w_[0] * d_[2], w_[0] * d_[1] - w_[1] * d_[0]};
  float l2 = 0;
  for (int i = 0; i < 3; i++) { d_[i] += cr[i] * dt; l2 += d_[i] * d_[i]; }
  float inv = 1.0f / std::sqrt(l2);
  for (int i = 0; i < 3; i++) d_[i] *= inv;
  // Schuetteln
  shake_ = 0;
  float mag = 1.0f;
  shake_in_ -= dt;
  if (shake_in_ <= 0) { shake_in_ = 14.0f + rnd() * 12.0f; shake_left_ = 0.8f; }
  if (shake_left_ > 0) {
    shake_left_ -= dt;
    float env = shake_left_ > 0.1f ? 1.0f : (shake_left_ > 0 ? shake_left_ * 10.0f : 0.0f);
    mag += 1.3f * env * std::sin(45.0f * t_);
    shake_ = env;
  }
  for (int i = 0; i < 3; i++) a_[i] = d_[i] * mag + (rnd() - 0.5f) * 0.01f;
}

}  // namespace cube
