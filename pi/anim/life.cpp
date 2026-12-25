#include "life.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#if defined(ESP_PLATFORM)
#include "esp_heap_caps.h"
#endif

namespace cube {

namespace {

constexpr float kTwoPi = 6.28318530718f;

void *xcalloc(size_t bytes, bool prefer_internal) {
#if defined(ESP_PLATFORM)
  void *p = nullptr;
  // Internen RAM nur nutzen, solange genug fuer den Rest uebrig bleibt (Puffer, Stacks)
  if (prefer_internal && heap_caps_get_free_size(MALLOC_CAP_INTERNAL) > bytes + 40000)
    p = heap_caps_calloc(1, bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!p) p = heap_caps_calloc(1, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!p) p = heap_caps_calloc(1, bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  return p;
#else
  (void)prefer_internal;
  return std::calloc(1, bytes);
#endif
}

struct Stop { int idx; uint8_t r, g, b; };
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

inline uint32_t xs(uint32_t &s) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
inline float rf(uint32_t &s) { return (xs(s) & 0xFFFFFF) / 16777216.0f; }

#define LIFE_FACE_LOOP(MAP, ...)                                                     \
  do {                                                                               \
    if (std::abs((MAP).du) <= std::abs((MAP).dv)) {                                  \
      for (int v = 0; v < FACE; v++) {                                               \
        uint8_t *p = out + (MAP).base + v * (MAP).dv;                                \
        for (int u = 0; u < FACE; u++, p += (MAP).du) { __VA_ARGS__ }                \
      }                                                                              \
    } else {                                                                         \
      for (int u = 0; u < FACE; u++) {                                               \
        uint8_t *p = out + (MAP).base + u * (MAP).du;                                \
        for (int v = 0; v < FACE; v++, p += (MAP).dv) { __VA_ARGS__ }                \
      }                                                                              \
    }                                                                                \
  } while (0)

// Bilinear von der halben Aufloesung (N=32) auf 64: Pixel u liegt bei Zellkoordinate u/2 - 0.25 (Zellmitte = ganze Zahl)
struct Up2 {
  uint8_t i0[FACE], i1[FACE], w1[FACE];  // w1 = Gewicht von i1 in 1/4
  Up2() {
    for (int u = 0; u < FACE; u++) {
      int k = u >> 1;
      int a = (u & 1) ? k : k - 1, b = (u & 1) ? k + 1 : k;
      i0[u] = (uint8_t)std::max(0, std::min(31, a));
      i1[u] = (uint8_t)std::max(0, std::min(31, b));
      w1[u] = (u & 1) ? 1 : 3;
    }
  }
};
const Up2 &up2() { static const Up2 t; return t; }

}  // namespace

void *life_alloc(size_t bytes, bool prefer_internal) { return xcalloc(bytes, prefer_internal); }
// Gemeinsamer Arbeitsspeicher der drei Animationen (immer nur eine ist aktiv). Wechselt der Besitzer, faengt die Animation neu an.
static const void *g_pool_owner = nullptr;
uint8_t *life_pool_acquire(const void *owner, bool &fresh) {
  static uint8_t *mem = nullptr;
  if (!mem) mem = (uint8_t *)xcalloc(kLifePoolBytes, true);  // intern, solange genug frei bleibt, sonst PSRAM
  fresh = (g_pool_owner != owner);
  if (fresh && mem) std::memset(mem, 0, kLifePoolBytes);
  g_pool_owner = owner;
  return mem;
}
// Der Besitzer wird an der Objektadresse erkannt. Werden Animationen dynamisch angelegt und wieder geloescht (Pi), kann eine neue
// Animation an der Adresse der vorherigen landen und deren Zustand fuer ihren eigenen halten. Vor jeder neuen Animation aufrufen.
void life_pool_reset() { g_pool_owner = nullptr; }

void life_free(void *p) {
#if defined(ESP_PLATFORM)
  heap_caps_free(p);
#else
  std::free(p);
#endif
}

void life_faces(LifeFace out[6]) {
  CubeGeom geom;
  for (int f = 0; f < 6; f++) {
    double a[3], b[3], c[3];
    geom.pixel_pos(f, 0, 0, a);
    geom.pixel_pos(f, 1, 0, b);
    geom.pixel_pos(f, 0, 1, c);
    for (int i = 0; i < 3; i++) {
      out[f].p0[i] = (float)a[i];
      out[f].ru[i] = (float)(b[i] - a[i]);
      out[f].rv[i] = (float)(c[i] - a[i]);
    }
  }
}

// ------------------------------------------------------------------- SurfaceGraph

SurfaceGraph::SurfaceGraph(int n_, float radius_cells, float rmin, float rmax) : n(n_), cells(6 * n_ * n_), radius(radius_cells) {
  LifeFace fc[6];
  life_faces(fc);
  const float s = (float)FACE / (float)n;       // Pixel je Zelle
  const float pitch = 2.0f / (float)n;          // Zellgroesse im Raum
  const float rw = radius_cells * pitch;
  float *pos = (float *)xcalloc((size_t)cells * 3 * sizeof(float), false);
  for (int f = 0; f < 6; f++)
    for (int v = 0; v < n; v++)
      for (int u = 0; u < n; u++) {
        float pu = (u + 0.5f) * s - 0.5f, pv = (v + 0.5f) * s - 0.5f;
        float *p = pos + 3 * (f * n * n + v * n + u);
        for (int i = 0; i < 3; i++) p[i] = fc[f].p0[i] + pu * fc[f].ru[i] + pv * fc[f].rv[i];
      }
  // Raumgitter fuer die Nachbarsuche
  const int G = (int)(2.0f / rw) + 3;
  auto key = [&](int ix, int iy, int iz) { return (ix * G + iy) * G + iz; };
  auto cellof = [&](float x) { int i = (int)((x + 1.0f) / rw); return std::max(0, std::min(G - 1, i)); };
  const size_t nb = (size_t)G * G * G;
  uint32_t *bstart = (uint32_t *)xcalloc((nb + 1) * sizeof(uint32_t), false);
  uint16_t *bitems = (uint16_t *)xcalloc((size_t)cells * sizeof(uint16_t), false);
  for (int i = 0; i < cells; i++) bstart[key(cellof(pos[3 * i]), cellof(pos[3 * i + 1]), cellof(pos[3 * i + 2])) + 1]++;
  for (size_t b = 0; b < nb; b++) bstart[b + 1] += bstart[b];
  {
    uint32_t *fill = (uint32_t *)xcalloc(nb * sizeof(uint32_t), false);
    for (int i = 0; i < cells; i++) {
      int k = key(cellof(pos[3 * i]), cellof(pos[3 * i + 1]), cellof(pos[3 * i + 2]));
      bitems[bstart[k] + fill[k]++] = (uint16_t)i;
    }
    life_free(fill);
  }
  off = (uint32_t *)xcalloc((size_t)(cells + 1) * sizeof(uint32_t), false);
  const float r2 = rw * rw * rmax * rmax, r2min = rw * rw * rmin * rmin;
  for (int pass = 0; pass < 2; pass++) {
    if (pass == 1) {
      idx = (uint16_t *)xcalloc((size_t)off[cells] * sizeof(uint16_t), false);
      dist = (uint8_t *)xcalloc((size_t)off[cells], false);
    }
    uint32_t fillpos = 0;
    for (int i = 0; i < cells; i++) {
      const float *pi = pos + 3 * i;
      int cx = cellof(pi[0]), cy = cellof(pi[1]), cz = cellof(pi[2]);
      uint32_t count = 0;
      for (int dx = -1; dx <= 1; dx++)
        for (int dy = -1; dy <= 1; dy++)
          for (int dz = -1; dz <= 1; dz++) {
            int x = cx + dx, y = cy + dy, z = cz + dz;
            if (x < 0 || y < 0 || z < 0 || x >= G || y >= G || z >= G) continue;
            int k = key(x, y, z);
            for (uint32_t t = bstart[k]; t < bstart[k + 1]; t++) {
              int j = bitems[t];
              if (j == i) continue;
              const float *pj = pos + 3 * j;
              float d2 = (pi[0] - pj[0]) * (pi[0] - pj[0]) + (pi[1] - pj[1]) * (pi[1] - pj[1]) + (pi[2] - pj[2]) * (pi[2] - pj[2]);
              if (d2 > r2 || d2 < r2min) continue;
              if (pass == 1) {
                idx[fillpos + count] = (uint16_t)j;
                float d = std::sqrt(d2) / rw * 255.0f;
                dist[fillpos + count] = (uint8_t)std::min(255.0f, d);
              }
              count++;
            }
          }
      if (pass == 0) off[i + 1] = off[i] + count;
      fillpos += count;
    }
  }
  life_free(pos); life_free(bstart); life_free(bitems);
}

SurfaceGraph::~SurfaceGraph() { life_free(off); life_free(idx); life_free(dist); }

// ------------------------------------------------------------------- Physarum

namespace {
constexpr float kPitch = 2.0f / 64.0f;
#ifndef PHY_SA
#define PHY_SA 0.7f
#endif
#ifndef PHY_TA
#define PHY_TA 0.35f
#endif
#ifndef PHY_JIT
#define PHY_JIT 0.3f
#endif
#ifndef PHY_SD
#define PHY_SD 9.0f
#endif
#ifndef PHY_SL
#define PHY_SL 0.85f
#endif
#ifndef PHY_DEP
#define PHY_DEP 40
#endif
#ifndef PHY_DECAY
#define PHY_DECAY 190
#endif
constexpr float kSensorAngle = PHY_SA;  // Sensorwinkel (rad), ca. 40 Grad
constexpr float kTurnAngle = PHY_TA;    // Drehung je Schritt
constexpr float kJitter = PHY_JIT;      // zufaelliges Zittern der Richtung
constexpr float kSensorDist = PHY_SD;   // Sensorabstand in Pixeln
constexpr float kStepLen = PHY_SL;      // Schrittlaenge in Pixeln
constexpr int kDeposit = PHY_DEP;
constexpr uint32_t kDecayMul = PHY_DECAY;  // (4*c + Summe der 4 Nachbarn) * kDecayMul >> 11: Unschaerfe mit etwa 7-25 % Zerfall

// h um die Flaechennormale (Achse n, Vorzeichen sn) drehen: cos c, sin s
inline void rot_about(const float h[3], int n, float sn, float c, float s, float out[3]) {
  float cr[3];
  if (n == 0) { cr[0] = 0; cr[1] = -h[2]; cr[2] = h[1]; }
  else if (n == 1) { cr[0] = h[2]; cr[1] = 0; cr[2] = -h[0]; }
  else { cr[0] = -h[1]; cr[1] = h[0]; cr[2] = 0; }
  for (int k = 0; k < 3; k++) out[k] = h[k] * c + sn * cr[k] * s;
}
}  // namespace

uint32_t Physarum::rbits() { return xs(rng_); }
float Physarum::rnd() { return (rbits() & 0xFFFFFF) / 16777216.0f; }

Physarum::Physarum(const CubeLayout &layout, uint32_t seed) : rng_(seed * 2654435761U + 99U) {
  if (rng_ == 0) rng_ = 1;
  make_panel_maps(layout, pm_);
  life_faces(g_);
  ag_ = (Agent *)xcalloc(sizeof(Agent) * kAgents, false);  // PSRAM: wird nur nacheinander gelesen
  CubeGeom geom;
  for (int f = 0; f < 6; f++)
    for (int e = 0; e < 4; e++)
      for (int p = 0; p < FACE; p++) edge_[f][e][p] = (uint16_t)geom.edge_neighbor(f, e, p);
  static const Stop st[] = {{0, 0, 0, 0}, {40, 4, 20, 60}, {95, 0, 120, 170}, {150, 40, 220, 200}, {210, 230, 250, 170}, {255, 255, 255, 235}};
  build_pal(pal_, st, 6, false);
  ensure();
}

Physarum::~Physarum() { life_free(ag_); }

bool Physarum::ensure() {
  bool fresh;
  uint8_t *m = life_pool_acquire(this, fresh);
  if (!m || !ag_) return false;
  trail_ = m;
  if (fresh) reseed();
  return true;
}

void Physarum::reseed() {
  if (!trail_ || !ag_) return;
  std::memset(trail_, 0, CELLS);
  steps_since_seed_ = 0;
  for (int i = 0; i < kAgents; i++) respawn(ag_[i], 3, 58);
}

void Physarum::respawn(Agent &a, int margin, int span) {
  a.face = (int8_t)(rbits() % 6);
  const LifeFace &g = g_[(int)a.face];
  float u = margin + rnd() * span, v = margin + rnd() * span;
  for (int k = 0; k < 3; k++) a.p[k] = g.p0[k] + u * g.ru[k] + v * g.rv[k];
  int n = a.face % 3;
  float t[3] = {rnd() - 0.5f, rnd() - 0.5f, rnd() - 0.5f};
  t[n] = 0;
  float l2 = t[0] * t[0] + t[1] * t[1] + t[2] * t[2] + 1e-9f;
  float inv = 1.0f / std::sqrt(l2);
  for (int k = 0; k < 3; k++) a.h[k] = t[k] * inv;
}

void Physarum::settle(float p[3], float h[3], int &face) const {
  for (int it = 0; it < 2; it++) {
    int n = face % 3;
    float sn = face < 3 ? 1.0f : -1.0f;
    bool moved = false;
    for (int a = 0; a < 3; a++) {
      if (a == n) continue;
      if (p[a] > 1.0f || p[a] < -1.0f) {
        float s = p[a] > 0 ? 1.0f : -1.0f;
        float dl = std::fabs(p[a]) - 1.0f;
        float ho = std::fabs(h[a]);  // Anteil der Bewegung ueber die Kante, danach laeuft er auf der neuen Flaeche von der Kante weg
        p[a] = s;
        p[n] = sn * (1.0f - dl);
        h[a] = 0;
        h[n] = -sn * ho;
        face = a + (s > 0 ? 0 : 3);
        moved = true;
        break;
      }
    }
    if (!moved) break;
  }
}

int Physarum::cell_of(const float p[3], int face) const {
  const LifeFace &g = g_[face];
  float dx = p[0] - g.p0[0], dy = p[1] - g.p0[1], dz = p[2] - g.p0[2];
  const float inv = 1.0f / (kPitch * kPitch);
  float fu = (dx * g.ru[0] + dy * g.ru[1] + dz * g.ru[2]) * inv;
  float fv = (dx * g.rv[0] + dy * g.rv[1] + dz * g.rv[2]) * inv;
  int u = (int)(fu + 64.5f) - 64, v = (int)(fv + 64.5f) - 64;  // Runden ohne floorf (auf dem ESP langsam)
  u = u < 0 ? 0 : (u > FACE - 1 ? FACE - 1 : u);
  v = v < 0 ? 0 : (v > FACE - 1 ? FACE - 1 : v);
  return (face << 12) | (v << 6) | u;
}

void Physarum::step() {
  if (!ensure()) return;
  static const float cS = std::cos(kSensorAngle), sS = std::sin(kSensorAngle);
  const float sd = kSensorDist * kPitch, sl = kStepLen * kPitch;
  for (int i = 0; i < kAgents; i++) {
    Agent &a = ag_[i];
    const int n = a.face % 3;
    const float sn = a.face < 3 ? 1.0f : -1.0f;
    float F, FL, FR;
    {
      float q[3] = {a.p[0] + a.h[0] * sd, a.p[1] + a.h[1] * sd, a.p[2] + a.h[2] * sd};
      float hh[3] = {a.h[0], a.h[1], a.h[2]};
      int f2 = a.face;
      settle(q, hh, f2);
      F = trail_[cell_of(q, f2)];
    }
    {
      float d[3];
      rot_about(a.h, n, sn, cS, sS, d);
      float q[3] = {a.p[0] + d[0] * sd, a.p[1] + d[1] * sd, a.p[2] + d[2] * sd};
      int f2 = a.face;
      settle(q, d, f2);
      FL = trail_[cell_of(q, f2)];
    }
    {
      float d[3];
      rot_about(a.h, n, sn, cS, -sS, d);
      float q[3] = {a.p[0] + d[0] * sd, a.p[1] + d[1] * sd, a.p[2] + d[2] * sd};
      int f2 = a.face;
      settle(q, d, f2);
      FR = trail_[cell_of(q, f2)];
    }
    float turn = 0;
    if (F > FL && F > FR) turn = 0;
    else if (F < FL && F < FR) turn = (rbits() & 1) ? 1.0f : -1.0f;
    else if (FL < FR) turn = -1.0f;
    else if (FR < FL) turn = 1.0f;
    {
      // Drehwinkel: Lenkung nach den Sensoren plus kleines Zittern (verhindert, dass alle Agenten in einer Linie verklumpen)
      float phi = turn * kTurnAngle + (rnd() - 0.5f) * kJitter;
      float p2 = phi * phi;
      float c = 1.0f - p2 * 0.5f + p2 * p2 * (1.0f / 24.0f), s = phi * (1.0f - p2 * (1.0f / 6.0f));
      float d[3];
      rot_about(a.h, n, sn, c, s, d);
      float l2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
      float k = 1.5f - 0.5f * l2;  // Normieren ohne Wurzel und Division (l2 ist fast 1)
      for (int m = 0; m < 3; m++) a.h[m] = d[m] * k;
    }
    for (int k = 0; k < 3; k++) a.p[k] += a.h[k] * sl;
    int f = a.face;
    settle(a.p, a.h, f);
    a.face = (int8_t)f;
    // Zahlendrift abfangen: auf der Flaechenebene bleiben, h in der Ebene und (fast) normiert
    int nn = f % 3;
    a.p[nn] = f < 3 ? 1.0f : -1.0f;
    a.h[nn] = 0;
    float l2 = a.h[0] * a.h[0] + a.h[1] * a.h[1] + a.h[2] * a.h[2];
    if (l2 < 1e-4f) { a.h[(nn + 1) % 3] = 1.0f; l2 = 1.0f; }
    float k = 1.5f - 0.5f * l2;
    if (l2 > 1.3f || l2 < 0.7f) k = 1.0f / std::sqrt(l2);  // nur nach Kantenspruengen mit Rundungsfehlern
    for (int m = 0; m < 3; m++) a.h[m] *= k;
    int c = cell_of(a.p, f);
    int t = trail_[c] + kDeposit;
    trail_[c] = (uint8_t)(t > 255 ? 255 : t);
  }
  // Unschaerfe und Zerfall ueber die vier Nachbarn (ueber die Kanten hinweg), an Ort und Stelle: ein Zeilenpuffer haelt die alten Werte
  for (int f = 0; f < 6; f++) {
    uint8_t *t = trail_ + (f << 12);
    uint8_t prev[FACE], cur[FACE];
    for (int v = 0; v < FACE; v++) {
      std::memcpy(cur, t + (v << 6), FACE);
      for (int u = 0; u < FACE; u++) {
        int i = (v << 6) | u;
        int l = u > 0 ? cur[u - 1] : trail_[edge_[f][2][v]];
        int r = u < FACE - 1 ? cur[u + 1] : trail_[edge_[f][0][v]];
        int up = v > 0 ? prev[u] : trail_[edge_[f][3][u]];
        int dn = v < FACE - 1 ? t[i + FACE] : trail_[edge_[f][1][u]];
        uint32_t sum = 4u * cur[u] + (uint32_t)(l + r + up + dn);
        t[i] = (uint8_t)((sum * kDecayMul) >> 11);
      }
      std::memcpy(prev, cur, FACE);
    }
  }
  steps_since_seed_++;
  // Das Netz soll sich ab und zu umbauen: alle 6 Schritte werden einige Agenten an neue Orte gesetzt, sie ziehen neue Adern
  if ((steps_since_seed_ % 6) == 0)
    for (int r = 0; r < 24; r++) respawn(ag_[rbits() % kAgents], 2, 60);
}

void Physarum::update(uint32_t dt_ms) {
  if (!ensure()) return;
  t_ms_ += dt_ms;
  acc_ms_ += dt_ms;
  int guard = 0;
  while (acc_ms_ >= kStepMs && guard < 2) { acc_ms_ -= kStepMs; step(); guard++; }
  if (acc_ms_ > 4 * kStepMs) acc_ms_ = 0;
  if (steps_since_seed_ > 30 * 60 * 3) reseed();  // alle 3 Minuten neu starten, damit es nicht erstarrt
}

void Physarum::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!ensure()) return;
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const uint8_t *t = trail_ + (fc << 12);
    LIFE_FACE_LOOP(m, {
      int tv = t[(v << 6) | u];
      tv += tv >> 1;
      const uint8_t *c = pal_.c[tv > 255 ? 255 : tv];
      p[0] = c[0]; p[1] = c[1]; p[2] = c[2];
    });
  }
}

