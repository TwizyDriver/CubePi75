#include "clockviz.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace cube {

namespace {

// 5x7-Schrift, Zeilen von oben nach unten, Bit 4 = linke Spalte
const uint8_t kDigits[10][7] = {
    {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E},  // 0
    {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E},  // 1
    {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F},  // 2
    {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E},  // 3
    {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02},  // 4
    {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E},  // 5
    {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E},  // 6
    {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08},  // 7
    {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E},  // 8
    {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C},  // 9
};
const uint8_t kLetters[26][7] = {
    {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11},  // A
    {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E},  // B
    {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E},  // C
    {0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E},  // D
    {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F},  // E
    {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10},  // F
    {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F},  // G
    {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11},  // H
    {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E},  // I
    {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C},  // J
    {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11},  // K
    {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F},  // L
    {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11},  // M
    {0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11},  // N
    {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E},  // O
    {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10},  // P
    {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D},  // Q
    {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11},  // R
    {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E},  // S
    {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04},  // T
    {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E},  // U
    {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04},  // V
    {0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0A},  // W
    {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11},  // X
    {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04},  // Y
    {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F},  // Z
};
const uint8_t kMinus[7] = {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00};
const uint8_t kSlash[7] = {0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10};
const uint8_t kPercent[7] = {0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03};
const uint8_t kDegree[3] = {0x02, 0x05, 0x02};   // Grad-Zeichen: kleiner Ring, 3 breit und 3 hoch, oben bei Zeile 0

// Zeilen des Zeichens (5 breit) oder nullptr. Kleinbuchstaben zaehlen als Grossbuchstaben, ausser 'o' (Grad, siehe FaceText::set)
const uint8_t *glyph_rows(char c) {
  if (c >= '0' && c <= '9') return kDigits[c - '0'];
  if (c >= 'A' && c <= 'Z') return kLetters[c - 'A'];
  if (c >= 'a' && c <= 'z') return kLetters[c - 'a'];
  if (c == '-') return kMinus;
  if (c == '/') return kSlash;
  if (c == '%') return kPercent;
  return nullptr;
}


// Deckung (0..4) des Textes am Pixel (u,v) der Flaeche fc: vier Abtastpunkte je Pixel glaetten die schraegen Linien.
// yoff verschiebt die Textzeile nach unten (in Pixeleinheiten, Mitte der Flaeche = 0)
int text_cover(const FaceText &t, const TextFrame &ff, int fc, int u, int v, float scale, float tw, float th, float yoff = 0.0f) {
  const float ax = ff.ax[fc], bx = ff.bx[fc], ay = ff.ay[fc], by = ff.by[fc];
  const float X0 = ff.ox[fc] + ax * u + bx * v, Y0 = ff.oy[fc] + ay * u + by * v - yoff;
  const float inv = 1.0f / scale;
  int n = 0;
  for (int s = 0; s < 4; s++) {
    const float du = (s & 1) ? 0.25f : -0.25f, dv = (s & 2) ? 0.25f : -0.25f;
    float fx = (X0 + ax * du + bx * dv) * inv + tw * 0.5f, fy = (Y0 + ay * du + by * dv) * inv + th * 0.5f;
    if (fx < 0 || fy < 0 || fy >= th || fx >= tw) continue;
    int col = (int)fx;
    if (col >= FaceText::kMaxCols) continue;
    n += (t.cols[col] >> (int)fy) & 1;
  }
  return n;
}

}  // namespace

int face_text_cover(const FaceText &t, const TextFrame &ff, int fc, int u, int v, float scale, float tw, float th, float yoff) {
  return text_cover(t, ff, fc, u, v, scale, tw, th, yoff);
}

void FaceText::set(const char *s, bool colon_on) {
  std::memset(cols, 0, sizeof cols);
  width = 0;
  for (const char *p = s; *p && width < kMaxCols - 6; p++) {
    const char c = *p;
    if (c == ':') {  // Doppelpunkt: 1 Spalte breit mit je einem Punkt in Zeile 2 und 4 (Rand 1 links/rechts)
      width += 1;
      if (colon_on) cols[width - 1] = (uint8_t)((1 << 2) | (1 << 4));
      width += 2;
      continue;
    }
    if (c == '.') {  // Punkt: 1 Spalte, unten
      cols[width] = (uint8_t)(1 << 6);
      width += 2;
      continue;
    }
    if (c == ' ') { width += 4; continue; }
    if (c == 'o') {  // Grad: 3 Spalten
      for (int x = 0; x < 3; x++) {
        uint8_t col = 0;
        for (int y = 0; y < 3; y++) if (kDegree[y] & (1 << (2 - x))) col |= (uint8_t)(1 << y);
        cols[width + x] = col;
      }
      width += 4;
      continue;
    }
    const uint8_t *g = glyph_rows(c);
    if (!g) continue;
    for (int x = 0; x < 5; x++) {
      uint8_t col = 0;
      for (int y = 0; y < 7; y++) if (g[y] & (1 << (4 - x))) col |= (uint8_t)(1 << y);
      cols[width + x] = col;
    }
    width += 6;
  }
  if (width > 0) width--;  // letzte Luecke nicht mitzaehlen
}

TextFrame::TextFrame() {
  SkinGeo sk;
  const float c = 31.5f, pitch = SkinGeo::kPitch;
  for (int f = 0; f < 6; f++) {
    const SkinGeo::Face &g = sk.g[f];
    float n[3] = {0, 0, 0};
    n[f % 3] = SkinGeo::sign(f);
    float d[3] = {g.ru[0] + g.rv[0], g.ru[1] + g.rv[1], g.ru[2] + g.rv[2]};  // "nach unten" (Fallrichtung auf der Flaeche)
    SkinGeo::normalize(d);
    // von aussen gesehen: rechts = n x d
    float r[3] = {n[1] * d[2] - n[2] * d[1], n[2] * d[0] - n[0] * d[2], n[0] * d[1] - n[1] * d[0]};
    ax[f] = SkinGeo::dot(g.ru, r) / pitch;
    bx[f] = SkinGeo::dot(g.rv, r) / pitch;
    ay[f] = SkinGeo::dot(g.ru, d) / pitch;
    by[f] = SkinGeo::dot(g.rv, d) / pitch;
    ox[f] = -c * (ax[f] + bx[f]);
    oy[f] = -c * (ay[f] + by[f]);
  }
}

