#include "viz.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "life.h"

namespace cube {

namespace {
inline uint8_t clamp8(int v) { return v < 0 ? 0 : (v > 255 ? 255 : (uint8_t)v); }
inline uint32_t hash32(uint32_t x) {
  x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
  return x;
}
}  // namespace

VizBase::VizBase(const CubeLayout &layout) {
  make_panel_maps(layout, pm_);
  SkinGeo sk;
  const float inv = 1.0f / 1.7320508f;  // Einheitsvektor (1,1,1)/sqrt3
  for (int f = 0; f < 6; f++) {
    const SkinGeo::Face &g = sk.g[f];
    auto hgt = [&](const float v[3]) { return (v[0] + v[1] + v[2]) * inv; };
    float c = (hgt(g.p0) + 1.7320508f) / 3.4641016f * 1024.0f;
    float du = (g.ru[0] + g.ru[1] + g.ru[2]) * inv / 3.4641016f * 1024.0f;
    float dv = (g.rv[0] + g.rv[1] + g.rv[2]) * inv / 3.4641016f * 1024.0f;
    h0_[f] = (int)std::lround(c * 64.0f);  // 6 Bit Nachkomma
    hu_[f] = (int)std::lround(du * 64.0f);
    hv_[f] = (int)std::lround(dv * 64.0f);
  }
}

// ------------------------------------------------------------------- Musik

MusicViz::MusicViz(const CubeLayout &layout) : VizBase(layout) {
  band_ = (uint8_t *)life_alloc(SkinGeo::CELLS, false);
  SkinGeo sk;
  const float e1[3] = {0.70710678f, -0.70710678f, 0.0f}, e2[3] = {0.40824829f, 0.40824829f, -0.81649658f};
  if (band_)
    for (int c = 0; c < SkinGeo::CELLS; c++) {
      float p[3];
      sk.cell_pos(c, p);
      float x = SkinGeo::dot(p, e1), y = SkinGeo::dot(p, e2);
      float a = std::atan2(y, x);  // -pi..pi
      float t = std::fabs(a) / 3.14159265f;  // 0..1, gespiegelt
      int b = (int)(t * 16.0f);
      band_[c] = (uint8_t)(b > 15 ? 15 : b);
    }
  static const ColorStop st[] = {{0, 20, 60, 255}, {70, 0, 220, 200}, {130, 60, 255, 60}, {190, 255, 230, 20}, {255, 255, 40, 40}};
  build_palette(pal_, st, 5, false);
}

MusicViz::~MusicViz() { life_free(band_); }

void MusicViz::update(uint32_t dt_ms) {
  float dt = dt_ms * 0.001f;
  t_ += dt;
  for (int b = 0; b < 16; b++) {
    float v = in_.bands[b];
    // Balken: schneller Anstieg, weicher Abfall
    bar_[b] = v > bar_[b] ? bar_[b] + (v - bar_[b]) * std::min(1.0f, dt * 40.0f) : bar_[b] + (v - bar_[b]) * std::min(1.0f, dt * 9.0f);
    if (bar_[b] >= peak_[b]) { peak_[b] = bar_[b]; peak_hold_[b] = 0.35f; }
    else { peak_hold_[b] -= dt; if (peak_hold_[b] < 0) peak_[b] -= dt * 0.7f; if (peak_[b] < bar_[b]) peak_[b] = bar_[b]; }
  }
  if (in_.beat_id != last_beat_) { last_beat_ = in_.beat_id; ring_ = 0; flash_ = 1; hue_ += 37; }
  ring_ += dt * 2.6f;
  flash_ *= std::exp(-dt / 0.12f);
}

void MusicViz::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!band_) return;
  // Balkenhoehe als Fixpunkt (0..1024, 6 Bit Nachkomma)
  int barh[16], peakh[16];
  for (int b = 0; b < 16; b++) {
    // Balken reichen von der unteren Ecke bis ca. 85 % der Hoehe
    barh[b] = (int)(bar_[b] * 0.85f * 1024.0f * 64.0f) + 3 * 64;
    peakh[b] = (int)(peak_[b] * 0.85f * 1024.0f * 64.0f) + 3 * 64;
  }
  const int ringh = (int)(ring_ * 0.9f * 1024.0f * 64.0f);
  const int ringw = 28 * 64;
  const int fl = (int)(flash_ * 40.0f), lv = (int)(in_.level * 14.0f);
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const uint8_t *bn = band_ + (fc << 12);
    const int h0 = h0_[fc], hu = hu_[fc], hv = hv_[fc];
    SKIN_FACE_LOOP(m, {
      int k = (v << 6) | u;
      int b = bn[k];
      int h = h0 + hu * u + hv * v;
      int r, g, bl;
      if (h < barh[b]) {
        // Farbe nach Hoehe (blau unten ... rot oben), nach oben hin heller
        int idx = h * 256 / (1024 * 64 * 9 / 10);
        const uint8_t *c = pal_[idx > 255 ? 255 : (idx < 0 ? 0 : idx)];
        r = c[0]; g = c[1]; bl = c[2];
        // Rasterlinien zwischen den Baendern: Randpixel etwas dunkler
        if (k > 0 && (bn[k] != bn[(k + 1) & 4095] || bn[k] != bn[(k + 64) & 4095])) { r = r * 3 / 5; g = g * 3 / 5; bl = bl * 3 / 5; }
      } else {
        r = 2 + lv / 3; g = 3 + lv / 3; bl = 8 + lv;
      }
      int dp = h - peakh[b];
      if (dp > -128 && dp < 192) { r = 255; g = 255; bl = 255; }  // Spitzenmarke, ca. 3 Pixel hoch
      int dr = h - ringh;
      if (dr < 0) dr = -dr;
      if (dr < ringw) { int a = (ringw - dr) * 150 / ringw; r += a; g += a; bl += a; }
      r += fl; g += fl; bl += fl;
      p[0] = clamp8(r); p[1] = clamp8(g); p[2] = clamp8(bl);
    });
  }
}