// ------------------------------------------------------------------- Lenia

uint32_t Lenia::rbits() { return xs(rng_); }
float Lenia::rnd() { return (rbits() & 0xFFFFFF) / 16777216.0f; }

Lenia::Lenia(const CubeLayout &layout, uint32_t seed) : graph(N, kRadius, 0.17f, 0.88f), rng_(seed * 2654435761U + 55U) {
  if (rng_ == 0) rng_ = 1;
  make_panel_maps(layout, pm_);
  invnorm_ = (float *)xcalloc(CELLS * sizeof(float), false);
  // Kernelgewichte (Ringkern) in 8 Bit; Randbereiche (Gewicht < 3 %) sind im Graphen schon weggelassen
  for (int i = 0; i < 256; i++) {
    float r = std::min(0.999f, (i + 0.5f) / 255.0f);
    kern_[i] = (uint8_t)(255.0f * std::exp(4.0f - 4.0f / (4.0f * r * (1.0f - r))) + 0.5f);
  }
  for (int i = 0; i < CELLS; i++) {
    uint32_t s = 0;
    for (uint32_t k = graph.off[i]; k < graph.off[i + 1]; k++) s += kern_[graph.dist[k]];
    invnorm_[i] = s > 0 ? 1023.0f / ((float)s * 65535.0f) : 0.0f;  // Summe -> Index 0..1023 der Wachstumstabelle
  }
  rebuild_growth();
  static const Stop st[] = {{0, 0, 0, 0}, {50, 10, 20, 90}, {110, 0, 150, 190}, {170, 120, 230, 190}, {220, 255, 230, 150}, {255, 255, 255, 240}};
  build_pal(pal_, st, 6, false);
  ensure();
}