// ------------------------------------------------------------------- Anzeigetafel

namespace {

// Groesste Schrift, die in die Raute der Flaeche passt (|X|+|Y| < 44): Breite cols*s <= 2*(44 - |yc| - 3.5*s) - 3
float fit_scale(int cols, float yc, float max_scale) {
  const float s = (85.0f - 2.0f * std::fabs(yc)) / ((float)std::max(cols, 1) + 7.0f);
  return std::max(0.6f, std::min(max_scale, s));
}

}  // namespace

void Sign::one(const char *s, bool colon_on, float max_scale, int fixed_cols) {
  line[0].set(s, colon_on);
  std::snprintf(txt[0], sizeof txt[0], "%s", s);
  txt[1][0] = 0;
  if (fixed_cols > 0) line[0].width = fixed_cols;   // feste Breite: der Doppelpunkt springt nicht
  yc[0] = 0;
  tw[0] = (float)std::max(8, line[0].width);
  scale[0] = fit_scale(line[0].width, 0, max_scale);
  n = 1;
}

void Sign::two(const char *top, float ytop, float smax_top, const char *bottom, float ybot, float smax_bot) {
  line[0].set(top);
  line[1].set(bottom);
  std::snprintf(txt[0], sizeof txt[0], "%s", top);
  std::snprintf(txt[1], sizeof txt[1], "%s", bottom);
  yc[0] = ytop; yc[1] = ybot;
  for (int k = 0; k < 2; k++) {
    tw[k] = (float)std::max(8, line[k].width);
    scale[k] = fit_scale(line[k].width, yc[k], k == 0 ? smax_top : smax_bot);
  }
  n = 2;
}

// ---- Wettersymbole (Sonne, Wolke, Regen, Schnee, Gewitter, Nebel), mit Vektorformen und weichen Kanten gezeichnet.
// Koordinaten x,y in -1..1 (y nach unten), t = Zeit in Sekunden fuer die kleinen Bewegungen.
namespace {
struct Pm {   // Farbe mit Deckkraft, "darueberlegen" in der Reihenfolge des Zeichnens
  float r = 0, g = 0, b = 0, a = 0;
  void over(float cr, float cg, float cb, float al) {
    if (al <= 0.0f) return;
    r = cr * al + r * (1 - al); g = cg * al + g * (1 - al); b = cb * al + b * (1 - al); a = al + a * (1 - al);
  }
};
inline float cov(float sd, float aa) { return std::max(0.0f, std::min(1.0f, 0.5f - sd / aa)); }
inline float sd_circle(float x, float y, float cx, float cy, float r) { return std::hypot(x - cx, y - cy) - r; }
inline float sd_seg(float x, float y, float ax, float ay, float bx, float by, float w) {
  const float px = x - ax, py = y - ay, dx = bx - ax, dy = by - ay;
  const float h = std::max(0.0f, std::min(1.0f, (px * dx + py * dy) / (dx * dx + dy * dy)));
  return std::hypot(px - dx * h, py - dy * h) - w;
}
inline float sd_box(float x, float y, float cx, float cy, float hx, float hy, float rr) {
  const float qx = std::fabs(x - cx) - hx + rr, qy = std::fabs(y - cy) - hy + rr;
  return std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f)) + std::min(std::max(qx, qy), 0.0f) - rr;
}
inline float fract1(float v) { return v - std::floor(v); }
inline float mixf(float a, float b, float k) { return a + (b - a) * k; }

// Wolke bei (ox,oy) mit Groesse s; Farbverlauf von oben (c0) nach unten (c1)
void cloud(Pm &o, float x, float y, float ox, float oy, float s, const float *c0, const float *c1, float lift, float aa) {
  const float lx = (x - ox) / s, ly = (y - oy) / s;
  float d = sd_circle(lx, ly, -0.30f, 0.02f, 0.24f);
  d = std::min(d, sd_circle(lx, ly, 0.00f, -0.16f, 0.32f));
  d = std::min(d, sd_circle(lx, ly, 0.30f, 0.04f, 0.22f));
  d = std::min(d, sd_box(lx, ly, 0.0f, 0.16f, 0.52f, 0.14f, 0.14f));
  d *= s;
  const float k = std::max(0.0f, std::min(1.0f, (ly + 0.5f) / 0.8f));
  o.over(mixf(c0[0], c1[0], k) + lift, mixf(c0[1], c1[1], k) + lift, mixf(c0[2], c1[2], k) + lift, cov(d, aa));
}

