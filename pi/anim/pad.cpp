#include "pad.h"

#include <cmath>

#include "art.h"
#include "clockviz.h"
#include "skin.h"

namespace cube {

namespace {
constexpr uint16_t kEvKey = 1, kEvAbs = 3;
constexpr uint16_t kAbsX = 0x00, kAbsY = 0x01, kAbsHat0X = 0x10, kAbsHat0Y = 0x11;
constexpr uint16_t kBtnSouth = 0x130, kBtnEast = 0x131, kBtnNorth = 0x133, kBtnWest = 0x134, kBtnTl = 0x136, kBtnTr = 0x137, kBtnTl2 = 0x138, kBtnTr2 = 0x139,
                   kBtnSelect = 0x13a, kBtnStart = 0x13b, kDpadUp = 0x220, kDpadDown = 0x221, kDpadLeft = 0x222, kDpadRight = 0x223;

uint32_t button_bit(uint16_t code) {
  switch (code) {
    case kBtnSouth: return kPadSouth;
    case kBtnEast: return kPadEast;
    case kBtnNorth: return kPadNorth;
    case kBtnWest: return kPadWest;
    case kBtnTl: case kBtnTl2: return kPadL;
    case kBtnTr: case kBtnTr2: return kPadR;
    case kBtnStart: return kPadStart;
    case kBtnSelect: return kPadSelect;
    default: return 0;
  }
}
}  // namespace

void PadState::set_abs_range(int code, int mn, int mx) {
  if (code != kAbsX && code != kAbsY) return;
  if (mx <= mn) return;
  mn_[code] = mn;
  mx_[code] = mx;
}

void PadState::feed(uint16_t type, uint16_t code, int32_t value) {
  if (type == kEvKey) {
    const uint32_t b = button_bit(code);
    if (b) {
      if (value) { if (!(buttons_ & b)) press_ |= b; buttons_ |= b; last_code_ = code; }
      else buttons_ &= ~b;
    } else if (code == kDpadUp) { dp_u_ = value != 0; if (value) last_code_ = code; }
    else if (code == kDpadDown) { dp_d_ = value != 0; if (value) last_code_ = code; }
    else if (code == kDpadLeft) { dp_l_ = value != 0; if (value) last_code_ = code; }
    else if (code == kDpadRight) { dp_r_ = value != 0; if (value) last_code_ = code; }
    else if (value && code >= 0x100) last_code_ = code;   // unbekannte Taste: nur merken (Fehlersuche)
  } else if (type == kEvAbs) {
    if (code == kAbsHat0X) hat_x_ = value < 0 ? -1 : (value > 0 ? 1 : 0);
    else if (code == kAbsHat0Y) hat_y_ = value < 0 ? -1 : (value > 0 ? 1 : 0);
    else if (code == kAbsX || code == kAbsY) {
      const double mid = 0.5 * (mn_[code] + mx_[code]), half = 0.5 * (mx_[code] - mn_[code]);
      const double n = (value - mid) / half;
      const int s = n < -0.5 ? -1 : (n > 0.5 ? 1 : 0);
      if (code == kAbsX) st_x_ = s; else st_y_ = s;
    }
  }
  recompute();
}

void PadState::recompute() {
  // Steuerkreuz hat Vorrang vor dem Stick
  int x = hat_x_ ? hat_x_ : (dp_r_ - dp_l_);
  int y = hat_y_ ? hat_y_ : (dp_d_ - dp_u_);
  if (!x) x = st_x_;
  if (!y) y = st_y_;
  if (x && !px_) x_seq_ = ++seq_;
  if (y && !py_) y_seq_ = ++seq_;
  px_ = x;
  py_ = y;
  rx_ = x;   // dx(), dy(): auch schraeg (zwei Richtungen zugleich)
  ry_ = y;
  // Richtungstasten in der Maske (Flanken): nur EINE Richtung, bei Diagonale die zuletzt hinzugekommene Achse
  if (x && y) { if (x_seq_ > y_seq_) y = 0; else x = 0; }
  uint32_t d = 0;
  if (x < 0) d = kPadLeft; else if (x > 0) d = kPadRight; else if (y < 0) d = kPadUp; else if (y > 0) d = kPadDown;
  const uint32_t before = held_ & kPadDirs;
  if (d && d != before) press_ |= d;
  held_ = buttons_ | d;
}

int PadState::dx() const { return rx_; }
int PadState::dy() const { return ry_; }

bool pad_heading(int face, int dx, int dy, float out[3]) {
  if ((dx == 0 && dy == 0) || face < 0 || face > 5) return false;
  static const TextFrame tf;
  static FaceVec fv[6];
  static bool init = false;
  if (!init) { face_vectors(fv); init = true; }
  // (X, Y) = M * (u, v) mit M = [ax bx; ay by]  ->  (du, dv) = M^-1 * (dX, dY)
  const float a = tf.ax[face], b = tf.bx[face], c = tf.ay[face], d = tf.by[face];
  const float det = a * d - b * c;
  if (std::fabs(det) < 1e-6f) return false;
  const float du = (d * (float)dx - b * (float)dy) / det;
  const float dv = (-c * (float)dx + a * (float)dy) / det;
  float v[3];
  for (int k = 0; k < 3; k++) v[k] = fv[face].ru[k] * du + fv[face].rv[k] * dv;
  const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
  if (l < 1e-6f) return false;
  for (int k = 0; k < 3; k++) out[k] = v[k] / l;
  return true;
}

bool pad_grid_dir(int face, int dx, int dy, const float h[3], float out[3]) {
  float w[3];
  if (!pad_heading(face, dx, dy, w)) return false;
  float cand[3][3];
  for (int k = 0; k < 3; k++) cand[0][k] = h[k];
  SkinGeo::rotate(h, face, 0.0f, -1.0f, cand[1]);
  SkinGeo::rotate(h, face, 0.0f, 1.0f, cand[2]);
  int best = -1;
  float bd = -2;
  for (int i = 0; i < 3; i++) {
    for (int k = 0; k < 3; k++) cand[i][k] = std::round(cand[i][k]);
    const float d = SkinGeo::dot(w, cand[i]) + (i == 0 ? 0.05f : 0.0f);   // bei Gleichstand geradeaus
    if (d > bd) { bd = d; best = i; }
  }
  if (bd < 0.3f) return false;
  for (int k = 0; k < 3; k++) out[k] = cand[best][k];
  return true;
}

}  // namespace cube