Lenia::~Lenia() { life_free(invnorm_); }

void Lenia::rebuild_growth() {
  for (int i = 0; i < 1024; i++) {
    float U = (float)i / 1023.0f;
    float g = 2.0f * std::exp(-0.5f * ((U - mu) / sigma) * ((U - mu) / sigma)) - 1.0f;
    growth_[i] = (int16_t)std::lround(dt * g * 65535.0f);
  }
}

bool Lenia::ensure() {
  bool fresh;
  uint8_t *m = life_pool_acquire(this, fresh);
  if (!m) return false;
  if (fresh) flip_ = false;
  uint16_t *base = (uint16_t *)m;
  a_ = flip_ ? base + CELLS : base;
  b_ = flip_ ? base : base + CELLS;
  if (fresh) reseed(10);
  return true;
}

void Lenia::reseed(int blobs) {
  if (!a_) return;
  // Glatte Flecken (Gauss-Form): aus rauschigen Keimen wuerde nur ein dichtes Punktgitter entstehen
  for (int b = 0; b < blobs; b++) {
    int c = (int)(rbits() % CELLS);
    float amp = 0.7f + 0.3f * rnd();
    a_[c] = (uint16_t)std::max<int>(a_[c], (int)(amp * 65535.0f));
    for (uint32_t k = graph.off[c]; k < graph.off[c + 1]; k++) {
      int j = graph.idx[k];
      float r = graph.dist[k] / 255.0f;
      a_[j] = (uint16_t)std::max<int>(a_[j], (int)(amp * std::exp(-3.5f * r * r) * 65535.0f));
    }
  }
  since_seed_ms_ = 0;
}