// scene: 0 sonnig, 1 wolkig, 2 Regen, 3 Schnee, 4 Gewitter, 5 Nebel (wie WeatherViz); flash 0..1 = Blitz
Pm weather_icon(int scene, float x, float y, float t, float flash) {
  Pm o;
  const float aa = 0.075f;
  switch (scene) {
    case 0: {
      const float r0 = 0.38f * (1.0f + 0.025f * std::sin(t * 2.0f));
      const float d = sd_circle(x, y, 0, 0, r0);
      if (d > 0) o.over(255, 190, 50, std::exp(-d * 5.0f) * 0.30f);
      const float sector = 0.78539816f;
      float phi = std::atan2(y, x) - t * 0.3f;
      phi -= sector * std::floor(phi / sector + 0.5f);
      const float rr = std::hypot(x, y);
      o.over(255, 170, 30, cov(sd_seg(rr * std::cos(phi), rr * std::sin(phi), 0.58f, 0, 0.86f, 0, 0.08f), aa));
      const float k = std::min(1.0f, rr / r0);
      o.over(mixf(255, 255, k), mixf(235, 165, k), mixf(110, 30, k), cov(d, aa));
      break;
    }
    case 1: {
      static const float w0[3] = {244, 247, 252}, w1[3] = {176, 190, 212};
      const float dy = sd_circle(x, y, 0.34f, -0.32f, 0.26f);
      o.over(255, 205, 70, cov(dy, aa));
      cloud(o, x, y, 0.03f * std::sin(t * 0.6f) - 0.05f, 0.14f, 0.95f, w0, w1, 0, aa);
      break;
    }
    case 2: {
      static const float w0[3] = {150, 160, 182}, w1[3] = {84, 94, 120};
      static const float xs[4] = {-0.40f, -0.14f, 0.12f, 0.38f};
      for (int i = 0; i < 4; i++)
        for (int j = 0; j < 2; j++) {
          const float ph = fract1(t * 0.85f + i * 0.27f + j * 0.5f);
          const float yy = 0.10f + ph * 0.90f, xx = xs[i] - 0.10f * ph;
          o.over(110, 185, 255, cov(sd_seg(x, y, xx, yy, xx - 0.05f, yy + 0.16f, 0.05f), aa) * (1.0f - ph * ph * ph));
        }
      cloud(o, x, y, 0.0f, -0.20f, 0.92f, w0, w1, 0, aa);
      break;
    }
    case 3: {
      static const float w0[3] = {190, 200, 220}, w1[3] = {120, 134, 162};
      for (int i = 0; i < 6; i++) {
        const float ph = fract1(t * 0.33f + i * 0.167f);
        const float xx = -0.50f + 0.20f * i + 0.07f * std::sin(t * 1.6f + i * 2.1f), yy = 0.10f + ph * 0.92f;
        o.over(255, 255, 255, cov(sd_circle(x, y, xx, yy, 0.075f), aa) * (1.0f - ph * ph));
      }
      cloud(o, x, y, 0.0f, -0.20f, 0.92f, w0, w1, 0, aa);
      break;
    }
    case 4: {
      static const float w0[3] = {105, 110, 135}, w1[3] = {52, 56, 76};
      static const float bx[7] = {0.10f, -0.16f, -0.02f, -0.14f, 0.24f, 0.07f, 0.20f};
      static const float by[7] = {0.02f, 0.44f, 0.44f, 0.96f, 0.30f, 0.30f, 0.02f};
      // Blitz: Punkt-im-Vieleck mit vier Teilproben fuer weiche Kanten
      int in = 0;
      for (int sp = 0; sp < 4; sp++) {
        const float px = x + ((sp & 1) ? 0.02f : -0.02f), py = y + ((sp & 2) ? 0.02f : -0.02f);
        bool c = false;
        for (int i = 0, j = 6; i < 7; j = i++)
          if (((by[i] > py) != (by[j] > py)) && (px < (bx[j] - bx[i]) * (py - by[i]) / (by[j] - by[i]) + bx[i])) c = !c;
        in += c;
      }
      const float vis = 0.45f + 0.55f * flash;
      o.over(255, 225, 60, in / 4.0f * vis);
      cloud(o, x, y, 0.0f, -0.20f, 0.92f, w0, w1, flash * 45.0f, aa);
      break;
    }
    case 10: {   // Thermometer (Tief/Hoch): Glas mit Quecksilber, Skalenstriche
      const float d = std::min(sd_box(x, y, 0.0f, -0.12f, 0.17f, 0.56f, 0.17f), sd_circle(x, y, 0.0f, 0.52f, 0.34f));
      o.over(70, 82, 108, cov(d, aa) * 0.95f);
      o.over(215, 224, 240, cov(std::fabs(d + 0.035f) - 0.035f, aa));   // Rand
      const float top = -0.30f + 0.22f * std::sin(t * 1.3f);              // Stand des Quecksilbers (y nach unten: kleiner = hoeher)
      const float dm = std::min(sd_box(x, y, 0.0f, (top + 0.5f) * 0.5f, 0.075f, (0.5f - top) * 0.5f, 0.07f), sd_circle(x, y, 0.0f, 0.52f, 0.235f));
      const float k = std::max(0.0f, std::min(1.0f, (y - top) / (0.85f - top)));
      o.over(mixf(90, 255, k), mixf(160, 70, k), mixf(255, 60, k), cov(dm, aa));
      for (int i = 0; i < 4; i++) o.over(215, 224, 240, cov(sd_seg(x, y, 0.27f, -0.55f + 0.2f * i, i % 2 ? 0.38f : 0.46f, -0.55f + 0.2f * i, 0.03f), aa) * 0.9f);
      break;
    }
    case 11: {   // Regentropfen mit Glanz und kleiner Welle darunter
      const float bob = 0.03f * std::sin(t * 2.2f);
      const float yy = y - bob;
      float d = sd_circle(x, yy, 0.0f, 0.18f, 0.43f);
      const float w = 0.43f * std::pow(std::max(0.0f, std::min(1.0f, (yy + 0.82f) / 1.0f)), 1.35f);
      if (yy > -0.82f && yy < 0.18f) d = std::min(d, std::fabs(x) - w);
      const float k = std::max(0.0f, std::min(1.0f, (yy + 0.8f) / 1.5f));
      o.over(mixf(150, 40, k), mixf(215, 110, k), mixf(255, 235, k), cov(d, aa));
      o.over(255, 255, 255, cov(sd_circle(x, yy, -0.16f, 0.26f, 0.10f), aa) * 0.55f);
      const float ph = fract1(t * 0.6f);
      const float er = 0.20f + 0.30f * ph;
      const float ed = std::fabs(std::hypot((x) / 1.0f, (y - 0.93f) * 3.0f) - er) - 0.03f;
      o.over(130, 200, 255, cov(ed, aa) * (1.0f - ph) * 0.9f);
      break;
    }
    case 12: {   // Wind: drei Boegen mit Kringel am Ende, Strichmuster laeuft nach rechts
      static const float ly[3] = {-0.42f, 0.0f, 0.42f}, xe[3] = {0.40f, 0.12f, 0.30f};
      static const float rr[3] = {0.17f, 0.13f, 0.15f};
      for (int i = 0; i < 3; i++) {
        float d = sd_seg(x, y, -0.82f, ly[i], xe[i], ly[i], 0.085f);
        const float sgn = i == 1 ? 1.0f : (i == 0 ? -1.0f : 1.0f);   // Kringel nach oben (oben) bzw. unten (Mitte, unten)
        const float cx = xe[i], cy = ly[i] + sgn * rr[i];
        const float ang = std::atan2((y - cy) * sgn, x - cx);   // gespiegelt fuer Kringel nach unten
        if (ang > -2.3f && ang < 1.5708f) d = std::min(d, std::fabs(std::hypot(x - cx, y - cy) - rr[i]) - 0.085f);
        d = std::min(d, sd_circle(x, y, cx, ly[i], 0.085f));
        const float flow = 0.72f + 0.28f * std::sin(6.2832f * (x * 0.9f - t * 0.7f + i * 0.31f));
        o.over(205, 228, 255, cov(d, aa) * flow);
      }
      break;
    }
    default: {
      static const float w0[3] = {214, 219, 226}, w1[3] = {170, 178, 190};
      for (int i = 0; i < 3; i++)
        o.over(196, 204, 216, cov(sd_box(x, y, 0.12f * std::sin(t * 0.7f + i * 1.7f), 0.34f + 0.22f * i, 0.52f - 0.05f * i, 0.06f, 0.06f), aa) * 0.9f);
      cloud(o, x, y, 0.0f, -0.28f, 0.80f, w0, w1, 0, aa);
      break;
    }
  }
  return o;
}
constexpr float kIconY = -10.0f, kIconR = 18.0f;   // Mitte und Halbgroesse des Symbols auf der Tafel (Pixeleinheiten)
// Seiten mit Symbol ueber der Zahl und kleiner Beschriftung (Tief/Hoch, Regen, Wind, Morgen, Aussentemperatur der Uhr)
constexpr float kSmallIconY = -18.0f, kSmallIconR = 14.0f, kSmallValY = 8.0f, kSmallLabY = 24.5f;
}  // namespace

