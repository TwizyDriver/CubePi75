#include "shuffle.h"

namespace cube {

namespace {
constexpr float kFade = 0.7f;  // Sekunden je Aus-/Einblenden
}

Shuffle::Shuffle(uint32_t seed) : rng_(seed * 2654435761U + 9191U) {
  if (!rng_) rng_ = 1;
}

void Shuffle::add(Animation *a) {
  if (a && n_ < kMax) list_[n_++] = a;
}

void Shuffle::pick() {
  if (n_ == 0) return;
  int idx = 0;
  for (int tries = 0; tries < 20; tries++) {
    idx = (int)(rbits() % (uint32_t)n_);
    bool recent = false;
    for (int r : recent_) recent = recent || r == idx;
    if (!recent || n_ <= 4) break;
  }
  for (int i = 3; i > 0; i--) recent_[i] = recent_[i - 1];
  recent_[0] = idx;
  cur_idx_ = idx;
  cur_ = list_[idx];
  cur_->reshuffle(rbits());
  hold_ = hold_min_ + (hold_max_ - hold_min_) * ((rbits() & 0xFFFF) / 65536.0f);
  t_ = 0;
  switches_++;
}

void Shuffle::update(uint32_t dt_ms) {
  if (n_ == 0) return;
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  if (!cur_) { pick(); fade_ = -kFade; }
  t_ += dt;
  if (fading_out_) {
    fade_ += dt;
    if (fade_ >= kFade) { fading_out_ = false; pick(); fade_ = -kFade; }
  } else if (fade_ < 0) {
    fade_ += dt;
    if (fade_ > 0) fade_ = 0;
  } else if (t_ >= hold_) {
    fading_out_ = true;
    fade_ = 0;
  }
  if (cur_) cur_->update(dt_ms);
}

void Shuffle::render(Frame &f) {
  if (!cur_) return;
  cur_->render(f);
  float k = 1.0f;
  if (fading_out_) k = 1.0f - fade_ / kFade;
  else if (fade_ < 0) k = 1.0f + fade_ / kFade;
  if (k < 0.999f) {
    if (k < 0) k = 0;
    int m = (int)(k * 256.0f);
    uint8_t *d = f.raw();
    for (int i = 0; i < W * H * 3; i++) d[i] = (uint8_t)(d[i] * m >> 8);
  }
}

}  // namespace cube