// ------------------------------------------------------------------- Energie

EnergyViz::EnergyViz(const CubeLayout &layout) : VizBase(layout) {}

void EnergyViz::update(uint32_t dt_ms) {
  float dt = dt_ms * 0.001f;
  t_ += dt;
  float k = std::min(1.0f, dt * 3.0f);
  soc_ += (in_.soc - soc_) * k;
  pv_ += (in_.pv_w - pv_) * k;
  batt_ += (in_.batt_w - batt_) * k;
  grid_ += (in_.grid_w - grid_) * k;
  flow_ += dt * std::max(-2.0f, std::min(2.0f, batt_ / 1500.0f));  // Fliessrichtung: laden = nach oben
  tick_ += dt * 14.0f;
}

void EnergyViz::render(Frame &f) {
  uint8_t *out = f.raw();
  const float socc = std::max(0.0f, std::min(1.0f, soc_));
  const int fill = (int)(socc * 0.92f * 1024.0f * 64.0f) + 2 * 64;
  // Fuellfarbe: rot (leer) -> gelb -> gruen (voll), weich gemischt
  int fr, fg, fb;
  if (socc < 0.5f) { float t = socc / 0.5f; fr = 255; fg = (int)(60 + 170 * t); fb = 10; }
  else { float t = (socc - 0.5f) / 0.5f; fr = (int)(255 - 215 * t); fg = 230; fb = (int)(10 + 30 * t); }
  const int pv = (int)std::max(0.0f, std::min(255.0f, pv_ / 4200.0f * 255.0f));  // Dichte der Sonnenfunken 0..255
  const float ba = std::min(1.0f, std::fabs(batt_) / 2500.0f);
  const int wave_amp = (int)(ba * 60.0f);
  const int wave_ph = (int)(flow_ * 1024.0f);  // Phase des Fliessmusters
  const float gn = std::max(-1.0f, std::min(1.0f, grid_ / 3000.0f));
  const int ga = (int)(std::fabs(gn) * 255.0f);
  const int tick = (int)tick_;
  const int surf_w = 4 * 64;
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const int h0 = h0_[fc], hu = hu_[fc], hv = hv_[fc];
    const uint32_t fbase = (uint32_t)fc << 12;
    SKIN_FACE_LOOP(m, {
      int h = h0 + hu * u + hv * v;
      int hh = h >> 6;  // 0..1024
      int r, g, b;
      if (h < fill) {
        // Fluessigkeit: nach unten dunkler, Fliessmuster als sanfte Streifen in Hoehenrichtung
        int shade = 110 + (h * 90 / fill);
        int st = ((hh + wave_ph) >> 3) & 63;  // Streifenperiode 512 -> 8 Streifen
        int w = st < 32 ? st : 63 - st;
        int mod = 255 - (wave_amp * w >> 5);
        r = fr * shade * mod >> 16; g = fg * shade * mod >> 16; b = fb * shade * mod >> 16;
        int ds = fill - h;
        if (ds < surf_w) { int a = (surf_w - ds) * 130 / surf_w; r += a; g += a; b += a; }  // heller Spiegel
      } else {
        r = 1; g = 2; b = 6;
        // Sonnenfunken: zufaellig aufblitzend, Dichte nach PV-Leistung, oben im leeren Teil am dichtesten
        if (pv > 0) {
          uint32_t hsh = hash32((fbase | (uint32_t)((v << 6) | u)) * 2654435761U + (uint32_t)tick * 40503U);
          int thr = pv * (50 + (hh >> 2)) >> 12;  // je hoeher, desto mehr
          if ((int)((hsh >> 8) & 255) < thr) { r = 255; g = 210; b = 60; }
        }
      }
      // Netz: untere Ecke leuchtet rot bei Bezug, tuerkis bei Einspeisung
      if (hh < 170) {
        int a = (170 - hh) * ga / 170 * (150 + (int)(105 * std::sin(t_ * 5.0f))) >> 8;
        if (grid_ > 0) { r += a; g += a / 6; } else { g += a; b += a * 3 / 4; }
      }
      p[0] = clamp8(r); p[1] = clamp8(g); p[2] = clamp8(b);
    });
  }
}

}  // namespace cube
