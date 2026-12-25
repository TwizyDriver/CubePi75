#include "clockviz.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace cube {

namespace {

// 5x7-Schrift, Zeilen von oben nach unten, Bit 4 = linke Spalte
const uint8_t kGlyph[][7] = {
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
    {0x00, 0x00, 0x04, 0x00, 0x04, 0x00, 0x00},  // : (3 breit gedruckt)
    {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00},  // -
    {0x06, 0x09, 0x09, 0x06, 0x00, 0x00, 0x00},  // Grad
    {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E},  // C
};

int glyph_index(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  switch (c) {
    case ':': return 10;
    case '-': return 11;
    case 'o': return 12;
    case 'C': return 13;
    default: return -1;
  }
}


// Deckung (0..4) des Textes am Pixel (u,v) der Flaeche fc: vier Abtastpunkte je Pixel glaetten die schraegen Linien
int text_cover(const FaceText &t, const TextFrame &ff, int fc, int u, int v, float scale, float tw, float th) {
  const float ax = ff.ax[fc], bx = ff.bx[fc], ay = ff.ay[fc], by = ff.by[fc];
  const float X0 = ff.ox[fc] + ax * u + bx * v, Y0 = ff.oy[fc] + ay * u + by * v;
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

void FaceText::set(const char *s, bool colon_on) {
  std::memset(cols, 0, sizeof cols);
  width = 0;
  for (const char *p = s; *p && width < kMaxCols - 6; p++) {
    int g = glyph_index(*p);
    if (g < 0) continue;
    if (g == 10) {  // Doppelpunkt: 1 Spalte breit mit je einem Punkt in Zeile 2 und 4 (Rand 1 links/rechts)
      width += 1;
      if (colon_on) cols[width - 1] = (uint8_t)((1 << 2) | (1 << 4));
      width += 2;
      continue;
    }
    if (g == 12) {  // Grad: 3 Spalten
      for (int x = 0; x < 3; x++) {
        uint8_t col = 0;
        for (int y = 0; y < 3; y++) if (kGlyph[g][y] & (1 << (3 - x))) col |= (uint8_t)(1 << y);
        cols[width + x] = col;
      }
      width += 4;
      continue;
    }
    for (int x = 0; x < 5; x++) {
      uint8_t col = 0;
      for (int y = 0; y < 7; y++) if (kGlyph[g][y] & (1 << (4 - x))) col |= (uint8_t)(1 << y);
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

// ------------------------------------------------------------------- Digitaluhr

DigitalClock::DigitalClock(const CubeLayout &layout) { make_panel_maps(layout, pm_); }

void DigitalClock::update(uint32_t dt_ms) {
  (void)dt_ms;
  float s = in_.clock_s;
  int hh = (int)(s / 3600.0f) % 24, mm = (int)(s / 60.0f) % 60, ss = (int)s % 60;
  sec_ = std::fmod(s, 60.0f);
  bool colon = (ss & 1) == 0;
  int key = (hh * 60 + mm) * 2 + (colon ? 1 : 0);
  if (key != last_key_) {
    last_key_ = key;
    char buf[8];
    buf[0] = (char)('0' + hh / 10); buf[1] = (char)('0' + hh % 10); buf[2] = ':';
    buf[3] = (char)('0' + mm / 10); buf[4] = (char)('0' + mm % 10); buf[5] = 0;
    text_.set(buf, colon);
    text_.width = 27;  // Breite fest, der Doppelpunkt springt nicht
  }
  // Nachtmodus 22-6 Uhr: gedimmt und rotstichig
  float hour = s / 3600.0f;
  bright_ = (hour >= 22.0f || hour < 6.0f) ? 0.28f : 1.0f;
}

void DigitalClock::render(Frame &f) {
  uint8_t *out = f.raw();
  const float scale = 2.45f, tw = 27.0f, th = 7.0f;
  const bool night = bright_ < 0.5f;
  const int secw = (int)(tw * scale * sec_ / 60.0f);
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const float ox = ff_.ox[fc], ax = ff_.ax[fc], bx = ff_.bx[fc], oy = ff_.oy[fc], ay = ff_.ay[fc], by = ff_.by[fc];
    SKIN_FACE_LOOP(m, {
      float X = ox + ax * u + bx * v, Y = oy + ay * u + by * v;
      int bg = 6 + (int)((Y + 45.0f) * 0.12f);
      int r = 2, g = 3 + bg / 3, b = 8 + bg;
      int cv = text_cover(text_, ff_, fc, u, v, scale, tw, th);
      if (cv) { r += (150 - r) * cv / 4; g += (235 - g) * cv / 4; b += (255 - b) * cv / 4; }
      // Sekundenbalken unter dem Text
      float sy = Y / scale;
      if (sy > 5.0f && sy < 5.9f && X >= -tw * scale * 0.5f && X < -tw * scale * 0.5f + secw) { r = 40; g = 140; b = 255; }
      if (night) { r = r * 3 / 2 + 0; g = g / 3; b = b / 6; }
      r = (int)(r * bright_); g = (int)(g * bright_); b = (int)(b * bright_);
      p[0] = clamp8i(r); p[1] = clamp8i(g); p[2] = clamp8i(b);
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

WeatherViz::WeatherViz(const CubeLayout &layout, uint32_t seed) {
  (void)seed;
  make_panel_maps(layout, pm_);
  for (int i = 0; i < 256; i++) sin_[i] = std::sin(6.28318531f * i / 256.0f);
}

void WeatherViz::update(uint32_t dt_ms) {
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  t_ += dt;
  if (in_.weather != code_) { code_ = in_.weather; fade_ = 0; }
  fade_ = std::min(1.0f, fade_ + dt / 1.2f);
  int temp = (int)std::lround(in_.temp_out);
  if (temp != temp_shown_) {
    temp_shown_ = temp;
    char buf[12];
    std::snprintf(buf, sizeof buf, "%doC", temp);
    text_.set(buf);
  }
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
  // Textgroesse fuer die Temperatur
  const float tw = (float)std::max(8, text_.width), th = 7.0f;
  const float scale = std::min(3.0f, 62.0f / tw);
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
      // Temperaturschild auf den oberen Flaechen
      if (top) {
        float X = ox + ax * u + bx * v, Y = oy + ay * u + by * v;
        float fx = X / scale + tw * 0.5f, fy = Y / scale + th * 0.5f;
        if (fx > -2.0f && fx < tw + 2.0f && fy > -2.0f && fy < th + 2.0f) {
          r = r * 2 / 5; g = g * 2 / 5; b = b * 2 / 5;
          int cv = text_cover(text_, ff_, fc, u, v, scale, tw, th);
          if (cv) { r += (255 - r) * cv / 4; g += (255 - g) * cv / 4; b += (255 - b) * cv / 4; }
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
