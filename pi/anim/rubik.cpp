#include "rubik.h"
#include "pad.h"

#include <algorithm>
#include <cmath>

namespace cube {

namespace {

constexpr float kHalfPi = 1.57079632679f;
constexpr float kCellPx = 64.0f / 3.0f;  // Steinbreite in Pixeln
constexpr float kScrambleS = 0.30f, kSolveS = 0.55f, kPauseS = 1.0f;

// Richtungsvektor -> Richtungsindex (+x,-x,+y,-y,+z,-z)
int dir_index(const int v[3]) {
  for (int a = 0; a < 3; a++)
    if (v[a] != 0) return a * 2 + (v[a] < 0 ? 1 : 0);
  return 0;
}
void dir_vector(int d, int v[3]) {
  v[0] = v[1] = v[2] = 0;
  v[d >> 1] = (d & 1) ? -1 : 1;
}

}  // namespace

Rubik::Rubik(const CubeLayout &layout, uint32_t seed) {
  rng_ = seed * 2654435761U + 6767U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  // Neonfarben: weiss, rot, orange, gelb, gruen, blau
  static const uint8_t p[7][3] = {{0, 0, 0}, {235, 240, 255}, {255, 50, 60}, {255, 140, 0}, {255, 225, 0}, {0, 255, 110}, {30, 130, 255}};
  for (int i = 0; i < 7; i++) for (int k = 0; k < 3; k++) pal_[i][k] = p[i][k];
  // Linienprofil: Kern ca. 2 Pixel breit, 3 Pixel vom Steinrand, weiche Flanken; am Rand selbst dunkel (sichtbare Luecke zwischen den Steinen)
  for (int i = 0; i < 96; i++) {
    float d = i / 8.0f;
    float x = 1.0f - std::fabs(d - 3.0f) / 1.4f;
    x = std::max(0.0f, std::min(1.0f, x));
    x = x * x * (3.0f - 2.0f * x);
    line_[i] = (uint8_t)(x * 255.0f + 0.5f);
  }
  build_tables();
  reshuffle(seed);
}

void Rubik::build_tables() {
  CubeGeom geom;
  for (int f = 0; f < 6; f++) {
    FaceTab &t = ft_[f];
    double a[3], b[3], c[3];
    geom.pixel_pos(f, 0, 0, a);
    geom.pixel_pos(f, 1, 0, b);
    geom.pixel_pos(f, 0, 1, c);
    t.n = (int8_t)(f % 3);
    t.sg = f < 3 ? 1 : -1;
    int ka = 0, kb = 0;
    for (int i = 1; i < 3; i++) {
      if (std::fabs(b[i] - a[i]) > std::fabs(b[ka] - a[ka])) ka = i;
      if (std::fabs(c[i] - a[i]) > std::fabs(c[kb] - a[kb])) kb = i;
    }
    t.ka = (int8_t)ka;
    t.kb = (int8_t)kb;
    t.p0a = (float)a[ka];
    t.rua = (float)(b[ka] - a[ka]);
    t.p0b = (float)a[kb];
    t.rvb = (float)(c[kb] - a[kb]);
    for (int i = 0; i < FACE; i++) {
      for (int w = 0; w < 2; w++) {
        float co = w == 0 ? t.p0a + i * t.rua : t.p0b + i * t.rvb;
        float x = (co + 1.0f) * 1.5f;
        int idx = std::max(0, std::min(2, (int)x));
        float fr = x - (float)idx;
        float d = std::min(fr, 1.0f - fr) * kCellPx;
        int li = std::max(0, std::min(95, (int)(d * 8.0f)));
        if (w == 0) { t.iu[i] = (uint8_t)idx; t.lu[i] = line_[li]; }
        else { t.iv[i] = (uint8_t)idx; t.lv[i] = line_[li]; }
      }
    }
  }
}

void Rubik::reset_solved() {
  for (int i = 0; i < 27; i++) for (int d = 0; d < 6; d++) col_[i][d] = 0;
  for (int z = 0; z < 3; z++)
    for (int y = 0; y < 3; y++)
      for (int x = 0; x < 3; x++) {
        const int pos[3] = {x, y, z};
        for (int d = 0; d < 6; d++) {
          int ax = d >> 1;
          int want = (d & 1) ? 0 : 2;
          if (pos[ax] == want) col_[cidx(pos)][d] = perm_[d];
        }
      }
}

void Rubik::reshuffle(uint32_t seed) {
  rng_ ^= seed * 747796405U + 2891336453U;
  if (!rng_) rng_ = 1;
  for (int i = 0; i < 6; i++) perm_[i] = (uint8_t)(i + 1);
  for (int i = 5; i > 0; i--) std::swap(perm_[i], perm_[rbits() % (uint32_t)(i + 1)]);  // andere Farbe je Flaeche
  reset_solved();
  phase_ = Hold;
  active_ = false;
  prog_ = timer_ = 0;
  hold_s_ = 2.0f;
  flash_ = 0;
  n_ = i_ = 0;
}

const char *Rubik::status() const {
  static const char *n[] = {"fertig", "mischt", "Pause", "loest"};
  return n[(int)phase_];
}

// Zug auf den Zustand anwenden: alle Teilwuerfel der Schicht drehen um 90 Grad (Position und Richtung der Farben)
void Rubik::apply(const Move &m) {
  const int A = m.axis, b = (A + 1) % 3, c = (A + 2) % 3;
  uint8_t next[27][6];
  for (int i = 0; i < 27; i++) for (int d = 0; d < 6; d++) next[i][d] = col_[i][d];
  for (int z = 0; z < 3; z++)
    for (int y = 0; y < 3; y++)
      for (int x = 0; x < 3; x++) {
        int pos[3] = {x, y, z};
        if (pos[A] != m.layer + 1) continue;
        const int pb = pos[b] - 1, pc = pos[c] - 1;
        const int nb = m.dir > 0 ? -pc : pc, nc = m.dir > 0 ? pb : -pb;
        int np[3];
        np[A] = pos[A];
        np[b] = nb + 1;
        np[c] = nc + 1;
        const int src = cidx(pos), dst = cidx(np);
        for (int d = 0; d < 6; d++) {
          int v[3];
          dir_vector(d, v);
          const int vb = v[b], vc = v[c];
          v[b] = m.dir > 0 ? -vc : vc;
          v[c] = m.dir > 0 ? vb : -vb;
          next[dst][dir_index(v)] = col_[src][d];
        }
      }
  for (int i = 0; i < 27; i++) for (int d = 0; d < 6; d++) col_[i][d] = next[i][d];
}

bool Rubik::solved() const {
  for (int d = 0; d < 6; d++) {
    int first = -1;
    for (int i = 0; i < 27; i++) {
      if (!col_[i][d]) continue;
      if (first < 0) first = col_[i][d];
      else if (col_[i][d] != first) return false;
    }
  }
  return true;
}

int Rubik::count_colour(int c) const {
  int n = 0;
  for (int i = 0; i < 27; i++) for (int d = 0; d < 6; d++) n += col_[i][d] == c;
  return n;
}

bool Rubik::centres_ok() const {
  for (int d = 0; d < 6; d++) {
    int pos[3] = {1, 1, 1};
    pos[d >> 1] = (d & 1) ? 0 : 2;
    if (col_[cidx(pos)][d] != perm_[d]) return false;
  }
  return true;
}

void Rubik::begin_move(const Move &m) {
  cur_ = m;
  active_ = true;
  prog_ = 0;
  const int A = m.axis, b = (A + 1) % 3, c = (A + 2) % 3;
  for (int k = 0; k < 12; k++) {  // Guertel um die Achse A, gegen den Drehsinn b -> c, Zelle 0 beginnt bei (b = +1, c = -1)
    const int side = k / 3, j = k % 3;
    int pos[3], nax, neg;
    pos[A] = m.layer + 1;
    switch (side) {
      case 0: nax = b; neg = 0; pos[b] = 2; pos[c] = j; break;
      case 1: nax = c; neg = 0; pos[c] = 2; pos[b] = 2 - j; break;
      case 2: nax = b; neg = 1; pos[b] = 0; pos[c] = 2 - j; break;
      default: nax = c; neg = 1; pos[c] = 0; pos[b] = j; break;
    }
    ring_[k] = col_[cidx(pos)][nax * 2 + neg];
  }
}

void Rubik::finish_move() {
  apply(cur_);
  moves_done_++;
  active_ = false;
  prog_ = 0;
}

void Rubik::start_scramble() {
  n_ = 16 + (int)(rbits() % 7);  // 16..22 Zuege
  int pa = -1, pl = 9;
  for (int i = 0; i < n_; i++) {
    int a, l;
    do { a = (int)(rbits() % 3); l = (int)(rbits() % 3) - 1; } while (a == pa && l == pl);  // nie zweimal dieselbe Schicht hintereinander
    seq_[i] = {(int8_t)a, (int8_t)l, (int8_t)((rbits() & 1) ? 1 : -1)};
    pa = a;
    pl = l;
  }
  i_ = 0;
  phase_ = Scramble;
  begin_move(seq_[0]);
}

void Rubik::update(uint32_t dt_ms) {
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  flash_ = std::max(0.0f, flash_ - dt * 0.5f);
  switch (phase_) {
    case Hold:
      timer_ += dt;
      if (timer_ > hold_s_ || (in_.pad_on && (in_.pad_press & (kPadMain | kPadSide)) && timer_ > 0.8f)) { hold_s_ = 3.0f; start_scramble(); }
      break;
    case Scramble:
      prog_ += dt / kScrambleS;
      if (prog_ >= 1.0f) {
        finish_move();
        if (++i_ < n_) begin_move(seq_[i_]);
        else { phase_ = Pause; timer_ = 0; }
      }
      break;
    case Pause:
      timer_ += dt;
      if (timer_ > kPauseS) {
        phase_ = Solve;
        i_ = n_ - 1;
        Move m = seq_[i_];
        m.dir = (int8_t)-m.dir;
        begin_move(m);
      }
      break;
    case Solve:
      prog_ += dt / kSolveS;
      if (prog_ >= 1.0f) {
        finish_move();
        if (--i_ >= 0) {
          Move m = seq_[i_];
          m.dir = (int8_t)-m.dir;
          begin_move(m);
        } else {
          phase_ = Hold;
          timer_ = 0;
          flash_ = 1.0f;
        }
      }
      break;
  }
}

// Pixel setzen: colour 0 = schwarz, line 0..255 = Umrissstaerke. Innenflaeche schwach gefuellt, Kern des Umrisses zum Weissen hin aufgehellt.
void Rubik::put(uint8_t *p, int colour, int line) const {
  if (!colour) { p[0] = p[1] = p[2] = 0; return; }
  const int fl = (int)(flash_ * 90.0f);
  line = std::min(255, line + (line * fl >> 8));
  const int fill = 24 + fl / 3;
  const int v = fill + (((255 - fill) * line) >> 8);
  const int core = (line * line) >> 8;
  for (int k = 0; k < 3; k++) {
    const int base = pal_[colour][k];
    p[k] = (uint8_t)std::min(255, ((base * v) >> 8) + (((255 - base) * core * 77) >> 16));
  }
}

void Rubik::render(Frame &f) {
  uint8_t *out = f.raw();
  const bool moving = active_;
  const int A = cur_.axis, b = (A + 1) % 3, c = (A + 2) % 3;
  float th = 0, cs = 1, sn = 0, delta = 0, m = 1;
  if (moving) {
    const float e = prog_ * prog_ * (3.0f - 2.0f * prog_);
    th = (float)cur_.dir * e * kHalfPi;
    cs = std::cos(th);
    sn = std::sin(th);
    delta = 4.0f * th / 3.14159265f;  // Verschiebung entlang des Umfangs (Quadratumfang 8, eine Flaeche = 2)
    m = std::fabs(cs) + std::fabs(sn);  // Deckflaeche schrumpft waehrend der Drehung, damit die Ecken nicht ueber den Rand ragen
  }
  for (int fc = 0; fc < 6; fc++) {
    const FaceTab &t = ft_[fc];
    const PanelMap &pm = pm_[fc];
    // Art der Flaeche bei der laufenden Drehung: 0 = ruht, 1 = Deckflaeche dreht, 2 = Guertelflaeche
    int kind = 0, side = 0;
    if (moving) {
      if (t.n == A) kind = ((cur_.layer > 0 && t.sg > 0) || (cur_.layer < 0 && t.sg < 0)) ? 1 : 0;
      else {
        kind = 2;
        side = (t.n == b) ? (t.sg > 0 ? 0 : 2) : (t.sg > 0 ? 1 : 3);
      }
    }
    int base_pos[3];
    base_pos[t.n] = t.sg > 0 ? 2 : 0;
    const int dirn = t.n * 2 + (t.sg < 0 ? 1 : 0);
    SKIN_FACE_LOOP(pm, {
      if (kind == 1) {
        const float cu = t.p0a + u * t.rua, cv = t.p0b + v * t.rvb;
        const float pb = (t.ka == b) ? cu : cv, pc = (t.ka == b) ? cv : cu;
        const float qb = (pb * cs + pc * sn) * m, qc = (-pb * sn + pc * cs) * m;
        if (qb <= -1.0f || qb >= 1.0f || qc <= -1.0f || qc >= 1.0f) { p[0] = p[1] = p[2] = 0; }
        else {
          const float xb = (qb + 1.0f) * 1.5f, xc = (qc + 1.0f) * 1.5f;
          const int ib = (int)xb, ic = (int)xc;
          const float fb = xb - ib, fcc = xc - ic;
          const int lb = std::min(95, (int)(std::min(fb, 1.0f - fb) * kCellPx / m * 8.0f));
          const int lc = std::min(95, (int)(std::min(fcc, 1.0f - fcc) * kCellPx / m * 8.0f));
          int pos[3];
          pos[A] = cur_.layer > 0 ? 2 : 0;
          pos[b] = ib;
          pos[c] = ic;
          put(p, col_[cidx(pos)][A * 2 + (cur_.layer < 0 ? 1 : 0)], std::max(line_[lb], line_[lc]));
        }
      } else {
        const int ia = t.iu[u], ib = t.iv[v];
        bool dyn = false;
        if (kind == 2) dyn = ((A == t.ka ? ia : ib) == cur_.layer + 1);
        if (!dyn) {
          int pos[3];
          pos[t.n] = base_pos[t.n];
          pos[t.ka] = ia;
          pos[t.kb] = ib;
          put(p, col_[cidx(pos)][dirn], std::max(t.lu[u], t.lv[v]));
        } else {
          const bool a_is_u = (A == t.ka);
          const float oc = a_is_u ? t.p0b + v * t.rvb : t.p0a + u * t.rua;  // Koordinate entlang der anderen Achse in der Flaeche
          const int la = a_is_u ? t.lu[u] : t.lv[v];                        // Umriss in Achsrichtung (Gruppe der Schicht)
          float lam = side == 0 ? oc + 1.0f : side == 1 ? 3.0f - oc : side == 2 ? 5.0f - oc : oc + 7.0f;
          lam -= delta;
          lam -= 8.0f * std::floor(lam * 0.125f);
          const float x = lam * 1.5f;
          int k = (int)x;
          if (k > 11) k = 11;
          const float fr = x - (float)k;
          const int li = std::min(95, (int)(std::min(fr, 1.0f - fr) * kCellPx * 8.0f));
          put(p, ring_[k], std::max(la, (int)line_[li]));
        }
      }
    });
  }
}

}  // namespace cube