// ------------------------------------------------------------------- Digitaluhr

DigitalClock::DigitalClock(const CubeLayout &layout) { make_panel_maps(layout, pm_); cfg_ = live_cfg().clock(); }

std::vector<int> DigitalClock::pages() const {
  std::vector<int> v;
  if (cfg_.pages & ClockCfg::kTime) v.push_back(0);
  if (cfg_.pages & ClockCfg::kDate) v.push_back(1);
  if ((cfg_.pages & ClockCfg::kTemp) && in_.weather_ok) v.push_back(2);   // ohne Wetterdaten entfaellt die Temperaturseite
  if (v.empty()) v.push_back(0);
  return v;
}

void DigitalClock::build_sign() {
  const float s = in_.clock_s;
  const int hh = (int)(s / 3600.0f) % 24, mm = (int)(s / 60.0f) % 60, ss = (int)s % 60;
  char buf[24];
  if (cur_ == 0) {
    std::snprintf(buf, sizeof buf, "%02d:%02d", hh, mm);
    sign_.one(buf, (ss & 1) == 0, 2.5f, 27);
    sign_.color(0, 150, 235, 255);
  } else if (cur_ == 1) {
    static const char *const wd[7] = {"MO", "DI", "MI", "DO", "FR", "SA", "SO"};
    char d[16];
    std::snprintf(d, sizeof d, "%02d.%02d.", in_.date_d, in_.date_m);
    sign_.two(wd[((in_.date_wd % 7) + 7) % 7], -9.5f, 2.4f, d, 8.0f, 2.2f);
    sign_.color(0, 255, 190, 90);
    sign_.color(1, 150, 235, 255);
  } else {
    int t = (int)std::lround(in_.temp_out);
    std::snprintf(buf, sizeof buf, "%doC", t == 0 ? 0 : t);
    sign_.two(buf, kSmallValY, 2.6f, "AUSSEN", kSmallLabY, 1.5f);   // Zahl, darueber das Wettersymbol, darunter die Beschriftung
    sign_.color(1, 120, 160, 200);
    // Farbe nach Temperatur: kalt blau, mild weiss, warm orange
    const float k = std::max(0.0f, std::min(1.0f, (in_.temp_out + 5.0f) / 35.0f));
    sign_.color(0, (int)(120 + 135 * k), (int)(200 - 30 * k), (int)(255 - 175 * k));
  }
}

void DigitalClock::update(uint32_t dt_ms) {
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  t_ += dt;
  cfg_ = live_cfg().clock();
  const float s = in_.clock_s;
  sec_ = std::fmod(s, 60.0f);
  const std::vector<int> pg = pages();
  bool have = false;
  for (int p : pg) if (p == cur_) have = true;
  if (!have) { cur_ = pg[0]; phase_ = 0; tp_ = 0; }   // Seite wurde abgeschaltet
  if (pg.size() < 2) { phase_ = 0; tp_ = 0; }
  else {
    tp_ += dt;
    if (phase_ == 0 && tp_ >= (float)cfg_.page_s) { phase_ = 1; tp_ = 0; }
    else if (phase_ == 1 && tp_ >= kOut) {
      size_t k = 0;
      for (size_t i = 0; i < pg.size(); i++) if (pg[i] == cur_) k = i;
      cur_ = pg[(k + 1) % pg.size()];
      phase_ = 2; tp_ = 0; cyc_++;
    } else if (phase_ == 2 && tp_ >= kIn) { phase_ = 0; tp_ = 0; }
  }
  tp_p_ = phase_ == 1 ? std::min(1.0f, tp_ / kOut) : (phase_ == 2 ? std::max(0.0f, 1.0f - tp_ / kIn) : 0.0f);
  build_sign();
  // Nachtmodus 22-6 Uhr: gedimmt und rotstichig
  const float hour = s / 3600.0f;
  bright_ = (hour >= 22.0f || hour < 6.0f) ? 0.28f : 1.0f;
}

