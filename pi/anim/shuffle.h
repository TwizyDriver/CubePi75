// Zufallsmodus: spielt nacheinander zufaellig gewaehlte Animationen aus einer Liste, jeweils 30-60 s, blendet ueber Schwarz
// ueber und wuerfelt bei jedem Wechsel Palette/Parameter der naechsten neu (Animation::reshuffle). Reines C++17.
#pragma once
#include <cstdint>

#include "anim.h"

namespace cube {

class Shuffle : public Animation {
 public:
  static constexpr int kMax = 48;
  explicit Shuffle(uint32_t seed = 1);
  const char *name() const override { return "Zufall"; }
  const char *status() const override { return cur_ ? cur_->name() : nullptr; }
  void add(Animation *a);  // nur Animationen, die ohne besondere Eingaben (Ton, Energie, Uhr ...) gut aussehen
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  void set_inputs(const Inputs &in) override { if (cur_) cur_->set_inputs(in); }
  Animation *current() const { return cur_; }
  int count() const { return n_; }
  int switches() const { return switches_; }
  void set_hold(float min_s, float max_s) { hold_min_ = min_s; hold_max_ = max_s; }

 private:
  void pick();
  uint32_t rbits() { rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5; return rng_; }
  Animation *list_[kMax];
  int n_ = 0;
  Animation *cur_ = nullptr;
  int recent_[4] = {-1, -1, -1, -1}, cur_idx_ = -1;
  uint32_t rng_;
  float t_ = 0, hold_ = 40.0f, fade_ = 0;  // fade_: 0 = voll sichtbar, >0 Ausblenden, <0 Einblenden
  float hold_min_ = 30.0f, hold_max_ = 60.0f;
  int switches_ = 0;
  bool fading_out_ = false;
};

}  // namespace cube
