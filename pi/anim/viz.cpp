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
  const int fl = (int)(flash_ * 40.0f);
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
        r = 0; g = 0; bl = 0;  // Hintergrund: echtes Schwarz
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

// ------------------------------------------------------------------- Musikkreis

namespace {
void hsv_rgb(float h, float s, float v, float &r, float &g, float &b) {
  h = h - 360.0f * std::floor(h / 360.0f);
  const float hh = h / 60.0f;
  const int i = (int)hh;
  const float f = hh - i, p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
  switch (i) {
    case 0: r = v; g = t; b = p; break;
    case 1: r = q; g = v; b = p; break;
    case 2: r = p; g = v; b = t; break;
    case 3: r = p; g = q; b = v; break;
    case 4: r = t; g = p; b = v; break;
    default: r = v; g = p; b = q; break;
  }
}
constexpr float kRingMax = 29.0f;   // groesster Radius: knapp innerhalb der Flaeche (halbe Breite 32)
}  // namespace

MusicRing::MusicRing(const CubeLayout &layout) : VizBase(layout) {
  const float c = (FACE - 1) * 0.5f, inv = 0.70710678f;
  for (int v = 0; v < FACE; v++)
    for (int u = 0; u < FACE; u++) {
      const float dx = u - c, dy = v - c;
      // "unten" der Flaeche ist die Richtung (1,1) (kanonische Koordinaten); Winkel dazu, links/rechts gespiegelt
      const float along = (dx + dy) * inv, across = (dx - dy) * inv;
      const float a = std::atan2(std::fabs(across), along);   // 0 = unten, pi = oben
      ang_[(v << 6) | u] = a / 3.14159265f;
      rad_[(v << 6) | u] = std::sqrt(dx * dx + dy * dy);
    }
  for (int i = 0; i <= kBins; i++) { prof_[i] = 9.0f; pk_[i] = 9.0f; }
}

float MusicRing::radius_at(float t) const {
  t = std::max(0.0f, std::min(1.0f, t));
  const float x = t * kBins;
  const int i = std::min(kBins - 1, (int)x);
  const float f = x - i;
  return prof_[i] + (prof_[i + 1] - prof_[i]) * f;
}

void MusicRing::update(uint32_t dt_ms) {
  const float dt = dt_ms * 0.001f;
  t_ += dt;
  for (int b = 0; b < 16; b++) {
    const float v = std::max(0.0f, std::min(1.0f, in_.bands[b]));
    bar_[b] = v > bar_[b] ? bar_[b] + (v - bar_[b]) * std::min(1.0f, dt * 40.0f) : bar_[b] + (v - bar_[b]) * std::min(1.0f, dt * 8.0f);
    if (bar_[b] >= peak_[b]) { peak_[b] = bar_[b]; peak_hold_[b] = 0.3f; }
    else { peak_hold_[b] -= dt; if (peak_hold_[b] < 0) peak_[b] -= dt * 0.8f; if (peak_[b] < bar_[b]) peak_[b] = bar_[b]; }
  }
  const float lv = std::max(0.0f, std::min(1.0f, in_.level));
  lvl_ += (lv - lvl_) * std::min(1.0f, dt * (lv > lvl_ ? 25.0f : 5.0f));
  if (in_.beat_id != last_beat_) { last_beat_ = in_.beat_id; flash_ = 1; hue_ += 37; }
  flash_ *= std::exp(-dt / 0.13f);
  hue_ += dt * 18.0f;
  // Ringradius je Winkel: Grundradius atmet mit der Lautstaerke, die Baender (zwischen den Mittelpunkten weich verbunden) schlagen nach aussen aus.
  // Ohne Ton (alles 0) bleibt eine kleine ruhige Welle, damit der Ring nicht tot wirkt.
  const float r0 = 9.0f + 3.5f * lvl_ + 1.5f * flash_;
  const float quiet = 1.0f - std::min(1.0f, lvl_ * 12.0f);
  for (int i = 0; i <= kBins; i++) {
    const float t = (float)i / kBins;
    const float x = t * 15.0f;
    const int k = std::min(14, (int)x);
    float f = x - k;
    f = f * f * (3.0f - 2.0f * f);
    const float bv = bar_[k] + (bar_[k + 1] - bar_[k]) * f;
    const float pv = peak_[k] + (peak_[k + 1] - peak_[k]) * f;
    const float idle = quiet * (0.9f + 0.9f * std::sin(t_ * 1.7f + t * 9.0f));
    const float span = kRingMax - r0;
    prof_[i] = r0 + idle + span * std::min(1.0f, bv * 1.25f);
    pk_[i] = r0 + idle + span * std::min(1.0f, pv * 1.25f);
  }
}

void MusicRing::render(Frame &f) {
  uint8_t *out = f.raw();
  // Alle sechs Flaechen zeigen dasselbe Bild in kanonischen Koordinaten: einmal rechnen, sechsmal verteilen.
  static thread_local uint8_t img[FACE * FACE * 3];
  const float w = 1.5f + 1.4f * flash_;
  const float core = 0.10f + 0.5f * lvl_ + 0.5f * flash_;   // Helligkeit der Mittelscheibe
  for (int k = 0; k < FACE * FACE; k++) {
    const float t = ang_[k], r = rad_[k];
    const float x = t * kBins;
    const int i = std::min(kBins - 1, (int)x);
    const float fr = x - i;
    const float R = prof_[i] + (prof_[i + 1] - prof_[i]) * fr;
    const float P = pk_[i] + (pk_[i + 1] - pk_[i]) * fr;
    const float hue = hue_ + t * 300.0f;
    float rr, gg, bb;
    float val = 0, sat = 1;
    const float amp = std::max(0.0f, std::min(1.0f, (R - 9.0f) / (kRingMax - 9.0f)));
    if (r < R) {
      // Flaeche innen: zum Ring hin heller, in der Mitte dunkel (die Mittelscheibe pulsiert mit dem Schlag)
      const float q = r / R;
      val = 0.05f + 0.30f * q * q * q * (0.4f + 0.6f * amp);
      if (r < 5.0f) val = std::max(val, core * (1.0f - r / 5.0f));
    }
    const float d = std::fabs(r - R);
    if (d < w) {
      const float a = 1.0f - d / w;
      val = std::max(val, a * (0.75f + 0.25f * amp));
      sat = 1.0f - 0.3f * amp * a * a;   // starke Ausschlaege glaenzen weisslich
    }
    const float dp = std::fabs(r - P);
    if (dp < 0.9f && P > R + 0.8f) { val = std::max(val, 0.9f * (1.0f - dp / 0.9f)); sat = std::min(sat, 0.5f); }   // Spitzenmarke
    val = std::min(1.0f, val + 0.25f * flash_ * (d < w * 2.0f ? 1.0f : 0.0f));
    hsv_rgb(hue, sat, val, rr, gg, bb);
    img[k * 3] = clamp8((int)(rr * 255.0f)); img[k * 3 + 1] = clamp8((int)(gg * 255.0f)); img[k * 3 + 2] = clamp8((int)(bb * 255.0f));
  }
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    SKIN_FACE_LOOP(m, {
      const uint8_t *s = img + ((v << 6) | u) * 3;
      p[0] = s[0]; p[1] = s[1]; p[2] = s[2];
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