float Lenia::mean() {
  if (!ensure()) return 0;
  uint64_t s = 0;
  for (int i = 0; i < CELLS; i++) s += a_[i];
  return (float)((double)s / 65535.0 / CELLS);
}

void Lenia::step() {
  if (!ensure()) return;
  const uint32_t *off = graph.off;
  const uint16_t *idx = graph.idx;
  const uint8_t *dist = graph.dist;
  for (int i = 0; i < CELLS; i++) {
    uint32_t s = 0;
    const uint32_t e = off[i + 1];
    for (uint32_t k = off[i]; k < e; k++) s += (uint32_t)kern_[dist[k]] * a_[idx[k]];
    int gi = (int)((float)s * invnorm_[i]);
    gi = gi > 1023 ? 1023 : gi;
    int v = (int)a_[i] + growth_[gi];
    b_[i] = (uint16_t)(v < 0 ? 0 : (v > 65535 ? 65535 : v));
  }
  flip_ = !flip_;
  std::swap(a_, b_);
}

void Lenia::update(uint32_t dt_ms) {
  if (!ensure()) return;
  t_ms_ += dt_ms;
  acc_ms_ += dt_ms;
  since_seed_ms_ += dt_ms;
  int guard = 0;
  while (acc_ms_ >= kStepMs && guard < 2) {
    acc_ms_ -= kStepMs;
    step();
    guard++;
    if ((++step_count_ % 20) == 0) {
      float m = mean();
      if (m < 0.004f) reseed(7);
      else if (m > 0.55f) { std::memset(a_, 0, CELLS * sizeof(uint16_t)); reseed(7); }
    }
  }
  if (acc_ms_ > 4 * kStepMs) acc_ms_ = 0;
  if (since_seed_ms_ > 40000) reseed(2);  // ab und zu neue Keime, damit es nicht ausstirbt oder erstarrt
}