void DigitalClock::render(Frame &f) {
  uint8_t *out = f.raw();
  const bool night = bright_ < 0.5f;
  const float tw0 = sign_.tw[0] * sign_.scale[0];
  const int secw = (int)(tw0 * sec_ / 60.0f);
  const bool fade = cfg_.fx == 0;
  const bool fx_on = tp_p_ > 0.0f && !fade;
  const float gain = bright_ * (fade ? 1.0f - tp_p_ : 1.0f);
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const float ox = ff_.ox[fc], ax = ff_.ax[fc], bx = ff_.bx[fc], oy = ff_.oy[fc], ay = ff_.ay[fc], by = ff_.by[fc];
    SKIN_FACE_LOOP(m, {
      float X = ox + ax * u + bx * v, Y = oy + ay * u + by * v;
      int bg = 6 + (int)((Y + 45.0f) * 0.12f);
      int r = 2, g = 3 + bg / 3, b = 8 + bg;
      for (int k = 0; k < sign_.n; k++) {
        const float sc = sign_.scale[k];
        const float dy = Y - sign_.yc[k];
        if (dy < -4.5f * sc || dy > 4.5f * sc || X < -(sign_.tw[k] * 0.5f + 1.5f) * sc || X > (sign_.tw[k] * 0.5f + 1.5f) * sc) continue;
        const int cv = text_cover(sign_.line[k], ff_, fc, u, v, sc, sign_.tw[k], 7.0f, sign_.yc[k]);
        if (cv) { r += (sign_.rgb[k][0] - r) * cv / 4; g += (sign_.rgb[k][1] - g) * cv / 4; b += (sign_.rgb[k][2] - b) * cv / 4; }
      }
      // Wettersymbol ueber der Temperatur (Seite Temperatur)
      if (cur_ == 2) {
        const float ix = X / kSmallIconR, iy = (Y - kSmallIconY) / kSmallIconR;
        if (ix > -1.15f && ix < 1.15f && iy > -1.15f && iy < 1.15f) {
          const Pm ic = weather_icon(std::max(0, std::min(5, in_.weather)), ix, iy, t_, 0.0f);
          if (ic.a > 0.0f) {
            const float inv = 1.0f / ic.a;
            r += (int)((ic.r * inv - r) * ic.a); g += (int)((ic.g * inv - g) * ic.a); b += (int)((ic.b * inv - b) * ic.a);
          }
        }
      }
      // Sekundenbalken unter der Uhrzeit
      if (cur_ == 0 && sign_.n == 1) {
        const float sy = Y / sign_.scale[0];
        if (sy > 5.0f && sy < 5.9f && X >= -tw0 * 0.5f && X < -tw0 * 0.5f + secw) { r = 40; g = 140; b = 255; }
      }
      if (night) { r = r * 3 / 2 + 0; g = g / 3; b = b / 6; }
      r = (int)(r * gain); g = (int)(g * gain); b = (int)(b * gain);
      p[0] = clamp8i(r); p[1] = clamp8i(g); p[2] = clamp8i(b);
    });
  }
  if (!fx_on) return;
  // Uebergang: Bild in den Zellspeicher lesen, mit dem Effekt verwandeln und zurueckschreiben
  if (cells_.empty()) { cells_.assign((size_t)bild::BildMotion::kCells * 3, 0); cells2_.assign((size_t)bild::BildMotion::kCells * 3, 0); }
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    SKIN_FACE_LOOP(m, {
      uint8_t *c = &cells_[((size_t)fc * 4096 + (size_t)v * 64 + (size_t)u) * 3];
      c[0] = p[0]; c[1] = p[1]; c[2] = p[2];
    });
  }
  static const int kPick[4] = {bild::kMvDust, bild::kMvExplode, bild::kMvSwirl, bild::kMvGlitch};
  const int mv = cfg_.fx == bild::kMvRandom ? kPick[hash32(cyc_ * 2654435761u + 17u) % 4u] : cfg_.fx;
  tr_.transition(mv, tp_p_, t_, cyc_, cells_.data(), cells2_.data());
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    SKIN_FACE_LOOP(m, {
      const uint8_t *c = &cells2_[((size_t)fc * 4096 + (size_t)v * 64 + (size_t)u) * 3];
      p[0] = c[0]; p[1] = c[1]; p[2] = c[2];
    });
  }
}

// ------------------------------------------------------------------- Ringuhr

RingClock::RingClock(const CubeLayout &layout) { make_panel_maps(layout, pm_); }

void RingClock::update(uint32_t) {
  float s = in_.clock_s;
  float hh = std::fmod(s / 3600.0f, 12.0f), mm = std::fmod(s / 60.0f, 60.0f), ss = std::fmod(s, 60.0f);
  pos[0] = (int)(hh / 12.0f * 256.0f) & 255;
  pos[1] = (int)((mm + ss / 60.0f) / 60.0f * 256.0f) & 255;
  pos[2] = (int)(ss / 60.0f * 256.0f) & 255;
}

void RingClock::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!az_.ok()) return;
  // Ringmitten (Hoehe 0..1024), Halbbreite, Schweifbreite (Winkel), Farbe
  struct Ring { int center, half, tail, nticks; uint8_t r, g, b; };
  static const Ring ring[3] = {{250, 84, 110, 12, 255, 150, 30},    // Stunden, orange
                               {512, 84, 90, 12, 40, 235, 150},    // Minuten, gruen
                               {774, 84, 72, 12, 170, 90, 255}};   // Sekunden, violett
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const uint8_t *an = az_.face(fc);
    const int h0 = hm_.h0[fc], hu = hm_.hu[fc], hv = hm_.hv[fc];
    SKIN_FACE_LOOP(m, {
      int h = (h0 + hu * u + hv * v) >> 6;
      int a = an[(v << 6) | u];
      int r = 1, g = 2, b = 6;
      for (int k = 0; k < 3; k++) {
        const Ring &R = ring[k];
        int dh = h - R.center;
        if (dh < 0) dh = -dh;
        if (dh > R.half) continue;
        int edge = (R.half - dh) * 255 / R.half;  // 255 in der Mitte, 0 am Rand
        // Schweif hinter dem Zeiger (kleinerer Winkel)
        int d = (pos[k] - a) & 255;
        int lum = 0;
        if (d < R.tail) lum = 255 - d * 255 / R.tail;
        lum = lum * lum / 255;
        // Teilstriche: 12 Marken in der Ringmitte
        int tick = 0;
        int sub = (a * R.nticks) & 255;  // 0..255 je Segment
        if (sub < 10 || sub > 245) tick = dh < R.half / 2 ? 70 : 30;
        int head = (d < 5 && dh < R.half) ? 255 : 0;
        int v1 = std::max(std::max(lum * edge / 255, tick), head);
        v1 = std::max(v1, 26 * edge / 255);  // schwaches Grundglühen des Bandes
        r += R.r * v1 >> 8; g += R.g * v1 >> 8; b += R.b * v1 >> 8;
        if (head) { r += 110; g += 110; b += 110; }
      }
      p[0] = clamp8i(r); p[1] = clamp8i(g); p[2] = clamp8i(b);
    });
  }
}

// ------------------------------------------------------------------- Wetter

namespace {
// Himmelsrichtung aus Grad (deutsch: O = Ost)
const char *compass_text(int deg) {
  static const char *const n[8] = {"N", "NO", "O", "SO", "S", "SW", "W", "NW"};
  int d = deg % 360;
  if (d < 0) d += 360;
  return n[((d * 2 + 45) / 90) % 8];
}
}  // namespace

