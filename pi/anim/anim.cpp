#include "anim.h"

#include <cmath>

namespace cube {

namespace {

inline uint32_t hash32(uint32_t x) {
  x ^= x >> 16; x *= 0x7feb352dU;
  x ^= x >> 15; x *= 0x846ca68bU;
  x ^= x >> 16;
  return x;
}

// hue 0..65535, v 0..255, volle Saettigung
inline Rgb hsv16(uint32_t hue, uint32_t v) {
  uint32_t h6 = (hue & 0xFFFF) * 6;
  uint32_t sector = h6 >> 16;
  uint32_t f = (h6 & 0xFFFF) >> 8;  // 0..255
  uint32_t q = (v * (255 - f)) >> 8;
  uint32_t t = (v * f) >> 8;
  switch (sector) {
    case 0: return {(uint8_t)v, (uint8_t)t, 0};
    case 1: return {(uint8_t)q, (uint8_t)v, 0};
    case 2: return {0, (uint8_t)v, (uint8_t)t};
    case 3: return {0, (uint8_t)q, (uint8_t)v};
    case 4: return {(uint8_t)t, 0, (uint8_t)v};
    default: return {(uint8_t)v, 0, (uint8_t)q};
  }
}

inline uint8_t clamp8(float x) { return x <= 0 ? 0 : (x >= 255 ? 255 : (uint8_t)x); }

}  // namespace

// ---------------------------------------------------------------- RandomColors

void RandomColors::render(Frame &f) {
  uint8_t *out = f.raw();
  const int64_t tm = t_ms_;
  // 64-Bit-Division pro Pixel ist auf dem ESP32-S3 sehr langsam (Software). Die Zeit wird daher einmal
  // pro Bild in Ganzzahl- und Restanteil zerlegt, pro Pixel bleiben nur 32-Bit-Multiplikationen.
  const int64_t ta = tm * 48;
  const uint32_t hq = (uint32_t)(ta / 1000), hr = (uint32_t)(ta % 1000);
  const uint32_t vq = (uint32_t)(tm / 1000), vr = (uint32_t)(tm % 1000);
  for (int i = 0; i < W * H; i++) {
    uint32_t h = hash32((uint32_t)i * 2654435761U + seed_);
    uint32_t phase = h & 0xFFFF;
    int32_t sp = (int32_t)((h >> 16) & 0xFF) - 128;       // -128..127
    sp += sp >= 0 ? 14 : -14;                              // nie stillstehen
    uint32_t hue = (phase + (uint32_t)sp * hq + (uint32_t)((int32_t)sp * (int32_t)hr / 1000)) & 0xFFFF;

    uint32_t h2 = hash32(h ^ 0x9E3779B9U);
    uint32_t vph = h2 & 0x1FF;
    uint32_t vsp = 20 + ((h2 >> 16) & 0x3F);              // 20..83 Einheiten/s
    uint32_t x = (vph + vsp * vq + (vsp * vr) / 1000) & 0x1FF;
    uint32_t tri = x < 256 ? x : 511 - x;                  // 0..255 Dreieck
    uint32_t v = 150 + ((tri * 105) >> 8);                 // 150..255

    Rgb c = hsv16(hue, v);
    out[i * 3 + 0] = c.r; out[i * 3 + 1] = c.g; out[i * 3 + 2] = c.b;
  }
}

// ------------------------------------------------------------------ MatrixRain

float MatrixRain::rnd() {
  rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
  return (rng_ & 0xFFFFFF) / 16777216.0f;
}

void MatrixRain::respawn(Chain &c, bool initial) {
  float total = (float)(c.len_a + c.len_b);
  c.speed = 10.0f + rnd() * 26.0f;         // 10..36 px/s
  c.len = 6.0f + rnd() * 22.0f;            // 6..28 px
  c.gap = 6.0f + rnd() * 50.0f;            // Pause
  if (initial) c.head = -c.gap + rnd() * (total + c.len + c.gap);
  else c.head = -rnd() * c.gap;
}

MatrixRain::MatrixRain(const CubeLayout &layout, uint32_t seed) : lay_(layout), rng_(seed * 2654435761U + 12345U) {
  if (rng_ == 0) rng_ = 1;
  for (int ui = 0; ui < 3; ui++)
    for (int i = 0; i < LANES; i++) {
      Chain &c = chains_[ui * LANES + i];
      int k = i - (FACE - 1);
      c.panel_a = lay_.upper[ui];
      c.k_a = k;
      c.len_a = FACE - (k < 0 ? -k : k);
      Link L = geom_.exit_link(ui, k);  // Flaechen-ID ui = obere Flaeche mit Normale +e_ui
      if (L.ok) {
        c.panel_b = lay_.lower[L.face - 3];
        c.k_b = L.k;
        c.len_b = FACE - (L.k < 0 ? -L.k : L.k);
      } else {
        c.panel_b = c.panel_a; c.k_b = 0; c.len_b = 0;
      }
      respawn(c, true);
    }
}

void MatrixRain::update(uint32_t dt_ms) {
  t_ms_ += dt_ms;
  float dt = dt_ms * 0.001f;
  for (Chain &c : chains_) {
    c.head += c.speed * dt;
    if (c.head - c.len > c.len_a + c.len_b) respawn(c, false);
  }
}

void MatrixRain::render(Frame &f) {
  f.clear();
  const uint32_t tick = t_ms_ / 90;  // Flackern ~11 Hz
  for (int ci = 0; ci < 3 * LANES; ci++) {
    const Chain &c = chains_[ci];
    int total = c.len_a + c.len_b;
    int smax = (int)std::floor(c.head) + 1;  // ein Pixel vor dem Kopf: weicher Uebergang (Kopf wandert subpixelgenau)
    if (smax > total - 1) smax = total - 1;
    int smin = (int)std::ceil(c.head - c.len);
    if (smin < 0) smin = 0;
    for (int s = smax; s >= smin; s--) {
      float d = c.head - s;  // Abstand hinter dem Kopf
      int panel, k, j;
      if (s < c.len_a) { panel = c.panel_a; k = c.k_a; j = s; }
      else { panel = c.panel_b; k = c.k_b; j = s - c.len_a; }
      int u, v;
      lane_pixel(k, j, u, v);
      uint32_t h = hash32((uint32_t)((ci * 128 + s) * 7919u) + tick * 2654435761U);
      float rr, gg, bb;
      if (d < 0.0f) {                       // Pixel vor dem Kopf: faengt an zu leuchten
        float w = 1.0f + d;
        rr = 170 * w; gg = 255 * w; bb = 190 * w;
      } else if (d < 1.0f) {                // Kopf: fast weiss, geht stetig in den Schweif ueber
        float tt = 1.0f - d / c.len;
        tt = tt * tt;
        rr = 170 + (8 * tt - 170) * d; gg = 255 + (255 * tt - 255) * d; bb = 190 + (60 * tt - 190) * d;
      } else {
        float t = 1.0f - d / c.len;
        t = t * t;
        rr = 8 * t; gg = 255 * t; bb = 60 * t;
        if ((h & 7) == 0) { rr *= 0.5f; gg *= 0.5f; bb *= 0.5f; }       // Flackern
        else if (((h >> 8) & 63) == 0) { rr = 140; gg = 255; bb = 160; } // kurzes Aufblitzen
      }
      f.set_canon(panel, lay_.up_corner[panel], u, v, {clamp8(rr), clamp8(gg), clamp8(bb)});
    }
  }
}

// ------------------------------------------------------------------ PanelTest

namespace {
const char *const kPanelTestNames[PanelTest::STEPS] = {"Weiss", "Rot", "Gruen", "Blau", "Gelb", "Cyan", "Magenta", "Schwarz"};
}

Rgb PanelTest::color(int step) {
  static const Rgb k[STEPS] = {{255, 255, 255}, {255, 0, 0}, {0, 255, 0}, {0, 0, 255},
                               {255, 255, 0},   {0, 255, 255}, {255, 0, 255}, {0, 0, 0}};
  return k[(step % STEPS + STEPS) % STEPS];
}

bool PanelTest::next_step() {
  if (step_ + 1 < STEPS) { step_++; return true; }
  step_ = 0;  // beim naechsten Betreten wieder bei Weiss anfangen
  return false;
}

const char *PanelTest::status() const { return kPanelTestNames[step_]; }

void PanelTest::render(Frame &f) {
  const Rgb c = color(step_);
  uint8_t *out = f.raw();
  for (int i = 0; i < W * H; i++) { out[i * 3 + 0] = c.r; out[i * 3 + 1] = c.g; out[i * 3 + 2] = c.b; }
}

// ----------------------------------------------------------------- Calibration

namespace {
// 3x5-Buchstaben A..F (je Zeile 3 Bit, links = Bit 2)
const uint8_t kLetter[6][5] = {{2, 5, 7, 5, 5}, {6, 5, 6, 5, 6}, {3, 4, 4, 4, 3}, {6, 5, 5, 5, 6}, {7, 4, 6, 4, 7}, {7, 4, 6, 4, 4}};
}

void Calibration::render(Frame &f) {
  static const Rgb kFace[FACES] = {{255, 60, 60}, {255, 170, 0}, {240, 240, 0}, {0, 220, 60}, {0, 160, 255}, {200, 60, 255}};
  int sweep = (int)((t_ms_ / 25) % (2 * FACE - 1));  // laeuft von der hoechsten zur tiefsten Ecke
  for (int face = 0; face < FACES; face++) {
    // Beschriftung nach Kettenposition vom ESP aus: A = erstes Panel am ESP (Farbe rot), F = sechstes (violett)
    const int pos = chain_len_ > 0 ? chain_position(face, chain_len_, true) : face;
    const Rgb fc = kFace[pos];
    for (int u = 0; u < FACE; u++)
      for (int v = 0; v < FACE; v++) {
        float t = (u + v) / 126.0f;  // 0 an der hoechsten Ecke, 1 an der tiefsten
        float a = 0.5f * (1.0f - t) + 0.05f;
        float rr = fc.r * a * 0.6f, gg = fc.g * a * 0.6f, bb = fc.b * a * 0.6f;
        if (u == 0 || v == 0 || u == FACE - 1 || v == FACE - 1) { rr = fc.r * 0.5f; gg = fc.g * 0.5f; bb = fc.b * 0.5f; }
        if (u + v == sweep) { rr = 255; gg = 255; bb = 255; }  // Fall-Linie
        f.set_canon(face, lay_.up_corner[face], u, v, {clamp8(rr), clamp8(gg), clamp8(bb)});
      }
    // Hoechste Ecke: weisser Block
    for (int u = 0; u < 5; u++)
      for (int v = 0; v < 5; v++) f.set_canon(face, lay_.up_corner[face], u, v, {255, 255, 255});
    // Panelbuchstabe A..F gross in der Mitte, in Panel-Koordinaten (nicht gedreht mit up_corner), 8x vergroessert (24x40 Pixel)
    for (int row = 0; row < 5; row++)
      for (int col = 0; col < 3; col++)
        if ((kLetter[pos][row] >> (2 - col)) & 1)
          for (int dy = 0; dy < 8; dy++)
            for (int dx = 0; dx < 8; dx++) f.set_phys(face, 20 + col * 8 + dx, 12 + row * 8 + dy, {255, 255, 255});
    // Panel-Ecken (unabhaengig von up_corner, in Panel-Koordinaten): Ecke 0 (oben links) = 1 Punkt, 1 (oben rechts) = 2,
    // 2 (unten rechts) = 3, 3 (unten links) = 4 Punkte in Cyan. Die Zahl an der Ecke, die auf dem Wuerfel OBEN liegt,
    // minus 1 ist der Wert fuer kLayout.up_corner[Panel].
    for (int c = 0; c < 4; c++) {
      int cx = (c == 1 || c == 2) ? FACE - 1 : 0, cy = c >= 2 ? FACE - 1 : 0;
      int sx = cx ? -1 : 1, sy = cy ? -1 : 1;
      for (int k = 0; k <= c; k++) {
        int x = cx + sx * (8 + 3 * k), y = cy + sy * 2;
        f.set_phys(face, x, y, {0, 255, 255});
        f.set_phys(face, x, y + sy, {0, 255, 255});
      }
    }
  }
}

}  // namespace cube
