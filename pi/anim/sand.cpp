#include "sand.h"

#include <cmath>
#include <cstring>

#include <algorithm>
#include "emblem.h"

#if defined(ESP_PLATFORM)
#include "esp_heap_caps.h"
#include "esp_log.h"
#else
#include <cstdlib>
#endif

namespace cube {

namespace {
// Werte wie im Vorbild: Beschleunigung bei 1 g in der Flaeche 32/256 Pixel je Schritt, Hoechstgeschwindigkeit 1 Pixel je Schritt
// (als 2D-Vektor), Elastizitaet 180/256, Wackeln +-1..5/256.
constexpr float kAcc = 32.0f / 256.0f;
constexpr float kVMax = 0.996f;
constexpr float kJitter = 3.0f / 256.0f;
constexpr float kElastic = 180.0f / 256.0f;
constexpr float kWallSlip = 0.6f;     // Wahrscheinlichkeit, auf dem Emblem seitlich auszuweichen
constexpr float kWallFlat = 0.35f;    // so steil bergauf (sin) darf das Ausweichen hoechstens gehen
const int kDu[8] = {1, 0, 1, 1, -1, 0, -1, -1};
const int kDv[8] = {1, 1, 0, -1, 1, -1, 0, -1};
inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
// Geschwindigkeit -> int8 (+-1 Pixel/Schritt = +-127) mit stochastischem Runden (r in 0..1), damit kleine Werte nicht verloren gehen
// Ohne floor(): das ist auf dem ESP32-S3 ein langsamer Software-Aufruf. q7: Offset 128 macht das Argument positiv, dann ist
// das Abschneiden von (int) ein Abrunden. q8: bei negativen Werten kommt nach dem Begrenzen sowieso 0 heraus.
inline int8_t q7(float v, float r) {
  int i = (int)(v * 127.0f + r + 128.0f) - 128;
  return (int8_t)(i < -127 ? -127 : (i > 127 ? 127 : i));
}
inline uint8_t q8(float f, float r) {
  int i = (int)(f * 256.0f + r);
  return (uint8_t)(i < 0 ? 0 : (i > 255 ? 255 : i));
}
// Ein Byte der Zufallszahl als Wert 0..1 (Rundungsrauschen fuer q7/q8): ein Zufallsschritt fuer vier Werte
inline float rbyte(uint32_t b, int shift) { return (float)((b >> shift) & 255u) * (1.0f / 256.0f); }
// 1/sqrt(x) ohne Software-sqrt und -Division: Startwert per Bit-Trick, zwei Newton-Schritte (Fehler < 1e-5)
inline float fast_rsqrt(float x) {
  uint32_t i;
  std::memcpy(&i, &x, 4);
  i = 0x5f3759dfU - (i >> 1);
  float y;
  std::memcpy(&y, &i, 4);
  y = y * (1.5f - 0.5f * x * y * y);
  y = y * (1.5f - 0.5f * x * y * y);
  return y;
}
}  // namespace

uint32_t Sand::rbits() {
  rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
  return rng_;
}

float Sand::rnd() { return (rbits() & 0xFFFFFF) / 16777216.0f; }

void Sand::emblem_coords(int u, int v, float *ex, float *ey) {
  // Flaeche um 45 Grad gedreht (hoechste Ecke (0,0) oben). Von aussen gesehen laeuft u nach links und v nach unten (r x d = -n),
  // also ist rechts = (u - v)/sqrt2 und unten = (u + v)/sqrt2 (per Test gegen die 3D-Geometrie geprueft).
  const float k = 0.70710678f;
  float pu = u + 0.5f - FACE / 2.0f, pv = v + 0.5f - FACE / 2.0f;
  *ex = (pu - pv) * k + kEmblemN / 2.0f;
  *ey = (pu + pv) * k + kEmblemN / 2.0f;
}

Sand::Sand(const CubeLayout &layout, uint32_t seed, int grains_per_color, bool with_emblem) : lay_(layout), rng_(seed * 2654435761U + 777U) {
  if (rng_ == 0) rng_ = 1;
  // Zustandsfelder: bevorzugt internes RAM (schneller), sonst PSRAM
  const size_t n = (size_t)CELLS * 4;
#if defined(ESP_PLATFORM)
  block_ = (uint8_t *)heap_caps_calloc(1, n, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  bool internal = block_ != nullptr;
  if (!block_) block_ = (uint8_t *)heap_caps_calloc(1, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  ESP_LOGI("sand", "Zustand (%u KB) im %s", (unsigned)(n / 1024), internal ? "internen RAM" : (block_ ? "PSRAM (langsamer)" : "FEHLER: kein Speicher"));
#else
  block_ = (uint8_t *)std::calloc(1, n);
#endif
  fu_ = block_;
  fv_ = block_ + CELLS;
  vu_ = (int8_t *)(block_ + 2 * CELLS);
  vv_ = (int8_t *)(block_ + 3 * CELLS);
  const float d = -1.0f / std::sqrt(3.0f);
  g_[0] = g_[1] = g_[2] = d;
  for (int f = 0; f < 6; f++)
    for (int e = 0; e < 4; e++)
      for (int p = 0; p < FACE; p++) edge_[f][e][p] = (uint16_t)geom_.edge_neighbor(f, e, p);
  // Emblem als Hindernis in der Mitte jeder Flaeche (aufrecht in Weltrichtung)
  int free_cells = 0;
  for (int f = 0; f < 6; f++)
    for (int v = 0; v < FACE; v++)
      for (int u = 0; u < FACE; u++) {
        float fx, fy;
        emblem_coords(u, v, &fx, &fy);
        int ex = (int)std::floor(fx), ey = (int)std::floor(fy);
        bool wall = with_emblem && ex >= 0 && ex < kEmblemN && ey >= 0 && ey < kEmblemN && kEmblem[ey][ex] == '#';
        cell_[cell_index(f, u, v)] = wall ? kWall : 0;
        free_cells += !wall;
      }
  // Koerner: je Farbe grains_per_color, zufaellig auf freie Zellen (keine zwei im selben Pixel)
  int total = grains_per_color * kColors;
  if (total > free_cells / 2) total = free_cells / 2;
  for (int i = 0; i < total; i++) {
    int idx;
    do { idx = (int)(rnd() * CELLS) % CELLS; } while (cell_[idx]);
    place(idx, (uint8_t)(1 + i * kColors / total), rnd(), rnd(), 0, 0);
  }
  std::memcpy(prev_, cell_, sizeof prev_);
  prepare();
}

Sand::~Sand() {
#if defined(ESP_PLATFORM)
  heap_caps_free(block_);
#else
  std::free(block_);
#endif
}

void Sand::place(int idx, uint8_t col, float fu, float fv, float vu, float vv) {
  cell_[idx] = col;
  fu_[idx] = q8(fu, 0.5f);
  fv_[idx] = q8(fv, 0.5f);
  vu_[idx] = q7(vu, 0.5f);
  vv_[idx] = q7(vv, 0.5f);
}

int Sand::grains() const {
  int n = 0;
  for (int i = 0; i < CELLS; i++) n += has_grain(i);
  return n;
}

float Sand::kinetic() const {
  double sum = 0; int n = 0;
  for (int i = 0; i < CELLS; i++)
    if (has_grain(i)) { sum += std::sqrt((float)(vu_[i] * vu_[i] + vv_[i] * vv_[i])) / 127.0f; n++; }
  return n ? (float)(sum / n) : 0.0f;
}

void Sand::set_gravity(const float down[3]) {
  float l = std::sqrt(down[0] * down[0] + down[1] * down[1] + down[2] * down[2]);
  if (l < 1e-6f) return;
  for (int i = 0; i < 3; i++) g_[i] = down[i] / l;
  gmag_ = 1.0f;
  external_ = true;
}

void Sand::set_acceleration(const float down_g[3]) {
  float l = std::sqrt(down_g[0] * down_g[0] + down_g[1] * down_g[1] + down_g[2] * down_g[2]);
  gmag_ = l > 2.5f ? 2.5f : l;
  if (l < 1e-3f) { external_ = true; moved_now_ = true; return; }  // freier Fall: Richtung unbekannt, alte behalten
  float n[3] = {down_g[0] / l, down_g[1] / l, down_g[2] / l};
  float dot = n[0] * g_prev_[0] + n[1] * g_prev_[1] + n[2] * g_prev_[2];
  if (dot < 0.9998f || std::fabs(l - g_prev_mag_) > 0.06f) moved_now_ = true;  // ca. 1 Grad oder 0,06 g Aenderung
  for (int i = 0; i < 3; i++) { g_[i] = n[i]; g_prev_[i] = n[i]; }
  g_prev_mag_ = l;
  external_ = true;
}

void Sand::set_inputs(const Inputs &in) {
  shake_ = in.shake;
  if (in.has_acc) {  // echter Sensor: Richtung und Betrag der Beschleunigung, Stoesse beim Schuetteln werfen den Sand umher
    set_acceleration(in.acc);
    return;
  }
  // Simulierte Bewegung: down hat Laenge 1; Schuetteln (0..1) verstaerkt die Schwerkraft bis auf 2,2 g, die Richtung zittert dabei mit
  const float k = 1.0f + 1.2f * in.shake;
  const float d[3] = {in.down[0] * k, in.down[1] * k, in.down[2] * k};
  set_acceleration(d);
}

void Sand::prepare() {
  for (int f = 0; f < 6; f++) {
    const FaceFrame &fr = geom_.face(f);
    gn_[f] = g_[0] * fr.n[0] + g_[1] * fr.n[1] + g_[2] * fr.n[2];
    gr_[f] = g_[0] * fr.r[0] + g_[1] * fr.r[1] + g_[2] * fr.r[2];
    gd_[f] = g_[0] * fr.d[0] + g_[1] * fr.d[1] + g_[2] * fr.d[2];
  }
}

float Sand::depth(int idx) const {
  int f = idx >> 12, v = (idx >> 6) & 63, u = idx & 63;
  return gn_[f] + ((u + 0.5f) / 32.0f - 1.0f) * gr_[f] + ((v + 0.5f) / 32.0f - 1.0f) * gd_[f];
}

int Sand::neighbor(int idx, int du, int dv) const {
  int f = idx >> 12, v = (idx >> 6) & 63, u = idx & 63;
  int nu = u + du, nv = v + dv;
  bool ou = nu < 0 || nu >= FACE, ov = nv < 0 || nv >= FACE;
  if (!ou && !ov) return cell_index(f, nu, nv);
  if (ou && ov) return -1;  // ueber eine Ecke: nicht verbunden
  if (nu >= FACE) return edge_[f][0][nv];
  if (nv >= FACE) return edge_[f][1][nu];
  if (nu < 0) return edge_[f][2][nv];
  return edge_[f][3][nu];
}

// Korn von Zelle "from" nach "to" verschieben (Zustand wird neu gesetzt; Geschwindigkeit wird mit quantisiert)
void Sand::move_grain(int from, int to, float fu, float fv, float vu, float vv) {
  uint8_t col = cell_[from];
  cell_[from] = 0;
  place(to, col, fu, fv, vu, vv);
  moved_[to >> 5] |= 1u << (to & 31);
}

void Sand::step() {
  step_no_++;
  std::memcpy(prev_, cell_, sizeof prev_);
  prepare();
  std::memset(moved_, 0, sizeof moved_);
  // Zellen in pseudo-zufaelliger Reihenfolge besuchen (Start und Schrittweite wechseln), damit keine Richtung bevorzugt wird
  static const uint32_t kStrides[4] = {4099, 6151, 8209, 10253};  // alle teilerfremd zu 24576 = 2^13 * 3
  uint32_t pos = (uint32_t)(rnd() * CELLS) % CELLS;
  const uint32_t stride = kStrides[step_no_ & 3];
  for (int n = 0; n < CELLS; n++, pos += stride, pos = pos >= (uint32_t)CELLS ? pos - CELLS : pos) {  // ohne Modulo: stride < CELLS
    const int idx = (int)pos;
    const uint8_t col = cell_[idx];
    if (!col || col == kWall || (moved_[idx >> 5] >> (idx & 31) & 1)) continue;
    const int f = idx >> 12, cu = idx & 63, cv = (idx >> 6) & 63;

    // 1) Geschwindigkeit: Schwerkraft (in der Flaeche) + kleines Wackeln, als 2D-Vektor auf 1 Pixel/Schritt begrenzt
    // Zufall: ein Schritt fuer beide Wackel-Werte (je 16 Bit, -1..+1), ein zweiter fuer die vier Rundungswerte weiter unten
    const uint32_t rj = rbits(), rq = rbits();
    const float jit = kJitter * (1.0f + 10.0f * shake_) / 32768.0f;  // beim Schuetteln streuen die Koerner stark
    float vu = vu_[idx] * (1.0f / 127.0f) + gr_[f] * kAcc * gmag_ + ((int)(rj & 0xFFFF) - 32768) * jit;
    float vv = vv_[idx] * (1.0f / 127.0f) + gd_[f] * kAcc * gmag_ + ((int)(rj >> 16) - 32768) * jit;
    float v2 = vu * vu + vv * vv;
    if (v2 > kVMax * kVMax) { float k = kVMax * fast_rsqrt(v2); vu *= k; vv *= k; }

    // 2) neue Lage im Pixel
    const float fu0 = fu_[idx] * (1.0f / 256.0f), fv0 = fv_[idx] * (1.0f / 256.0f);
    float nu = fu0 + vu, nv = fv0 + vv;
    int du = nu >= 1.0f ? 1 : (nu < 0.0f ? -1 : 0);
    int dv = nv >= 1.0f ? 1 : (nv < 0.0f ? -1 : 0);

    if (!du && !dv) {  // bleibt im selben Pixel
      fu_[idx] = q8(nu, rbyte(rq, 0)); fv_[idx] = q8(nv, rbyte(rq, 8));
      vu_[idx] = q7(vu, rbyte(rq, 16)); vv_[idx] = q7(vv, rbyte(rq, 24));
      continue;
    }

    // 3) Zielpixel gewuenscht. Frei? Sonst wie im Vorbild:
    //    gerade blockiert: Geschwindigkeit dieser Achse abprallen, Bewegung der anderen Achse bleibt
    //    diagonal blockiert: erst die schnellere Achse allein versuchen, dann die andere, sonst beide abprallen
    int to = neighbor(idx, du, dv);
    int mu = du, mv = dv;
    if (to < 0 || cell_[to]) {
      if (!du || !dv) {
        if (du) { vu = -vu * kElastic; nu = fu0; } else { vv = -vv * kElastic; nv = fv0; }
        fu_[idx] = q8(clampf(nu, 0.0f, 0.996f), rbyte(rq, 0)); fv_[idx] = q8(clampf(nv, 0.0f, 0.996f), rbyte(rq, 8));
        // Liegt das Korn auf dem Emblem, weicht es seitlich aus, damit dort kein Sand liegen bleibt
        bool wall = to >= 0 && cell_[to] == kWall;
        if (wall && rnd() < kWallSlip) {
          int off = (int)(rnd() * 8) & 7, pick = -1;
          for (int j = 0; j < 8 && pick < 0; j++) {
            int k = (off + j) & 7;
            float len = (kDu[k] && kDv[k]) ? 1.41421356f : 1.0f;
            float sl = (kDu[k] * gr_[f] + kDv[k] * gd_[f]) / len;
            int nb = neighbor(idx, kDu[k], kDv[k]);
            if (nb < 0 || cell_[nb] || (nb >> 12) != f || sl < -kWallFlat) continue;  // nicht bergauf
            pick = k;
          }
          if (pick >= 0) { move_grain(idx, neighbor(idx, kDu[pick], kDv[pick]), 0.5f, 0.5f, vu * 0.3f, vv * 0.3f); continue; }
        }
        vu_[idx] = q7(vu, rbyte(rq, 16)); vv_[idx] = q7(vv, rbyte(rq, 24));
        continue;
      }
      // diagonal
      const bool u_first = std::fabs(vu) >= std::fabs(vv);
      int cand_u = neighbor(idx, du, 0), cand_v = neighbor(idx, 0, dv);
      bool ok_u = cand_u >= 0 && !cell_[cand_u], ok_v = cand_v >= 0 && !cell_[cand_v];
      int pick = u_first ? (ok_u ? 0 : ok_v ? 1 : -1) : (ok_v ? 1 : ok_u ? 0 : -1);
      if (pick == 0) {         // nur u-Bewegung, v prallt ab
        to = cand_u; mv = 0; vv = -vv * kElastic; nv = fv0;
      } else if (pick == 1) {  // nur v-Bewegung, u prallt ab
        to = cand_v; mu = 0; vu = -vu * kElastic; nu = fu0;
      } else {                 // beide blockiert: bleibt im Pixel, beide Achsen prallen ab
        vu = -vu * kElastic; vv = -vv * kElastic;
        fu_[idx] = q8(fu0, rbyte(rq, 0)); fv_[idx] = q8(fv0, rbyte(rq, 8));
        vu_[idx] = q7(vu, rbyte(rq, 16)); vv_[idx] = q7(vv, rbyte(rq, 24));
        continue;
      }
    }

    // 4) Schritt ausfuehren. Liegt das Ziel auf einer anderen Flaeche, wird Lage und Geschwindigkeit um die Kante gefaltet.
    const int tf = to >> 12;
    if (tf == f) {
      move_grain(idx, to, nu - mu, nv - mv, vu, vv);
    } else {
      const FaceFrame &a = geom_.face(f), &b = geom_.face(tf);
      const bool cross_u = cu + mu < 0 || cu + mu >= FACE;
      float e[3];
      for (int i = 0; i < 3; i++) e[i] = cross_u ? (mu > 0 ? a.r[i] : -a.r[i]) : (mv > 0 ? a.d[i] : -a.d[i]);
      // Lage in 3D (Einheit: Pixel/32), dann um die Kante in die Nachbarflaeche klappen
      float P[3], ve = 0, V[3];
      const float x = (cu + nu) / 32.0f - 1.0f, y = (cv + nv) / 32.0f - 1.0f;
      float s_out = 0;
      for (int i = 0; i < 3; i++) { P[i] = a.n[i] + x * a.r[i] + y * a.d[i]; s_out += (P[i] - a.n[i]) * e[i]; }
      s_out -= 1.0f;  // Abstand ueber die Kante hinaus (Pixel/32)
      for (int i = 0; i < 3; i++) P[i] += -s_out * e[i] - s_out * a.n[i];
      for (int i = 0; i < 3; i++) { V[i] = vu * a.r[i] + vv * a.d[i]; ve += V[i] * e[i]; }
      for (int i = 0; i < 3; i++) V[i] += -ve * e[i] - ve * a.n[i];  // Anteil zur Kante laeuft jenseits in Richtung -n weiter
      float wu = 0, wv = 0, bu = 0, bv = 0;
      for (int i = 0; i < 3; i++) {
        float q = P[i] - b.n[i];
        bu += q * b.r[i]; bv += q * b.d[i];
        wu += V[i] * b.r[i]; wv += V[i] * b.d[i];
      }
      const int tu = to & 63, tv = (to >> 6) & 63;
      float lu = (bu + 1.0f) * 32.0f - tu, lv = (bv + 1.0f) * 32.0f - tv;  // Lage in der Zielzelle
      move_grain(idx, to, clampf(lu, 0.0f, 0.996f), clampf(lv, 0.0f, 0.996f), wu, wv);
    }
  }
}

// Ausgleich: Ein Korn, das in diesem Schritt nicht bewegt wurde, rutscht in das tiefste freie der 8 Nachbarfelder (auch ueber Kanten),
// wenn dieses tiefer liegt als sein eigenes Feld. Die Schritt-Regeln oben kennen nur "achsweise nach unten"; ohne diesen Ausgleich bleibt Sand
// auf den steilen Flaechen neben tieferen freien Feldern liegen und sammelt sich nur als Streifen entlang der Kanten.
// Im Gleichgewicht liegt der Sand dort, wo es nichts Tieferes mehr gibt: bis zu einer waagerechten Fuellhoehe wie bei Wasser.
void Sand::settle() {
  if (gmag_ < 0.3f || shake_ > 0.1f) return;  // freier Fall oder Schuetteln: Koerner sollen fliegen, nicht zurueckgezogen werden
  static const uint32_t kStrides[4] = {4099, 6151, 8209, 10253};
  uint32_t pos = (uint32_t)(rnd() * CELLS) % CELLS;
  const uint32_t stride = kStrides[(step_no_ >> 2) & 3];
  const float kMinDrop = 0.004f;  // Mindestgefaelle, damit Felder gleicher Tiefe (waagerechte Linie) nicht endlos getauscht werden
  for (int n = 0; n < CELLS; n++, pos += stride, pos = pos >= (uint32_t)CELLS ? pos - CELLS : pos) {
    const int idx = (int)pos;
    if (!has_grain(idx) || (moved_[idx >> 5] >> (idx & 31) & 1)) continue;
    const float d0 = depth(idx);
    int best = -1;
    float bestd = d0 + kMinDrop;
    for (int k = 0; k < 8; k++) {
      const int nb = neighbor(idx, kDu[k], kDv[k]);
      if (nb < 0 || cell_[nb]) continue;
      const float d = depth(nb);
      if (d > bestd) { bestd = d; best = nb; }
    }
    if (best >= 0) move_grain(idx, best, 0.5f, 0.5f, 0.0f, 0.0f);
  }
  // Fuellhoehe: Streifen an den Kanten sind fuer die lokale Regel stabil (alle tieferen Nachbarn belegt), auch wenn daneben viel tiefere Felder frei
  // sind. Deshalb wird aus Koernerzahl und Tiefenverteilung die Fuellhoehe L berechnet, bei der der Sand wie Wasser die tiefsten Felder ausfuellen
  // wuerde. Ruhende Koerner deutlich oberhalb von L werden nach und nach in freie Felder unterhalb von L versetzt.
  if (--level_cd_ <= 0) {
    level_cd_ = 8;
    const int NB = 512;
    const float lo = -1.8f, scale = NB / 3.6f;
    static int hist[NB];
    std::memset(hist, 0, sizeof hist);
    int n_grains = 0;
    for (int i = 0; i < CELLS; i++) {
      if (cell_[i] == kWall) continue;
      int b = (int)((depth(i) - lo) * scale);
      hist[b < 0 ? 0 : (b >= NB ? NB - 1 : b)]++;
      n_grains += has_grain(i);
    }
    int cum = 0, lb = 0;
    for (int b = NB - 1; b >= 0; b--) {
      if (cum + hist[b] >= n_grains) { lb = b; break; }
      cum += hist[b];
    }
    const float L = lo + lb / scale;
    mis_.clear();
    hol_.clear();
    const float kMargin = 0.05f;  // ca. 2-3 Pixel Gefaelle: kleine Unebenheiten der Oberflaeche bleiben liegen
    for (int i = 0; i < CELLS; i++) {
      if (cell_[i] == kWall) continue;
      const float d = depth(i);
      if (has_grain(i)) { if (d < L - kMargin && mis_.size() < 2048) mis_.push_back((uint16_t)i); }
      else if (d >= L && hol_.size() < 2048) hol_.push_back((uint16_t)i);
    }
  }
  const int kSwaps = 8;  // Paare je Schritt (ca. 500 Koerner/s)
  for (int sw = 0, tries = 0; sw < kSwaps && tries < 4 * kSwaps && !mis_.empty() && !hol_.empty(); tries++) {
    const size_t a = (size_t)(rnd() * mis_.size()) % mis_.size(), b = (size_t)(rnd() * hol_.size()) % hol_.size();
    const int gi = mis_[a], hi = hol_[b];
    const bool grain_ok = has_grain(gi) && !(moved_[gi >> 5] >> (gi & 31) & 1);
    const bool hole_ok = !cell_[hi];
    if (!grain_ok) { mis_[a] = mis_.back(); mis_.pop_back(); }
    if (!hole_ok) { hol_[b] = hol_.back(); hol_.pop_back(); }
    if (!grain_ok || !hole_ok) continue;
    move_grain(gi, hi, 0.5f, 0.5f, 0.0f, 0.0f);
    mis_[a] = mis_.back(); mis_.pop_back();
    hol_[b] = hol_.back(); hol_.pop_back();
    sw++;
  }
}

// Wie Kugeln in einem durchsichtigen Wuerfel: Auf einer "Decken"-Flaeche (Schwerkraft druckt sie nicht an die Wand, sondern zieht sie
// weg) und fast senkrecht zur Flaeche haelt nichts den Sand. Er faellt durch das Innere auf die Bodenflaeche darunter.
// Das geschieht nach und nach (Wahrscheinlichkeit je Schritt), damit es wie ein Herabrieseln aussieht.
void Sand::release_from_ceiling() {
  if (gmag_ < 0.3f) return;  // freier Fall: nichts faellt "nach unten"
  const float kTangential = 0.30f, kProb = 0.06f;
  for (int f = 0; f < 6; f++) {
    if (gn_[f] >= 0 || gr_[f] * gr_[f] + gd_[f] * gd_[f] > kTangential * kTangential) continue;
    const FaceFrame &fr = geom_.face(f);
    for (int v = 0; v < FACE; v++)
      for (int u = 0; u < FACE; u++) {
        int idx = cell_index(f, u, v);
        if (!has_grain(idx) || rnd() > kProb) continue;
        // Ausgangspunkt in 3D, dann entlang der Schwerkraft bis zur Wuerfelwand
        float P[3];
        for (int i = 0; i < 3; i++) P[i] = fr.n[i] + ((u + 0.5f) / 32.0f - 1.0f) * fr.r[i] + ((v + 0.5f) / 32.0f - 1.0f) * fr.d[i];
        int ax = -1; float tmin = 1e9f;
        for (int i = 0; i < 3; i++) {
          if (std::fabs(g_[i]) < 1e-4f) continue;
          float t = ((g_[i] > 0 ? 1.0f : -1.0f) - P[i]) / g_[i];
          if (t > 1e-4f && t < tmin) { tmin = t; ax = i; }
        }
        if (ax < 0) continue;
        int nrm[3] = {0, 0, 0};
        nrm[ax] = g_[ax] > 0 ? 1 : -1;
        int tf = geom_.face_with_normal(nrm);
        if (tf < 0 || tf == f) continue;
        const FaceFrame &tr = geom_.face(tf);
        float H[3];
        for (int i = 0; i < 3; i++) H[i] = P[i] + tmin * g_[i];
        float hu = 0, hv = 0;
        for (int i = 0; i < 3; i++) { hu += (H[i] - tr.n[i]) * tr.r[i]; hv += (H[i] - tr.n[i]) * tr.d[i]; }
        int tu = (int)std::floor((hu + 1.0f) * 32.0f), tv = (int)std::floor((hv + 1.0f) * 32.0f);
        tu = tu < 0 ? 0 : (tu > FACE - 1 ? FACE - 1 : tu);
        tv = tv < 0 ? 0 : (tv > FACE - 1 ? FACE - 1 : tv);
        int dest = -1;
        for (int tries = 0; tries < 12 && dest < 0; tries++) {  // Landeplatz oder ein freies Feld in der Naehe
          int du = tries == 0 ? 0 : (int)(rnd() * (2 * (1 + tries / 3) + 1)) - (1 + tries / 3);
          int dv = tries == 0 ? 0 : (int)(rnd() * (2 * (1 + tries / 3) + 1)) - (1 + tries / 3);
          int nu = tu + du, nv = tv + dv;
          if (nu < 0 || nu >= FACE || nv < 0 || nv >= FACE) continue;
          int c = cell_index(tf, nu, nv);
          if (!cell_[c]) dest = c;
        }
        if (dest < 0) continue;
        uint8_t col = cell_[idx];
        cell_[idx] = 0;
        prev_[idx] = 0;
        place(dest, col, rnd(), rnd(), 0, 0);
        prev_[dest] = 0;
        moved_[dest >> 5] |= 1u << (dest & 31);
      }
  }
}

// Endlosschleife: ein Korn aus dem tiefsten Bereich nehmen und oben wieder fallen lassen (Zufallsauswahl, Geschwindigkeit 0)
void Sand::recycle() {
  const float kBottom = 0.3f, kTop = -0.9f;  // Tiefe (Wuerfel: -1,73 oben bis +1,73 unten)
  int from = -1;
  for (int t = 0; t < 400 && from < 0; t++) {
    int i = (int)(rnd() * CELLS) % CELLS;
    if (has_grain(i) && depth(i) > kBottom) from = i;
  }
  if (from < 0) return;
  for (int t = 0; t < 400; t++) {
    int i = (int)(rnd() * CELLS) % CELLS;
    if (cell_[i] || depth(i) > kTop) continue;
    uint8_t col = cell_[from];
    cell_[from] = 0;
    prev_[from] = 0;  // kein Schweif an der alten Stelle
    place(i, col, rnd(), rnd(), 0, 0);
    prev_[i] = 0;
    moved_[i >> 5] |= 1u << (i & 31);
    return;
  }
}

void Sand::update(uint32_t dt_ms) {
  t_ms_ += dt_ms;
  acc_ += dt_ms;
  if (acc_ > 32) acc_ = 32;  // nach Aussetzern nicht aufholen (max. 2 Schritte je Bild, sonst schaukelt sich die Rechenzeit auf)
  while (acc_ >= 16) {
    acc_ -= 16;
    if (!external_) {
      // Ohne Sensor kippt die Schwerkraft langsam um die Senkrechte: 10..70 Grad, Richtung dreht sich
      float t = t_ms_ * 0.001f;
      float th = (40.0f + 30.0f * std::sin(0.21f * t)) * 0.0174533f, ph = 0.30f * t;
      const float s3 = 1.0f / std::sqrt(3.0f);
      const float d0[3] = {-s3, -s3, -s3};
      const float e1[3] = {1 / std::sqrt(2.0f), -1 / std::sqrt(2.0f), 0};
      const float e2[3] = {1 / std::sqrt(6.0f), 1 / std::sqrt(6.0f), -2 / std::sqrt(6.0f)};
      for (int i = 0; i < 3; i++) g_[i] = std::cos(th) * d0[i] + std::sin(th) * (std::cos(ph) * e1[i] + std::sin(ph) * e2[i]);
    }
    step();
    // beim Schuetteln 2 bis 3 Schritte je Takt: ein Korn kommt hoechstens 1 Pixel je Schritt weit, so fliegen sie ueber mehr Pixel
    for (int extra = shake_ > 0.7f ? 2 : shake_ > 0.3f ? 1 : 0; extra > 0; extra--) step();
    settle();
    release_from_ceiling();
    if (external_) {
      if (moved_now_) still_ms_ = 0; else if (still_ms_ < 60000) still_ms_ += 16;
      moved_now_ = false;
    }
    if (recycle_active()) {
      recycle_acc_ += recycle_hz_ * 0.016f;
      while (recycle_acc_ >= 1.0f) { recycle_acc_ -= 1.0f; recycle(); }
    }
  }
}

void Sand::render(Frame &f) {
  // Sechs reine Farben wie im Vorbild; die Positionen vor dem letzten Schritt bleiben als schwacher Schweif (1/4 Helligkeit) sichtbar
  static const Rgb pal[kColors] = {{255, 0, 0}, {255, 255, 0}, {0, 255, 0}, {0, 255, 255}, {0, 0, 255}, {255, 0, 255}};
  f.clear();
  for (int idx = 0; idx < CELLS; idx++) {
    uint8_t c = prev_[idx];
    if (!c || c == kWall) continue;
    int face = idx >> 12, v = (idx >> 6) & 63, u = idx & 63;
    int panel = face < 3 ? lay_.upper[face] : lay_.lower[face - 3];
    const Rgb &p = pal[(c - 1) % kColors];
    f.set_canon(panel, lay_.up_corner[panel], u, v, Rgb{(uint8_t)(p.r / 4), (uint8_t)(p.g / 4), (uint8_t)(p.b / 4)});
  }
  for (int idx = 0; idx < CELLS; idx++) {
    uint8_t c = cell_[idx];
    if (!c) continue;
    int face = idx >> 12, v = (idx >> 6) & 63, u = idx & 63;
    int panel = face < 3 ? lay_.upper[face] : lay_.lower[face - 3];
    if (c == kWall) {  // Hindernis = CubePi75-Logo (Farbe je Pixel aus emblem.h)
      float fx, fy;
      emblem_coords(u, v, &fx, &fy);
      const int ex = std::min(std::max((int)std::floor(fx), 0), kEmblemN - 1), ey = std::min(std::max((int)std::floor(fy), 0), kEmblemN - 1);
      f.set_canon(panel, lay_.up_corner[panel], u, v, Rgb{kEmblemRgb[ey][ex][0], kEmblemRgb[ey][ex][1], kEmblemRgb[ey][ex][2]});
    } else {
      f.set_canon(panel, lay_.up_corner[panel], u, v, pal[(c - 1) % kColors]);
    }
  }
}

}  // namespace cube