void Lenia::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!ensure()) return;
  const Up2 &U = up2();
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const uint16_t *a = a_ + fc * N * N;
    LIFE_FACE_LOOP(m, {
      const uint16_t *r0 = a + U.i0[v] * N, *r1 = a + U.i1[v] * N;
      int fu = U.w1[u], fv = U.w1[v];  // Gewichte in Viertel
      int top = r0[U.i0[u]] * (4 - fu) + r0[U.i1[u]] * fu;
      int bot = r1[U.i0[u]] * (4 - fu) + r1[U.i1[u]] * fu;
      int val = (top * (4 - fv) + bot * fv) >> 4;  // 16 Bit
      int idx = (val * 293) >> 16;                 // 255 * 1.15: etwas heller
      idx = idx <= 26 ? 0 : (idx - 26) * 255 / 229;  // Schwarzpunkt: schwacher Dunst wird ganz schwarz
      const uint8_t *c = pal_.c[idx > 255 ? 255 : idx];
      p[0] = c[0]; p[1] = c[1]; p[2] = c[2];
    });
  }
}

// ------------------------------------------------------------------- Kuramoto

uint32_t Kuramoto::rbits() { return xs(rng_); }
float Kuramoto::rnd() { return (rbits() & 0xFFFFFF) / 16777216.0f; }