WeatherViz::WeatherViz(const CubeLayout &layout, uint32_t seed) {
  (void)seed;
  make_panel_maps(layout, pm_);
  for (int i = 0; i < 256; i++) sin_[i] = std::sin(6.28318531f * i / 256.0f);
}



void WeatherViz::update(uint32_t dt_ms) {
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  t_ += dt;
  const bool ok = in_.weather_ok;
  const int want = ok ? in_.weather : 1;   // ohne Daten: graue Wolken
  if (want != code_) { code_ = want; fade_ = 0; }
  fade_ = std::min(ok ? 1.0f : 0.55f, fade_ + dt / 1.2f);
  // Seiten der Tafel: Temperatur immer, dazu Tief/Hoch, Regen, Wind nach Einstellung und Datenlage
  const WeatherCfg cfg = live_cfg().weather();
  int pg[5], np = 0;
  pg[np++] = 0;
  if (ok && cfg.minmax) pg[np++] = 1;
  if (ok && cfg.rain && in_.rain_pct >= 0) pg[np++] = 2;
  if (ok && cfg.wind) pg[np++] = 3;
  if (ok && cfg.tomorrow && in_.tom_ok) pg[np++] = 4;
  bool have = false;
  for (int i = 0; i < np; i++) if (pg[i] == page_) have = true;
  if (!have) { page_ = 0; page_t_ = 0; }
  if (np > 1) {
    page_t_ += dt;
    const float hold = (float)cfg.page_s;
    if (page_t_ >= hold + 0.5f) {   // Tafel blendet aus, naechste Seite, blendet ein
      int k = 0;
      for (int i = 0; i < np; i++) if (pg[i] == page_) k = i;
      page_ = pg[(k + 1) % np];
      page_t_ = 0;
    }
    sign_a_ = std::min(std::min(1.0f, page_t_ / 0.5f), std::max(0.0f, (hold + 0.5f - page_t_) / 0.5f));
  } else {
    page_t_ = 0;
    sign_a_ = 1.0f;
  }
  // Text der Seite (nur neu setzen, wenn sich etwas aendert)
  char v[24], l[24];
  const int t = (int)std::lround(in_.temp_out);
  sign_.clear();
  icon_on_ = false;
  if (!ok) {
    sign_.two(in_.weather_place ? "OFFLINE" : "ORT", -12.0f, 1.6f, "--", 5.0f, 2.6f);
    sign_.color(0, 150, 170, 200);
    sign_.color(1, 255, 255, 255);
  } else if (page_ == 0) {
    std::snprintf(v, sizeof v, "%doC", t == 0 ? 0 : t);
    sign_.one(v, true, 2.6f);
    sign_.yc[0] = 16.0f;   // Zahl unten, Symbol darueber
    sign_.scale[0] = fit_scale(sign_.line[0].width, 16.0f, 2.6f);
    sign_.color(0, 255, 255, 255);
    icon_on_ = true;
    icon_kind_ = -1;       // Wetterlage von jetzt
    icon_y_ = kIconY; icon_r_ = kIconR;
  } else {
    // Seiten mit Zahl, Symbol darueber und kleiner Beschriftung darunter
    if (page_ == 1) {
      const int lo = (int)std::lround(in_.temp_min), hi = (int)std::lround(in_.temp_max);
      std::snprintf(v, sizeof v, "%do/%do", lo == 0 ? 0 : lo, hi == 0 ? 0 : hi);   // o = Gradzeichen
      std::snprintf(l, sizeof l, "MIN MAX");
      icon_kind_ = 10;
    } else if (page_ == 2) {
      std::snprintf(v, sizeof v, "%d%%", std::max(0, std::min(100, in_.rain_pct)));
      std::snprintf(l, sizeof l, "REGEN");
      icon_kind_ = 11;
    } else if (page_ == 3) {
      std::snprintf(v, sizeof v, "%d KMH", (int)std::lround(in_.wind_kmh));
      std::snprintf(l, sizeof l, "WIND %s", compass_text(in_.wind_deg));
      icon_kind_ = 12;
    } else {
      const int lo = (int)std::lround(in_.tom_min), hi = (int)std::lround(in_.tom_max);
      std::snprintf(v, sizeof v, "%do/%do", lo == 0 ? 0 : lo, hi == 0 ? 0 : hi);
      if (in_.tom_rain >= 0) std::snprintf(l, sizeof l, "MORGEN %d%%", std::max(0, std::min(100, in_.tom_rain)));
      else std::snprintf(l, sizeof l, "MORGEN");
      icon_kind_ = std::max(0, std::min(5, in_.tom_scene));
    }
    sign_.two(v, kSmallValY, 2.6f, l, kSmallLabY, 1.5f);
    sign_.color(0, 255, 255, 255);
    sign_.color(1, 150, 190, 235);
    icon_on_ = true;
    icon_y_ = kSmallIconY; icon_r_ = kSmallIconR;
  }
  // Rechteck der Tafel
  float xh = 0, y0 = 1e9f, y1 = -1e9f;
  for (int k = 0; k < sign_.n; k++) {
    xh = std::max(xh, (sign_.tw[k] * 0.5f + 2.0f) * sign_.scale[k]);
    y0 = std::min(y0, sign_.yc[k] - 4.5f * sign_.scale[k]);
    y1 = std::max(y1, sign_.yc[k] + 4.5f * sign_.scale[k]);
  }
  if (icon_on_) { xh = std::max(xh, icon_r_ * 1.1f); y0 = std::min(y0, icon_y_ - icon_r_ * 1.1f); }
  bx0_ = -xh; bx1_ = xh; by0_ = y0; by1_ = y1;
  flash_ *= std::exp(-dt / 0.12f);
  next_flash_ -= dt;
  if (next_flash_ <= 0) { next_flash_ = 2.5f + (float)((int)(t_ * 977.0f) % 40) * 0.1f; if (code_ == 4) flash_ = 1.0f; }
}

