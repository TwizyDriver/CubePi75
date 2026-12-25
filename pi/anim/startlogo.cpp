#include "startlogo.h"

#include <algorithm>
#include <cmath>

#include "startlogo_data.h"

namespace cube {

namespace {

constexpr float kSq3 = 0.8660254f;
constexpr float kHexS = 27.0f;      // Kantenlaenge des Logo-Wuerfels in Pixeln (Sechseck 54 hoch, 47 breit, passt in die Raute der Flaeche)
constexpr float kDotHalf = 0.368f;  // halbe Punktgroesse in Zellen (Punkt = 74 % der Zelle)
constexpr float kPitch = 3.0f;      // Rasterabstand der Schrift in Pixeln
constexpr float kDotRad = 1.05f;    // Punktradius der Schrift in Pixeln

inline float clamp01(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
inline uint8_t px8(float x) { return (uint8_t)(x < 0 ? 0 : (x > 255 ? 255 : x + 0.5f)); }

// Verlauf je LED: 0 = aus, 1 = voll; kurzes weisses Aufblitzen beim Einschalten
inline void led_ramp(float t_since_on, float &amp, float &flash) {
  const float x = t_since_on / 0.32f;
  if (x <= 0) { amp = 0; flash = 0; }
  else if (x < 1) { amp = x; flash = clamp01(1.0f - 2.2f * x); }
  else { amp = 1; flash = 0; }
}

}  // namespace

StartLogo::StartLogo(const CubeLayout &layout) {
  make_panel_maps(layout, pm_);
  const float s = kHexS, k = kSq3 * s;
  // oben: O = linke Ecke, A zur oberen Spitze, B zur vorderen Ecke; links: O = linke Ecke, A zur vorderen Ecke, B nach unten; rechts: O = vordere Ecke, A nach rechts oben, B nach unten
  const float o[3][2] = {{-k, -0.5f * s}, {-k, -0.5f * s}, {0.0f, 0.0f}};
  const float a[3][2] = {{k, -0.5f * s}, {k, 0.5f * s}, {k, -0.5f * s}};
  const float b[3][2] = {{k, 0.5f * s}, {0.0f, s}, {0.0f, s}};
  for (int i = 0; i < 3; i++) {
    const float det = a[i][0] * b[i][1] - a[i][1] * b[i][0];
    hex_[i] = {o[i][0], o[i][1], b[i][1] / det, -b[i][0] / det, -a[i][1] / det, a[i][0] / det};
  }
  cell_px_ = s / 8.0f;
}

void StartLogo::update(uint32_t dt_ms) {
  t_ += dt_ms * 0.001f;
  if (t_ >= kTotal) {
    done_ = true;
    t_ = std::fmod(t_, kTotal);
  }
}

void StartLogo::render(Frame &f) {
  uint8_t *out = f.raw();
  const float t = t_;
  const bool in_logo = t < kLogoEnd;
  const bool in_w1 = t >= kWord1Begin && t < kWord1End;
  const bool in_w2 = t >= kWord2Begin;
  const startlogo::Glyph *word = in_w1 ? startlogo::kWordA : startlogo::kWordB;
  const float tw = in_w1 ? t - kWord1Begin : t - kWord2Begin;
  const float wend = in_w1 ? kWord1End - kWord1Begin : kTotal - kWord2Begin;
  const float wfade = clamp01((wend - tw) / 0.35f);

  // Logo: Einschaltzeit und Helligkeit je Punkt vorab (3 Flaechen x 8 x 8)
  float led_amp[3][8][8], led_flash[3][8][8];
  if (in_logo) {
    const float fade = clamp01((kLogoEnd - t) / 0.45f);
    for (int fc = 0; fc < 3; fc++)
      for (int j = 0; j < 8; j++)
        for (int i = 0; i < 8; i++) {
          const float u = (i + 0.5f) / 8.0f, v = (j + 0.5f) / 8.0f;
          const float d = fc == 0 ? std::hypot(u, 1.0f - v) : (fc == 1 ? std::hypot(1.0f - u, v) : std::hypot(u, v));  // Abstand zur vorderen Ecke
          float amp, flash;
          led_ramp(t - (0.15f + d * 0.85f), amp, flash);
          if (t > 1.7f) amp *= 0.93f + 0.07f * std::sin(6.2831853f * (0.6f * t - 1.2f * d));  // leises Wandern der Helligkeit
          led_amp[fc][j][i] = amp * fade;
          led_flash[fc][j][i] = flash * fade;
        }
  }

  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const float ox = ff_.ox[fc], ax = ff_.ax[fc], bx = ff_.bx[fc], oy = ff_.oy[fc], ay = ff_.ay[fc], by = ff_.by[fc];
    SKIN_FACE_LOOP(m, {
      const float X = ox + ax * u + bx * v, Y = oy + ay * u + by * v;
      float r = 0, g = 0, b = 0;
      if (in_logo) {
        for (int h = 0; h < 3; h++) {
          const Hex &hx = hex_[h];
          const float px = X - hx.ox, py = Y - hx.oy;
          const float fu = (px * hx.i00 + py * hx.i01) * 8.0f, fv = (px * hx.i10 + py * hx.i11) * 8.0f;  // Zellkoordinaten 0..8
          if (fu < 0 || fv < 0 || fu >= 8.0f || fv >= 8.0f) continue;
          const int ci = (int)fu, cj = (int)fv;
          const float cu = clamp01((kDotHalf - std::fabs(fu - ci - 0.5f) / 1.0f) * cell_px_ + 0.5f);
          const float cv = clamp01((kDotHalf - std::fabs(fv - cj - 0.5f) / 1.0f) * cell_px_ + 0.5f);
          const float cover = cu * cv;
          if (cover <= 0) break;
          const float lv = std::pow(startlogo::kLevelValue[startlogo::kLevel[h][cj][ci]], 0.8f) * led_amp[h][cj][ci];
          const float fl = led_flash[h][cj][ci] * 0.45f;
          const uint8_t *fcol = startlogo::kFaceColor[h], *off = startlogo::kOffColor;
          // dunkle Punkte bleiben als ausgeschaltete LEDs sichtbar, sobald sie an der Reihe waren
          const float on = led_amp[h][cj][ci] > 0 ? 1.0f : 0.0f;
          r = (off[0] * 0.55f * on * (1 - lv) + fcol[0] * lv) * cover;
          g = (off[1] * 0.55f * on * (1 - lv) + fcol[1] * lv) * cover;
          b = (off[2] * 0.55f * on * (1 - lv) + fcol[2] * lv) * cover;
          r += (255 - r) * fl * cover; g += (255 - g) * fl * cover; b += (255 - b) * fl * cover;
          break;
        }
      } else if (in_w1 || in_w2) {
        const float gx = X / kPitch + 11.5f, gy = Y / kPitch + 3.5f;  // 23 Spalten, 7 Zeilen
        if (gx >= 0 && gy >= 0 && gx < 23.0f && gy < 7.0f) {
          const int cx = (int)gx, cy = (int)gy, gi = cx / 6, ci = cx % 6;
          if (ci < 5 && ((word[gi].row[cy] >> (4 - ci)) & 1)) {
            const float dx = (gx - cx - 0.5f) * kPitch, dy = (gy - cy - 0.5f) * kPitch;
            const float cover = clamp01(kDotRad - std::sqrt(dx * dx + dy * dy) + 0.5f);
            // Buchstaben schalten nacheinander ein, kurz flackernd
            const float x = (tw - 0.16f * gi) / 0.24f;
            float amp = clamp01(x);
            if (x > 0 && x < 1) amp *= 0.65f + 0.35f * (float)(((cx * 7 + cy * 13) & 3)) / 3.0f;
            amp *= wfade;
            const float k = cover * amp;
            r = word[gi].rgb[0] * k; g = word[gi].rgb[1] * k; b = word[gi].rgb[2] * k;
          }
        }
      }
      p[0] = px8(r); p[1] = px8(g); p[2] = px8(b);
    });
  }
}

}  // namespace cube