Kuramoto::Kuramoto(const CubeLayout &layout, uint32_t seed) : graph(N, kRadius), rng_(seed * 2654435761U + 31U) {
  if (rng_ == 0) rng_ = 1;
  make_panel_maps(layout, pm_);
  om_ = (int16_t *)xcalloc(CELLS * sizeof(int16_t), false);
  fac_ = (float *)xcalloc(CELLS * sizeof(float), false);
  for (int i = 0; i < 1024; i++) sin_[i] = std::sin(kTwoPi * (float)i / 1024.0f);
  // Kopplungsgewichte: weich nach aussen abfallend; je Zelle auf Summe 1 normiert (im Faktor fac_)
  for (int i = 0; i < 256; i++) wtab_[i] = 1.0f - 0.6f * (float)i / 255.0f;
  rebuild_factors();
  static const Stop st[] = {{0, 255, 40, 70}, {43, 255, 200, 0}, {85, 40, 255, 60}, {128, 0, 230, 255}, {170, 60, 70, 255}, {213, 230, 40, 255}};
  build_pal(pal_, st, 6, true);
  ensure();
}

Kuramoto::~Kuramoto() { life_free(om_); life_free(fac_); }

// Phase in 16 Bit (65536 = eine Umdrehung). fac_ rechnet "Summe der gewichteten Sinuswerte" in Phasenschritte je Simulationsschritt um
void Kuramoto::rebuild_factors() {
  const float turn = 65536.0f / kTwoPi;
  for (int i = 0; i < CELLS; i++) {
    float s = 0;
    for (uint32_t k = graph.off[i]; k < graph.off[i + 1]; k++) s += wtab_[graph.dist[k]];
    fac_[i] = s > 0 ? coupling * dtime * turn / s : 0.0f;
  }
  alpha16_ = (uint16_t)((int)std::lround(alpha * turn) & 0xFFFF);
}