void WeatherViz::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!az_.ok()) return;
  const int code = code_ < 0 ? 0 : code_;
  const int tk = (int)(t_ * 40.0f);
  const float fade = fade_;
  const int fl = (int)(flash_ * 150.0f);
  const float sa = sign_a_;
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const uint8_t *an = az_.face(fc);
    const int h0 = hm_.h0[fc], hu = hm_.hu[fc], hv = hm_.hv[fc];
    const float ox = ff_.ox[fc], ax = ff_.ax[fc], bx = ff_.bx[fc], oy = ff_.oy[fc], ay = ff_.ay[fc], by = ff_.by[fc];
    const bool top = fc < 3;  // obere Flaechen (Normale +x,+y,+z) tragen die Temperatur
    SKIN_FACE_LOOP(m, {
      int k = (v << 6) | u;
      int h = (h0 + hu * u + hv * v) >> 6;  // 0..1024
      int a = an[k];
      int r, g, b;
      switch (code) {
        case 0: {  // sonnig: blauer Himmel, Sonne an der oberen Ecke, warme Strahlen
          int sun = h > 760 ? (h - 760) * 255 / 264 : 0;
          int ray = ((a * 6 + (tk >> 1)) & 255);
          int rays = (sun > 0 && sin_[ray] > 0.4f) ? 40 : 0;
          r = 20 + sun * 235 / 255 + rays; g = 80 + sun * 150 / 255 + rays; b = 190 - sun * 120 / 255 + (h >> 6);
          break;
        }
        case 1: {  // wolkig: grauer Himmel, helle Wolkenfetzen driften
          float c1 = sin_[(a * 2 + (tk >> 2)) & 255] + sin_[((h >> 2) * 3 - (tk >> 2) + a) & 255] + sin_[(a * 5 - (h >> 1) + (tk >> 3)) & 255];
          int cl = (int)(std::max(0.0f, c1 * 0.34f + 0.35f) * 120.0f);
          r = 55 + cl; g = 70 + cl; b = 95 + cl;
          break;
        }
        case 2: case 4: {  // Regen (und Gewitter): dunkle Wolken, Streifen fallen nach unten
          int col = (a * 2) & 255;
          uint32_t hs = hash32((uint32_t)col * 7919U);
          int speed = 6 + (int)(hs & 7);
          int pos = ((h >> 1) + (tk * speed >> 2) + (int)((hs >> 8) & 255)) & 255;
          int streak = pos < 22 ? 230 - pos * 8 : 0;
          if (((hs >> 4) & 3) == 0) streak = 0;  // nicht jede Spalte
          int base = code == 4 ? 18 : 34;
          r = base + streak / 4 + fl; g = base + 6 + streak / 3 + fl; b = base + 26 + streak * 2 / 3 + fl;
          break;
        }
        case 3: {  // Schnee: dunkler Himmel, Flocken
          uint32_t hs = hash32((uint32_t)(((a * 3) << 10) + ((h + (tk >> 1)) >> 3)) * 2654435761U);
          int flake = (hs & 31) == 0 ? 255 : 0;
          r = 55 + flake; g = 62 + flake; b = 85 + flake;
          break;
        }
        default: {  // Nebel: helles, flaues Grau mit langsamen Schwaden
          float c1 = sin_[(a * 3 + (tk >> 3)) & 255] + sin_[((h >> 1) - (tk >> 3) + a * 2) & 255];
          int cl = (int)(c1 * 14.0f);
          r = 118 + cl; g = 123 + cl; b = 130 + cl;
          break;
        }
      }
      // Tafel auf den oberen Flaechen
      if (top) {
        const float X = ox + ax * u + bx * v, Y = oy + ay * u + by * v;
        if (X > bx0_ && X < bx1_ && Y > by0_ && Y < by1_) {
          const int dim = (int)(256.0f - 154.0f * sa);   // abgedunkelter Hintergrund (256 = unveraendert, 102 = 2/5)
          r = r * dim >> 8; g = g * dim >> 8; b = b * dim >> 8;
          if (icon_on_) {
            const float ix = X / icon_r_, iy = (Y - icon_y_) / icon_r_;
            if (ix > -1.15f && ix < 1.15f && iy > -1.15f && iy < 1.15f) {
              const Pm ic = weather_icon(icon_kind_ < 0 ? code : icon_kind_, ix, iy, t_, flash_);
              const float al = ic.a * sa;
              if (al > 0.0f) {
                const float inv = 1.0f / ic.a;
                r += (int)((ic.r * inv - r) * al); g += (int)((ic.g * inv - g) * al); b += (int)((ic.b * inv - b) * al);
              }
            }
          }
          for (int k = 0; k < sign_.n; k++) {
            const float sc = sign_.scale[k], dy = Y - sign_.yc[k];
            if (dy < -4.5f * sc || dy > 4.5f * sc || X < -(sign_.tw[k] * 0.5f + 1.5f) * sc || X > (sign_.tw[k] * 0.5f + 1.5f) * sc) continue;
            const int cv = text_cover(sign_.line[k], ff_, fc, u, v, sc, sign_.tw[k], 7.0f, sign_.yc[k]);
            if (cv) {
              const int a8 = (int)(cv * 64 * sa);   // 0..256
              r += (sign_.rgb[k][0] - r) * a8 >> 8; g += (sign_.rgb[k][1] - g) * a8 >> 8; b += (sign_.rgb[k][2] - b) * a8 >> 8;
            }
          }
        }
      }
      r = (int)(r * fade); g = (int)(g * fade); b = (int)(b * fade);
      p[0] = clamp8i(r); p[1] = clamp8i(g); p[2] = clamp8i(b);
    });
  }
}

// ------------------------------------------------------------------- Messwerte

Gauges::Gauges(const CubeLayout &layout) {
  make_panel_maps(layout, pm_);
  // Farbverlauf je Saeule von unten (dunkel) nach oben (hell): cyan, orange, gruen, magenta
  static const uint8_t base[4][3] = {{40, 170, 255}, {255, 140, 30}, {70, 230, 80}, {230, 70, 220}};
  for (int s = 0; s < 4; s++)
    for (int i = 0; i < 256; i++)
      for (int c = 0; c < 3; c++) pal_[s][i][c] = (uint8_t)(base[s][c] * (90 + i * 165 / 255) / 255);
}

void Gauges::update(uint32_t dt_ms) {
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  t_ += dt;
  const float k = 1.0f - std::exp(-dt * 3.0f);
  for (int i = 0; i < 4; i++) lv_[i] += (clampf(in_.gauge[i], 0.0f, 1.0f) - lv_[i]) * k;
}

