#include "patterns.h"

#include <algorithm>
#include <cmath>

namespace cube {

namespace {

constexpr float kTwoPi = 6.28318530718f;

struct Stop { int idx; uint8_t r, g, b; };

// Farbverlauf aus Stuetzstellen (idx 0..255, wird linear gemischt). Ist cyclic gesetzt, geht der letzte Wert wieder in den ersten ueber.
template <class P>
void build_pal(P &pal, const Stop *s, int n, bool cyclic) {
  for (int i = 0; i < 256; i++) {
    int a = 0;
    while (a + 1 < n && s[a + 1].idx <= i) a++;
    Stop lo = s[a], hi = (a + 1 < n) ? s[a + 1] : (cyclic ? Stop{256, s[0].r, s[0].g, s[0].b} : s[a]);
    float f = hi.idx > lo.idx ? (float)(i - lo.idx) / (float)(hi.idx - lo.idx) : 0.0f;
    pal.c[i][0] = (uint8_t)(lo.r + (hi.r - lo.r) * f + 0.5f);
    pal.c[i][1] = (uint8_t)(lo.g + (hi.g - lo.g) * f + 0.5f);
    pal.c[i][2] = (uint8_t)(lo.b + (hi.b - lo.b) * f + 0.5f);
  }
}

// Phasen in Umdrehungen als 16.16-Festkomma (uint32 mit Ueberlauf = Modulo einer Umdrehung)
inline uint32_t turns_to_u32(float turns) { return (uint32_t)(int32_t)std::lround(turns * 65536.0f); }

struct Lin {  // lineare Form a.p auf einer Flaeche: c + au*u + av*v
  float c, au, av;
};

inline float dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// Schnelle Naeherungen: Der ESP32-S3 hat keine Hardware-Division, -Wurzel oder -Abrundung, sqrtf/divf/floorf kosten je 100+ Takte.
// Bitrechnung als Startwert plus Newton-Schritte; Fehler unter 1e-5 (Wurzel) bzw. 3e-4 (Kehrwert), weit unter dem, was man sieht.
inline float fast_rsqrt(float x) {
  union { float f; uint32_t i; } u = {x};
  u.i = 0x5f3759dfu - (u.i >> 1);
  float y = u.f;
  y = y * (1.5f - 0.5f * x * y * y);
  y = y * (1.5f - 0.5f * x * y * y);
  return y;
}
inline float fast_sqrt(float x) { return x > 0.0f ? x * fast_rsqrt(x) : 0.0f; }
inline float fast_rcp(float x) {  // nur fuer x > 0
  union { float f; uint32_t i; } u = {x};
  u.i = 0x7EF311C7u - u.i;
  float y = u.f;
  y = y * (2.0f - x * y);
  y = y * (2.0f - x * y);
  return y;
}
// Abrunden fuer Werte > -64 ohne floorf
inline float fast_floor(float x) { return (float)((int)(x + 64.0f) - 64); }

}  // namespace

const char *Patterns::kind_name(int k) {
  static const char *const n[KINDS] = {"Plasma", "Tropfen", "Lava", "Aurora", "Gitter"};
  return n[(k % KINDS + KINDS) % KINDS];
}

Patterns::Patterns(const CubeLayout &layout, uint32_t seed) : lay_(layout), rng_(seed * 2654435761U + 777U) {
  if (rng_ == 0) rng_ = 1;
  make_panel_maps(layout, pm_);
  CubeGeom geom;
  for (int f = 0; f < 6; f++) {
    double a[3], b[3], c[3];
    geom.pixel_pos(f, 0, 0, a);
    geom.pixel_pos(f, 1, 0, b);
    geom.pixel_pos(f, 0, 1, c);
    for (int i = 0; i < 3; i++) {
      g_[f].p0[i] = (float)a[i];
      g_[f].ru[i] = (float)(b[i] - a[i]);
      g_[f].rv[i] = (float)(c[i] - a[i]);
    }
  }
  for (int i = 0; i < 1024; i++) sin_[i] = std::sin(kTwoPi * (float)i / 1024.0f);
  for (int i = 0; i < 256; i++) { float x = (float)i / 64.0f; gauss_[i] = std::exp(-x * x); }  // Index = |x| * 64, x bis 4
  static const Stop rainbow[] = {{0, 255, 40, 70}, {43, 255, 200, 0}, {85, 40, 255, 60}, {128, 0, 230, 255}, {170, 60, 70, 255}, {213, 230, 40, 255}};
  build_pal(pal_rainbow_, rainbow, 6, true);
  static const Stop lava[] = {{0, 6, 0, 18}, {40, 70, 0, 90}, {90, 210, 20, 60}, {130, 255, 100, 20}, {190, 255, 200, 60}, {255, 255, 255, 220}};
  build_pal(pal_lava_, lava, 6, false);
  static const Stop aur[] = {{0, 30, 255, 120}, {85, 0, 200, 255}, {170, 170, 60, 255}};
  build_pal(pal_aurora_, aur, 3, true);
  static const Stop neon[] = {{0, 0, 255, 255}, {85, 255, 0, 200}, {170, 90, 60, 255}};
  build_pal(pal_neon_, neon, 3, true);
}

uint32_t Patterns::rbits() {
  rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
  return rng_;
}
float Patterns::rnd() { return (rbits() & 0xFFFFFF) / 16777216.0f; }

void Patterns::set_kind(int k) {
  kind_ = (k % KINDS + KINDS) % KINDS;
  kind_t_ = 0;
  for (Drop &d : drops_) d.on = false;
  spawn_ = 0;
}

bool Patterns::next_step() {
  if (kind_ + 1 < KINDS) { set_kind(kind_ + 1); return true; }
  set_kind(0);  // beim naechsten Betreten wieder bei Plasma anfangen
  return false;
}

void Patterns::update(uint32_t dt_ms) {
  float dt = dt_ms * 0.001f;
  t_ += dt;
  kind_t_ += dt;
  if (kind_t_ > kAutoSecs) set_kind(kind_ + 1);
  if (kind_ == Drops) {
    for (Drop &d : drops_) if (d.on) { d.age += dt; if (d.age > d.life) d.on = false; }
    spawn_ -= dt;
    if (spawn_ <= 0) {
      spawn_ = 0.35f + rnd() * 0.7f;
      for (Drop &d : drops_) {
        if (d.on) continue;
        int f = (int)(rbits() % 6);
        float u = 4 + rnd() * 55, v = 4 + rnd() * 55;
        for (int i = 0; i < 3; i++) d.pos[i] = g_[f].p0[i] + u * g_[f].ru[i] + v * g_[f].rv[i];
        d.on = true; d.age = 0; d.life = 4.0f + rnd() * 1.5f; d.hue = (uint8_t)(rbits() & 255);
        break;
      }
    }
  }
}

void Patterns::radial(int face, const float s[3], Rad &r) const {
  const FaceGeo &g = g_[face];
  float w0[3] = {g.p0[0] - s[0], g.p0[1] - s[1], g.p0[2] - s[2]};
  r.c = dot3(w0, w0);
  float au = 2 * dot3(w0, g.ru), av = 2 * dot3(w0, g.rv), uu = dot3(g.ru, g.ru), vv = dot3(g.rv, g.rv);
  for (int i = 0; i < FACE; i++) { r.tu[i] = au * i + uu * i * i; r.tv[i] = av * i + vv * i * i; }
}

// Schleifenrahmen: ruft body(u, v, p) fuer jedes Pixel einer Flaeche; die innere Schleife laeuft entlang der Bildzeile
#define PATTERN_FACE_LOOP(MAP, ...)                                                 \
  do {                                                                               \
    if (std::abs((MAP).du) <= std::abs((MAP).dv)) {                                  \
      for (int v = 0; v < FACE; v++) {                                               \
        uint8_t *p = out + (MAP).base + v * (MAP).dv;                                \
        for (int u = 0; u < FACE; u++, p += (MAP).du) { __VA_ARGS__ }                       \
      }                                                                              \
    } else {                                                                         \
      for (int u = 0; u < FACE; u++) {                                               \
        uint8_t *p = out + (MAP).base + u * (MAP).du;                                \
        for (int v = 0; v < FACE; v++, p += (MAP).dv) { __VA_ARGS__ }                       \
      }                                                                              \
    }                                                                                \
  } while (0)

static inline uint8_t to8(float x) { return x <= 0 ? 0 : (x >= 255 ? 255 : (uint8_t)x); }

// ------------------------------------------------------------------- Plasma
void Patterns::render_plasma(Frame &f) {
  uint8_t *out = f.raw();
  const float t = (float)t_;
  // vier ebene Wellen: Richtung (nicht normiert), Wellenzahl (Umdrehungen je Einheit), Geschwindigkeit (Umdrehungen/s)
  struct W { float n[3]; float k, w; };
  static const W waves[4] = {{{1.0f, 0.35f, -0.25f}, 0.62f, 0.070f}, {{-0.3f, 1.0f, 0.5f}, 0.85f, -0.095f},
                             {{0.4f, -0.5f, 1.0f}, 0.50f, 0.055f}, {{-1.0f, -0.6f, 0.45f}, 1.05f, -0.120f}};
  // zwei Kugelwellen von Mittelpunkten, die im Wuerfel kreisen
  float cen[2][3] = {{1.1f * std::sin(0.23f * t), 1.1f * std::sin(0.31f * t + 1.0f), 1.1f * std::sin(0.17f * t + 2.0f)},
                     {1.1f * std::sin(0.19f * t + 3.0f), 1.1f * std::sin(0.27f * t + 0.5f), 1.1f * std::sin(0.13f * t + 4.0f)}};
  const float rk[2] = {0.70f, 0.52f}, rw[2] = {0.10f, -0.08f};
  const int shift = (int)(t * 9.0f);
  for (int fc = 0; fc < 6; fc++) {
    const FaceGeo &g = g_[fc];
    uint32_t base[4], pu[4][FACE], pv[4][FACE];
    for (int w = 0; w < 4; w++) {
      float nl = std::sqrt(dot3(waves[w].n, waves[w].n));
      float n[3] = {waves[w].n[0] / nl, waves[w].n[1] / nl, waves[w].n[2] / nl};
      Lin l = {dot3(n, g.p0), dot3(n, g.ru), dot3(n, g.rv)};
      float k = waves[w].k;
      base[w] = turns_to_u32(std::fmod(k * l.c + waves[w].w * t, 1.0f));
      for (int i = 0; i < FACE; i++) { pu[w][i] = turns_to_u32(k * l.au * i); pv[w][i] = turns_to_u32(k * l.av * i); }
    }
    Rad rad[2];
    uint32_t roff[2];
    for (int j = 0; j < 2; j++) { radial(fc, cen[j], rad[j]); roff[j] = turns_to_u32(std::fmod(-rw[j] * t, 1.0f)); }
    const PanelMap &m = pm_[fc];
    PATTERN_FACE_LOOP(m, {
      float s = 0;
      for (int w = 0; w < 4; w++) s += sin_[((base[w] + pu[w][u] + pv[w][v]) >> 6) & 1023];
      float r = 0;
      for (int j = 0; j < 2; j++) {
        float d = fast_sqrt(rad[j].c + rad[j].tu[u] + rad[j].tv[v]);
        r += sin_[((uint32_t)(int32_t)(d * rk[j] * 65536.0f) + roff[j]) >> 6 & 1023];
      }
      float val = s * 0.18f + r * 0.22f;  // grob -1..1
      const uint8_t *c = pal_rainbow_.c[((int)(val * 150.0f + 128.0f) + shift) & 255];
      float br = 0.62f + 0.38f * std::max(-1.0f, std::min(1.0f, r * 0.55f - s * 0.12f));  // Helligkeit schwankt: Tiefe, weniger Strom
      p[0] = to8(c[0] * br); p[1] = to8(c[1] * br); p[2] = to8(c[2] * br);
    });
  }
}

// ------------------------------------------------------------------- Tropfen
void Patterns::render_drops(Frame &f) {
  uint8_t *out = f.raw();
  const float speed = 0.75f;
  for (int fc = 0; fc < 6; fc++) {
    Rad rad[6];
    float lo2[6], hi2[6], rr[6], amp[6];
    int n = 0;
    int slot[6];
    for (int i = 0; i < 6; i++) {
      const Drop &d = drops_[i];
      if (!d.on) continue;
      float r = speed * d.age;
      float a = 1.0f - d.age / d.life;
      radial(fc, d.pos, rad[n]);
      float lo = std::max(0.0f, r - 0.55f), hi = r + 0.30f;
      lo2[n] = lo * lo; hi2[n] = hi * hi; rr[n] = r; amp[n] = a * std::sqrt(a); slot[n] = i;
      n++;
    }
    const PanelMap &m = pm_[fc];
    PATTERN_FACE_LOOP(m, {
      float R = 0, G = 0, B = 6;  // sehr dunkles Blau als Grund
      for (int j = 0; j < n; j++) {
        float d2 = rad[j].c + rad[j].tu[u] + rad[j].tv[v];
        if (d2 < lo2[j] || d2 > hi2[j]) continue;
        float d = fast_sqrt(d2);
        int i1 = (int)(std::fabs(d - rr[j]) * 640.0f);          // x = |d-r|/0.1, Index = x*64
        int i2 = (int)(std::fabs(d - rr[j] + 0.24f) * 640.0f);  // zweiter, schwaecherer Ring dahinter
        float val = ((i1 < 256 ? gauss_[i1] : 0.0f) + (i2 < 256 ? 0.5f * gauss_[i2] : 0.0f)) * amp[j];
        const uint8_t *c = pal_rainbow_.c[drops_[slot[j]].hue];
        R += c[0] * val; G += c[1] * val; B += c[2] * val;
      }
      p[0] = to8(R); p[1] = to8(G); p[2] = to8(B);
    });
  }
}

// ------------------------------------------------------------------- Lava
void Patterns::render_lava(Frame &f) {
  uint8_t *out = f.raw();
  const float t = (float)t_;
  constexpr int N = 4;
  struct B { float fx, fy, fz, px, py, pz, amp, r; };
  static const B blobs[N] = {{0.31f, 0.23f, 0.17f, 0.0f, 1.0f, 2.0f, 1.05f, 0.62f}, {0.19f, 0.29f, 0.37f, 2.5f, 0.3f, 4.0f, 1.0f, 0.55f},
                             {0.27f, 0.13f, 0.33f, 4.1f, 5.0f, 0.7f, 1.1f, 0.68f}, {0.15f, 0.35f, 0.21f, 1.3f, 3.3f, 5.5f, 1.0f, 0.5f}};
  float cen[N][3], r2[N];
  for (int j = 0; j < N; j++) {
    cen[j][0] = blobs[j].amp * std::sin(blobs[j].fx * t + blobs[j].px);
    cen[j][1] = blobs[j].amp * std::sin(blobs[j].fy * t + blobs[j].py);
    cen[j][2] = blobs[j].amp * std::sin(blobs[j].fz * t + blobs[j].pz);
    r2[j] = blobs[j].r * blobs[j].r;
  }
  for (int fc = 0; fc < 6; fc++) {
    Rad rad[N];
    for (int j = 0; j < N; j++) radial(fc, cen[j], rad[j]);
    const PanelMap &m = pm_[fc];
    PATTERN_FACE_LOOP(m, {
      float F = 0;
      for (int j = 0; j < N; j++) F += r2[j] * fast_rcp(rad[j].c + rad[j].tu[u] + rad[j].tv[v] + 0.03f);
      int idx = (int)(F * 90.0f);
      const uint8_t *c = pal_lava_.c[idx > 255 ? 255 : idx];
      p[0] = c[0]; p[1] = c[1]; p[2] = c[2];
    });
  }
}

// ------------------------------------------------------------------- Aurora
void Patterns::render_aurora(Frame &f) {
  uint8_t *out = f.raw();
  const float t = (float)t_;
  static const float inv3 = 0.57735027f;
  const float nh[3] = {inv3, inv3, inv3};
  struct W { float n[3]; float k, w; };
  static const W waves[3] = {{{0.8f, -0.4f, 0.45f}, 0.55f, 0.045f}, {{-0.35f, 0.9f, 0.3f}, 0.8f, -0.06f}, {{0.2f, 0.4f, -0.9f}, 0.35f, 0.03f}};
  for (int fc = 0; fc < 6; fc++) {
    const FaceGeo &g = g_[fc];
    Lin lh = {dot3(nh, g.p0), dot3(nh, g.ru), dot3(nh, g.rv)};
    uint32_t base[3], pu[3][FACE], pv[3][FACE];
    for (int w = 0; w < 3; w++) {
      float nl = std::sqrt(dot3(waves[w].n, waves[w].n));
      float n[3] = {waves[w].n[0] / nl, waves[w].n[1] / nl, waves[w].n[2] / nl};
      Lin l = {dot3(n, g.p0), dot3(n, g.ru), dot3(n, g.rv)};
      base[w] = turns_to_u32(std::fmod(waves[w].k * l.c + waves[w].w * t, 1.0f));
      for (int i = 0; i < FACE; i++) { pu[w][i] = turns_to_u32(waves[w].k * l.au * i); pv[w][i] = turns_to_u32(waves[w].k * l.av * i); }
    }
    const float drift = t * 0.045f;
    const PanelMap &m = pm_[fc];
    PATTERN_FACE_LOOP(m, {
      float h = lh.c + lh.au * u + lh.av * v;  // Hoehe entlang der Raumdiagonale, -1.73..1.73
      float s0 = sin_[((base[0] + pu[0][u] + pv[0][v]) >> 6) & 1023];
      float s1 = sin_[((base[1] + pu[1][u] + pv[1][v]) >> 6) & 1023];
      float s2 = sin_[((base[2] + pu[2][u] + pv[2][v]) >> 6) & 1023];
      float s = h * 1.1f + 0.34f * s0 + 0.2f * s1;  // verwehte Vorhangkoordinate
      float rb = 0.5f + 0.5f * sin_[((uint32_t)(int32_t)((s + drift) * 65536.0f) >> 6) & 1023];
      float rb2 = rb * rb;
      float I = rb2 * rb2;                              // schmale, helle Baender
      int ci = (int)((0.5f + 0.5f * s2) * 170.0f + h * 20.0f + t * 4.0f) & 255;
      const uint8_t *c = pal_aurora_.c[ci];
      float env = 0.35f + 0.65f * (0.5f + 0.5f * s1);   // Helligkeit schwankt langsam
      float k = I * env;
      p[0] = to8(3 + c[0] * k); p[1] = to8(5 + c[1] * k); p[2] = to8(12 + c[2] * k);
    });
  }
}

// ------------------------------------------------------------------- Gitter
void Patterns::render_grid(Frame &f) {
  uint8_t *out = f.raw();
  const float t = (float)t_;
  // Drehung um eine schiefe Achse (Rodrigues), dazu Verschiebung; Linien liegen auf ganzen Zahlen von q = scale * (R p) + off
  float ax[3] = {0.3f, 1.0f, 0.5f};
  float al = std::sqrt(dot3(ax, ax));
  for (float &x : ax) x /= al;
  const float th = 0.09f * t, ct = std::cos(th), st = std::sin(th);
  float R[3][3];
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 3; j++) {
      float cross = 0;  // [a]x
      if (i == 0 && j == 1) cross = -ax[2];
      if (i == 0 && j == 2) cross = ax[1];
      if (i == 1 && j == 0) cross = ax[2];
      if (i == 1 && j == 2) cross = -ax[0];
      if (i == 2 && j == 0) cross = -ax[1];
      if (i == 2 && j == 1) cross = ax[0];
      R[i][j] = ct * (i == j ? 1.0f : 0.0f) + st * cross + (1 - ct) * ax[i] * ax[j];
    }
  const float scale = 2.0f;  // Linien je Einheit (Abstand 0,5 = 16 Pixel)
  // Linien liegen auf ganzen Zahlen: die Verschiebung kann modulo 1 gerechnet werden (kleine Werte, schnelles Abrunden).
  // Der ganzzahlige Anteil geht in die Farbverschiebung ein, damit sich die Farben beim Ueberlauf nicht sprunghaft aendern.
  const float offf[3] = {0.35f * t, 0.22f * t, -0.15f * t};
  float off[3];
  int offint = 0;
  for (int a = 0; a < 3; a++) {
    float fl = std::floor(offf[a]);
    off[a] = offf[a] - fl;
    offint += (int)fl;
  }
  const int shift = (int)(t * 22.0f) + 14 * offint;
  for (int fc = 0; fc < 6; fc++) {
    const FaceGeo &g = g_[fc];
    float c[3], qu[3][FACE], qv[3][FACE];
    for (int a = 0; a < 3; a++) {
      float row[3] = {R[a][0] * scale, R[a][1] * scale, R[a][2] * scale};
      c[a] = dot3(row, g.p0) + off[a];
      float au = dot3(row, g.ru), av = dot3(row, g.rv);
      for (int i = 0; i < FACE; i++) { qu[a][i] = au * i; qv[a][i] = av * i; }
    }
    const PanelMap &m = pm_[fc];
    PATTERN_FACE_LOOP(m, {
      float q0 = c[0] + qu[0][u] + qv[0][v];
      float q1 = c[1] + qu[1][u] + qv[1][v];
      float q2 = c[2] + qu[2][u] + qv[2][v];
      float d0 = std::fabs(q0 - fast_floor(q0 + 0.5f)), d1 = std::fabs(q1 - fast_floor(q1 + 0.5f)), d2 = std::fabs(q2 - fast_floor(q2 + 0.5f));
      // Linienbreite: Gauss mit x = d / 0,07 (Tabellenindex = x * 64 = d * 914)
      float g0 = gauss_[std::min(255, (int)(d0 * 914.0f))];
      float g1 = gauss_[std::min(255, (int)(d1 * 914.0f))];
      float g2 = gauss_[std::min(255, (int)(d2 * 914.0f))];
      float glow = std::min(1.0f, g0 + g1 + g2);
      const uint8_t *col = pal_neon_.c[((int)((q0 + q1 + q2) * 14.0f) + shift) & 255];
      p[0] = to8(col[0] * glow); p[1] = to8(col[1] * glow); p[2] = to8(col[2] * glow + 2);
    });
  }
}

void Patterns::render(Frame &f) {
  switch (kind_) {
    case Plasma: render_plasma(f); break;
    case Drops: render_drops(f); break;
    case Lava: render_lava(f); break;
    case Aurora: render_aurora(f); break;
    default: render_grid(f); break;
  }
  // Ein-/Ausblenden beim Wechsel
  float fade = std::min(1.0f, std::min(kind_t_ / kFadeSecs, (kAutoSecs - kind_t_) / kFadeSecs));
  if (fade < 0.999f) {
    uint32_t k = (uint32_t)(std::max(0.0f, fade) * 256.0f);
    uint8_t *p = f.raw();
    for (int i = 0; i < W * H * 3; i++) p[i] = (uint8_t)((p[i] * k) >> 8);
  }
}

}  // namespace cube