bool Kuramoto::ensure() {
  bool fresh;
  uint8_t *m = life_pool_acquire(this, fresh);
  if (!m) return false;
  if (fresh) flip_ = false;
  uint16_t *base = (uint16_t *)m;
  th_ = flip_ ? base + CELLS : base;
  tn_ = flip_ ? base : base + CELLS;
  if (fresh) reseed();
  return true;
}

void Kuramoto::reseed() {
  if (!th_) return;
  const float turn = 65536.0f / kTwoPi;
  for (int i = 0; i < CELLS; i++) {
    th_[i] = (uint16_t)(rbits() & 0xFFFF);
    om_[i] = (int16_t)std::lround((rnd() - 0.5f) * spread * dtime * turn);  // leichte Streuung der Eigenfrequenzen
  }
}

float Kuramoto::order() {
  if (!ensure()) return 0;
  double c = 0, s = 0;
  for (int i = 0; i < CELLS; i++) { double a = th_[i] * (kTwoPi / 65536.0); c += std::cos(a); s += std::sin(a); }
  return (float)(std::sqrt(c * c + s * s) / CELLS);
}

void Kuramoto::step() {
  if (!ensure()) return;
  const uint32_t *off = graph.off;
  const uint16_t *idx = graph.idx;
  const uint8_t *dist = graph.dist;
  for (int i = 0; i < CELLS; i++) {
    const uint16_t ti = (uint16_t)(th_[i] + alpha16_);
    float acc = 0;
    const uint32_t e = off[i + 1];
    for (uint32_t k = off[i]; k < e; k++) {
      unsigned ix = (uint16_t)(th_[idx[k]] - ti) >> 6;  // 16 Bit Phasendifferenz -> Index 0..1023, Umlauf ergibt sich von selbst
      acc += wtab_[dist[k]] * sin_[ix];
    }
    tn_[i] = (uint16_t)(th_[i] + om_[i] + (int)(acc * fac_[i]));
  }
  flip_ = !flip_;
  std::swap(th_, tn_);
}