void Gauges::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!az_.ok()) return;
  int top[4];
  for (int i = 0; i < 4; i++) top[i] = (int)(lv_[i] * 920.0f) + 30;  // Saeulen von der unteren Ecke bis ca. 94 %
  const int pulse = 140 + (int)(115.0f * (0.5f + 0.5f * std::sin(t_ * 4.0f)));
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const uint8_t *an = az_.face(fc);
    const int h0 = hm_.h0[fc], hu = hm_.hu[fc], hv = hm_.hv[fc];
    SKIN_FACE_LOOP(m, {
      int h = (h0 + hu * u + hv * v) >> 6;
      int a = an[(v << 6) | u];
      int s = a >> 6;           // Sektor 0..3
      int pa = a & 63;          // Position im Sektor
      int r = 2, g = 3, b = 9;
      if (pa >= 4 && pa < 60) {  // Luecke zwischen den Saeulen
        if (h < top[s]) {
          const uint8_t *c = pal_[s][std::min(255, h * 255 / 1024)];
          r = c[0]; g = c[1]; b = c[2];
          if (h > top[s] - 14) { r = clamp8i(r + 90); g = clamp8i(g + 90); b = clamp8i(b + 90); }  // heller Rand oben
        } else {
          r = 5; g = 7; b = 16;
        }
        // Skalenstriche bei 25 / 50 / 75 %
        int mk = ((h + 12) % 256);
        if (mk < 24 && pa >= 4 && pa < 14) { r = clamp8i(r + 100); g = clamp8i(g + 100); b = clamp8i(b + 100); }
        int dt = h - top[s];
        if (dt >= -2 && dt < 4) { r = pulse; g = pulse; b = pulse; }
      }
      p[0] = (uint8_t)r; p[1] = (uint8_t)g; p[2] = (uint8_t)b;
    });
  }
}

// ------------------------------------------------------------------- Netzstatus

NetStatus::NetStatus(const CubeLayout &layout) { make_panel_maps(layout, pm_); }

void NetStatus::set_state(int s) {
  if (s == state_) return;
  state_ = s;
  ts_ = 0;
}

void NetStatus::update(uint32_t dt_ms) {
  t_ += dt_ms * 0.001f;
  ts_ += dt_ms * 0.001f;
}

void NetStatus::render(Frame &f) {
  uint8_t *out = f.raw();
  // Symbol in Pixeleinheiten, Mitte der Flaeche = 0, Y nach unten. Die Flaeche ist eine Raute, das Symbol bleibt innerhalb (|X|+|Y| < 44).
  const float cy = 17.0f, rad[3] = {13.0f, 24.0f, 35.0f}, half = 2.2f, dot_r = 4.4f, sector = 0.785398f;
  // Helligkeit der vier Teile (0 = Punkt, 1..3 = Boegen von innen nach aussen)
  float lvl[4];
  float col[3];
  if (state_ == Searching) {
    const float k = std::fmod(t_ * 1.3f, 5.0f);  // vier Schritte und eine Pause
    for (int i = 0; i < 4; i++) {
      const float d = k - (float)i;
      lvl[i] = d < 0 ? 0.10f : 0.10f + 0.90f * std::exp(-d * 1.4f);
    }
    col[0] = 90; col[1] = 205; col[2] = 255;
  } else if (state_ == Connected) {
    const float pulse = 0.88f + 0.12f * std::sin(t_ * 3.0f);
    for (int i = 0; i < 4; i++) {
      const float on = std::min(1.0f, std::max(0.0f, (ts_ * 5.0f - (float)i * 0.6f)));  // schaltet von innen nach aussen ein
      lvl[i] = (0.10f + 0.90f * on) * pulse;
    }
    col[0] = 40; col[1] = 235; col[2] = 90;
  } else {
    const float pulse = 0.70f + 0.15f * std::sin(t_ * 3.0f);
    for (int i = 0; i < 4; i++) lvl[i] = pulse;
    col[0] = 255; col[1] = 140; col[2] = 15;
  }
  const bool strike = state_ == Hotspot;
  // Durchstreichen: Gerade von oben links nach unten rechts durch die Mitte des Symbols
  const float sdx = 0.7071068f, sdy = 0.7071068f, sx0 = 0.0f, sy0 = 3.0f, slen = 36.0f;
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const float ox = ff_.ox[fc], ax = ff_.ax[fc], bx = ff_.bx[fc], oy = ff_.oy[fc], ay = ff_.ay[fc], by = ff_.by[fc];
    SKIN_FACE_LOOP(m, {
      const float X = ox + ax * u + bx * v, Y = oy + ay * u + by * v;
      const float dx = X, dy = Y - cy;
      const float rr = std::sqrt(dx * dx + dy * dy);
      float best = 0.0f, bright = 0.0f;
      // Punkt
      {
        const float c0 = std::min(1.0f, std::max(0.0f, dot_r - rr + 0.5f));
        if (c0 > best) { best = c0; bright = lvl[0]; }
      }
      // Boegen, offen nach oben (Sektor +-45 Grad um die Senkrechte)
      const float th = std::atan2(dx, -dy);
      const float ang = std::min(1.0f, std::max(0.0f, (sector - std::fabs(th)) * rr));
      for (int i = 0; i < 3; i++) {
        const float c1 = std::min(1.0f, std::max(0.0f, half - std::fabs(rr - rad[i]) + 0.5f)) * ang;
        if (c1 > best) { best = c1; bright = lvl[i + 1]; }
      }
      float r = 0, g = 0, b = 0;   // Hintergrund wirklich schwarz
      if (best > 0) {
        r = col[0] * bright * best; g = col[1] * bright * best; b = col[2] * bright * best;
      }
      if (strike) {
        const float px = X - sx0, py = Y - sy0;
        const float along = px * sdx + py * sdy, perp = std::fabs(px * sdy - py * sdx);
        if (std::fabs(along) < slen) {
          const float edge = std::min(1.0f, std::max(0.0f, slen - std::fabs(along)));
          const float gap = std::min(1.0f, std::max(0.0f, 3.6f - perp + 0.5f)) * edge;   // dunkler Rand, schneidet das Symbol frei
          const float red = std::min(1.0f, std::max(0.0f, 2.0f - perp + 0.5f)) * edge;
          r *= 1.0f - gap; g *= 1.0f - gap; b *= 1.0f - gap;
          r += (255.0f - r) * red; g += (25.0f - g) * red; b += (25.0f - b) * red;
        }
      }
      p[0] = clamp8i((int)r); p[1] = clamp8i((int)g); p[2] = clamp8i((int)b);
    });
  }
}

}  // namespace cube
