#include "fwprogress.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace cube {

namespace {

constexpr float kPitch = 3.0f, kDotRad = 1.05f;
constexpr int kBarDots = 20;

inline float clamp01(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
inline uint8_t px8(float x) { return (uint8_t)(x < 0 ? 0 : (x > 255 ? 255 : x + 0.5f)); }

// Schrift 5x7, Zeilen von oben nach unten, Bit 4 = linke Spalte
const uint8_t kDigit[10][7] = {
    {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}, {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}, {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F},
    {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E}, {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}, {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E},
    {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}, {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}, {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E},
    {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}};
const uint8_t kPercent[7] = {0x19, 0x19, 0x02, 0x04, 0x08, 0x13, 0x13};
const uint8_t kE[7] = {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F};
const uint8_t kR[7] = {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11};
const uint8_t kO[7] = {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E};
const uint8_t kK[7] = {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11};

const uint8_t *glyph_for(char c) {
  if (c >= '0' && c <= '9') return kDigit[c - '0'];
  switch (c) {
    case '%': return kPercent;
    case 'E': return kE;
    case 'R': return kR;
    case 'O': return kO;
    case 'K': return kK;
    default: return nullptr;
  }
}

struct Rgbf { float r, g, b; };

Rgbf phase_color(fw::Phase p) {
  switch (p) {
    case fw::Phase::Upload: return {32, 192, 255};   // blau
    case fw::Phase::Check: return {232, 237, 243};   // weiss
    case fw::Phase::Build: return {255, 144, 48};    // orange
    case fw::Phase::Swap:
    case fw::Phase::Restart:
    case fw::Phase::Done: return {70, 210, 120};     // gruen
    case fw::Phase::Error: return {255, 80, 90};     // rot
    default: return {176, 80, 255};
  }
}

// Nummer des Schritts fuer die fuenf Punkte (0..4), 5 = alles fertig
int step_index(fw::Phase p) {
  switch (p) {
    case fw::Phase::Upload: return 0;
    case fw::Phase::Check: return 1;
    case fw::Phase::Build: return 2;
    case fw::Phase::Swap: return 3;
    case fw::Phase::Restart: return 4;
    case fw::Phase::Done: return 5;
    default: return -1;
  }
}

}  // namespace

FwProgress::FwProgress(const CubeLayout &layout) { make_panel_maps(layout, pm_); }

void FwProgress::update(uint32_t dt_ms) {
  const float dt = dt_ms * 0.001f;
  t_ += dt;
  const float target = (float)st_.pct;
  // sanft nachlaufen (hoechstens 40 Prozentpunkte je Sekunde), nie rueckwaerts ausser bei neuem Auftrag
  if (target < shown_ - 0.5f) shown_ = target;
  else shown_ = std::min(target, shown_ + 40.0f * dt);
}

void FwProgress::render(Frame &f) {
  uint8_t *out = f.raw();
  (void)out;
  const fw::Phase ph = st_.phase;
  const bool err = ph == fw::Phase::Error, ok = ph == fw::Phase::Done;
  char txt[8];
  if (err) snprintf(txt, sizeof txt, "ERR");
  else if (ok) snprintf(txt, sizeof txt, "OK");
  else snprintf(txt, sizeof txt, "%d%%", (int)std::lround(shown_));
  const int n = (int)strlen(txt);
  const int ncols = n * 6 - 1;
  const Rgbf col = phase_color(ph);
  const float breath = err ? 0.65f + 0.35f * (std::sin(t_ * 6.0f) > 0 ? 1.0f : 0.0f) : 0.88f + 0.12f * std::sin(t_ * 3.0f);
  const float fill = err ? clamp01(st_.pct / 100.0f) : clamp01(shown_ / 100.0f);
  const int step = step_index(ph);
  const float kTextY = -7.0f, kBarY = 11.0f, kStepY = 20.0f;

  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const float ox = ff_.ox[fc], ax = ff_.ax[fc], bx = ff_.bx[fc], oy = ff_.oy[fc], ay = ff_.ay[fc], by = ff_.by[fc];
    SKIN_FACE_LOOP(m, {
      const float X = ox + ax * u + bx * v, Y = oy + ay * u + by * v;
      float r = 0, g = 0, b = 0;
      // Zahl
      {
        const float gx = X / kPitch + ncols * 0.5f, gy = (Y - kTextY) / kPitch + 3.5f;
        if (gx >= 0 && gy >= 0 && gx < (float)ncols && gy < 7.0f) {
          const int cx = (int)gx, cy = (int)gy, gi = cx / 6, ci = cx % 6;
          const uint8_t *gl = ci < 5 && gi < n ? glyph_for(txt[gi]) : nullptr;
          if (gl && ((gl[cy] >> (4 - ci)) & 1)) {
            const float dx = (gx - cx - 0.5f) * kPitch, dy = (gy - cy - 0.5f) * kPitch;
            const float cover = clamp01(kDotRad - std::sqrt(dx * dx + dy * dy) + 0.5f) * breath;
            r = col.r * cover; g = col.g * cover; b = col.b * cover;
          }
        }
      }
      // Balken: 20 Punkte in einer Reihe
      {
        const float gx = X / kPitch + kBarDots * 0.5f, gy = (Y - kBarY) / kPitch + 0.5f;
        if (gx >= 0 && gy >= 0 && gx < (float)kBarDots && gy < 1.0f) {
          const int cx = (int)gx;
          const float dx = (gx - cx - 0.5f) * kPitch, dy = (gy - 0.5f) * kPitch;
          const float cover = clamp01(kDotRad - std::sqrt(dx * dx + dy * dy) + 0.5f);
          const float seg = fill * kBarDots - cx;   // >=1 voll, 0..1 teilweise
          float lv = clamp01(seg);
          if (lv > 0 && !err && !ok) lv *= 0.8f + 0.2f * std::sin(t_ * 5.0f - cx * 0.6f);  // Lichtwelle im Balken
          r = (30 * (1 - lv) + col.r * lv) * cover;
          g = (36 * (1 - lv) + col.g * lv) * cover;
          b = (48 * (1 - lv) + col.b * lv) * cover;
        }
      }
      // fuenf Schrittpunkte
      {
        const float gx = X / (kPitch * 2.0f) + 2.5f, gy = (Y - kStepY) / (kPitch * 2.0f) + 0.5f;
        if (gx >= 0 && gy >= 0 && gx < 5.0f && gy < 1.0f) {
          const int cx = (int)gx;
          const float dx = (gx - cx - 0.5f) * kPitch * 2.0f, dy = (gy - 0.5f) * kPitch * 2.0f;
          const float cover = clamp01(1.3f - std::sqrt(dx * dx + dy * dy) + 0.5f);
          float lv = 0.0f;
          if (err) lv = 0.0f;
          else if (cx < step) lv = 1.0f;
          else if (cx == step) lv = 0.55f + 0.45f * std::sin(t_ * 6.0f);
          r = (30 * (1 - lv) + col.r * lv) * cover;
          g = (36 * (1 - lv) + col.g * lv) * cover;
          b = (48 * (1 - lv) + col.b * lv) * cover;
        }
      }
      p[0] = px8(r); p[1] = px8(g); p[2] = px8(b);
    });
  }
}

}  // namespace cube