void Kuramoto::update(uint32_t dt_ms) {
  if (!ensure()) return;
  t_ms_ += dt_ms;
  acc_ms_ += dt_ms;
  int guard = 0;
  while (acc_ms_ >= kStepMs && guard < 2) { acc_ms_ -= kStepMs; step(); guard++; }
  if (acc_ms_ > 4 * kStepMs) acc_ms_ = 0;
  if ((reseed_ms_ += dt_ms) > 100000) { reseed_ms_ = 0; reseed(); }  // alle 100 s neue Anfangsphasen (sonst laufen die Spiralen zu ruhigen Streifenwellen aus)
}

void Kuramoto::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!ensure()) return;
  const Up2 &U = up2();
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const uint16_t *a = th_ + fc * N * N;
    LIFE_FACE_LOOP(m, {
      const uint16_t *r0 = a + U.i0[v] * N, *r1 = a + U.i1[v] * N;
      int p00 = r0[U.i0[u]] >> 8;
      int d10 = (int8_t)(uint8_t)((r0[U.i1[u]] >> 8) - p00), d01 = (int8_t)(uint8_t)((r1[U.i0[u]] >> 8) - p00), d11 = (int8_t)(uint8_t)((r1[U.i1[u]] >> 8) - p00);
      int fu = U.w1[u], fv = U.w1[v];  // in Viertel
      int val = p00 + ((d10 * (4 - fv) * fu + d01 * (4 - fu) * fv + d11 * fu * fv) >> 4);  // wrap-bewusste bilineare Mischung
      const uint8_t *c = pal_.c[val & 255];
      p[0] = c[0]; p[1] = c[1]; p[2] = c[2];
    });
  }
}

}  // namespace cube
