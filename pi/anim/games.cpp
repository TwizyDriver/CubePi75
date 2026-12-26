#include "games.h"
#include "pad.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace cube {

namespace {

// Genau eine Zelle weiter und auf der Zellmitte einrasten (Richtung achsenparallel)
void step_cell(const SkinGeo &sk, float p[3], float h[3], int &face) {
  move_on_skin(sk, p, h, face, SkinGeo::kPitch);
  int c = sk.cell_of(p, face);
  sk.cell_pos(c, p);
  face = c >> 12;
  for (int i = 0; i < 3; i++) h[i] = std::round(h[i]);
  h[face % 3] = 0;
}

void turn90(float h[3], int face, int dir) {  // dir = +1 / -1
  float o[3];
  SkinGeo::rotate(h, face, 0.0f, (float)dir, o);
  for (int i = 0; i < 3; i++) h[i] = std::round(o[i]);
}

void axis_heading(uint32_t &rng, int face, float h[3]) {
  rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
  int ax = (face + 1 + (int)((rng >> 8) & 1)) % 3;
  h[0] = h[1] = h[2] = 0;
  h[ax] = ((rng >> 12) & 1) ? 1.0f : -1.0f;
}

}  // namespace

// ------------------------------------------------------------------- Tron

Tron::Tron(const CubeLayout &layout, uint32_t seed) {
  rng_ = seed * 2654435761U + 2820U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  ensure();
}

bool Tron::ensure() {
  bool fresh;
  uint8_t *m = life_pool_acquire(this, fresh);
  if (!m) return false;
  tf_.inten = m;
  tf_.hue = m + SkinGeo::CELLS;
  if (fresh) new_round();
  return true;
}

int Tron::alive() const {
  int n = 0;
  for (const Cyc &c : c_) n += c.alive;
  return n;
}

void Tron::new_round() {
  if (tf_.inten) tf_.clear();
  static const uint8_t hues[kCycles] = {8, 90, 150, 215};  // rot/orange, gruen, cyan/blau, magenta
  int used[kCycles];
  for (int i = 0; i < kCycles; i++) {
    Cyc &c = c_[i];
    for (int tries = 0; tries < 30; tries++) {
      c.face = (int)(rbits() % 6);
      skin_.place(c.face, 8 + (int)(rnd() * 48), 8 + (int)(rnd() * 48), c.p);
      c.cell = skin_.cell_of(c.p, c.face);
      skin_.cell_pos(c.cell, c.p);
      bool ok = true;
      for (int j = 0; j < i; j++) {
        float d[3] = {c.p[0] - c_[j].p[0], c.p[1] - c_[j].p[1], c.p[2] - c_[j].p[2]};
        if (d[0] * d[0] + d[1] * d[1] + d[2] * d[2] < 0.5f * 0.5f) ok = false;
      }
      if (ok) break;
    }
    axis_heading(rng_, c.face, c.h);
    c.alive = true;
    c.hue = hues[i];
    used[i] = c.cell;
    if (tf_.inten) tf_.deposit(c.cell, 170, c.hue);
  }
  (void)used;
  round_t_ = 0;
  fading_ = false;
  fade_ = 0;
  rounds_++;
}

int Tron::free_run(const float p0[3], const float h0[3], int face0, int max_steps) const {
  float p[3] = {p0[0], p0[1], p0[2]}, h[3] = {h0[0], h0[1], h0[2]};
  int face = face0, n = 0;
  for (; n < max_steps; n++) {
    step_cell(skin_, p, h, face);
    int c = skin_.cell_of(p, face);
    if (tf_.inten[c] > 0) break;
  }
  return n;
}

void Tron::tick() {
  for (int ci = 0; ci < kCycles; ci++) {
    Cyc &c = c_[ci];
    if (!c.alive) continue;
    if (ci == 0 && in_.pad_on) {  // Fahrer 0 gehoert dem Spieler: Controller-Richtung (rueckwaerts geht nicht), kein Ausweichen von selbst
      float nh[3];
      if ((in_.pad_dx || in_.pad_dy) && pad_grid_dir(c.face, in_.pad_dx, in_.pad_dy, c.h, nh))
        for (int i = 0; i < 3; i++) c.h[i] = nh[i];
    } else {
      int straight = free_run(c.p, c.h, c.face, 12);
      if (straight == 0 || (straight < 4 && rnd() < 0.5f) || rnd() < 0.03f) {
        float hl[3] = {c.h[0], c.h[1], c.h[2]}, hr[3] = {c.h[0], c.h[1], c.h[2]};
        turn90(hl, c.face, -1);
        turn90(hr, c.face, +1);
        int fl = free_run(c.p, hl, c.face, 12), fr = free_run(c.p, hr, c.face, 12);
        if (straight == 0 && fl == 0 && fr == 0) {  // eingesperrt: Explosion
          c.alive = false;
          int nb[4];
          skin_.neighbors4(c.cell, nb);
          tf_.deposit(c.cell, 255, c.hue);
          for (int k = 0; k < 4; k++) tf_.deposit(nb[k], 255, c.hue);
          continue;
        }
        bool take_left = fl > fr || (fl == fr && rnd() < 0.5f);
        if (straight == 0 || std::max(fl, fr) > straight + 2 || rnd() < 0.5f) {
          const float *nh = take_left ? hl : hr;
          if ((take_left ? fl : fr) > 0 || straight == 0) { for (int i = 0; i < 3; i++) c.h[i] = nh[i]; }
        }
      }
    }
    step_cell(skin_, c.p, c.h, c.face);
    c.cell = skin_.cell_of(c.p, c.face);
    if (tf_.inten[c.cell] > 0) {  // Unfall (zwei Fahrer auf derselben Zelle)
      c.alive = false;
      tf_.deposit(c.cell, 255, c.hue);
      continue;
    }
    tf_.deposit(c.cell, 170, c.hue);
  }
}

void Tron::update(uint32_t dt_ms) {
  if (!ensure()) return;
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  round_t_ += dt;
  if (fading_) {
    fade_ += dt;
    tf_.decay(std::exp(-dt / 0.35f));
    if (fade_ > 1.8f) new_round();
    return;
  }
  acc_ += 26.0f * dt;
  int n = (int)acc_;
  acc_ -= (float)n;
  if (n > 5) n = 5;
  for (int i = 0; i < n; i++) tick();
  if (alive() <= 1 || round_t_ > 90.0f) fading_ = true;
}

void Tron::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!ensure()) return;
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const uint8_t *t = tf_.inten + (fc << 12), *hu = tf_.hue + (fc << 12);
    SKIN_FACE_LOOP(m, {
      int k = (v << 6) | u;
      int val = t[k];
      const uint8_t *c = hp_.c[hu[k]];
      int white = val > 200 ? (val - 200) * 4 : 0;
      p[0] = clamp8i((c[0] * val >> 8) + white);
      p[1] = clamp8i((c[1] * val >> 8) + white);
      p[2] = clamp8i((c[2] * val >> 8) + white);
    });
  }
  if (!fading_)
    for (int ci = 0; ci < kCycles; ci++) {  // Koepfe weiss; der Kopf des Spielers blinkt
      const Cyc &c = c_[ci];
      if (!c.alive) continue;
      if (ci == 0 && in_.pad_on && ((int)(round_t_ * 6.0f) & 1)) continue;
      int fc = c.cell >> 12, v = (c.cell >> 6) & 63, u = c.cell & 63;
      uint8_t *p = out + pm_[fc].base + u * pm_[fc].du + v * pm_[fc].dv;
      p[0] = p[1] = p[2] = 255;
    }
}

// ------------------------------------------------------------------- Ameise

Ants::Ants(const CubeLayout &layout, uint32_t seed) {
  rng_ = seed * 2654435761U + 1986U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  ensure();
}

bool Ants::ensure() {
  bool fresh;
  uint8_t *m = life_pool_acquire(this, fresh);
  if (!m) return false;
  cells_ = m;
  if (fresh) reset();
  return true;
}

void Ants::reset() {
  if (cells_) std::memset(cells_, 0, SkinGeo::CELLS);
  static const uint8_t hues[kAnts] = {20, 100, 190};
  for (int i = 0; i < kAnts; i++) {
    Ant &a = a_[i];
    a.face = (int)(rbits() % 6);
    skin_.place(a.face, 8 + (int)(rnd() * 48), 8 + (int)(rnd() * 48), a.p);
    int c = skin_.cell_of(a.p, a.face);
    skin_.cell_pos(c, a.p);
    axis_heading(rng_, a.face, a.h);
    a.hue = hues[i];
  }
  steps_ = 0;
  age_ = 0;
}

int Ants::colored() const {
  int n = 0;
  if (cells_) for (int i = 0; i < SkinGeo::CELLS; i++) n += cells_[i] != 0;
  return n;
}

void Ants::step_ant(Ant &a) {
  int c = skin_.cell_of(a.p, a.face);
  if (cells_[c] == 0) { turn90(a.h, a.face, +1); cells_[c] = a.hue; }
  else { turn90(a.h, a.face, -1); cells_[c] = 0; }
  step_cell(skin_, a.p, a.h, a.face);
  steps_++;
}

void Ants::update(uint32_t dt_ms) {
  if (!ensure()) return;
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  age_ += dt;
  if (age_ > 300.0f) { reset(); return; }  // alle 5 Minuten von vorn
  acc_ += (age_ < 5.0f ? 150.0f : 1600.0f) * dt;  // anfangs langsam (man sieht die Ameisen), dann schnell
  int n = (int)acc_;
  acc_ -= (float)n;
  if (n > 120) n = 120;
  for (int i = 0; i < n; i++)
    for (Ant &a : a_) step_ant(a);
}

void Ants::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!ensure()) return;
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const uint8_t *t = cells_ + (fc << 12);
    SKIN_FACE_LOOP(m, {
      int val = t[(v << 6) | u];
      if (val) {
        const uint8_t *c = hp_.c[val];
        p[0] = (uint8_t)(c[0] * 200 >> 8); p[1] = (uint8_t)(c[1] * 200 >> 8); p[2] = (uint8_t)(c[2] * 200 >> 8);
      } else {
        p[0] = 3; p[1] = 3; p[2] = 8;
      }
    });
  }
  for (const Ant &a : a_) {  // Ameisen hell
    int c = skin_.cell_of(a.p, a.face);
    int fc = c >> 12, v = (c >> 6) & 63, u = c & 63;
    uint8_t *p = out + pm_[fc].base + u * pm_[fc].du + v * pm_[fc].dv;
    p[0] = p[1] = p[2] = 255;
  }
}

// ------------------------------------------------------------------- Flummis

Bouncers::Bouncers(const CubeLayout &layout, uint32_t seed) {
  rng_ = seed * 2654435761U + 4711U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  for (int i = 0; i < kBalls; i++) {
    Ball &b = b_[i];
    for (int k = 0; k < 3; k++) { b.p[k] = (rnd() * 2.0f - 1.0f) * (1.0f - kRadius); b.v[k] = (rnd() - 0.5f) * 3.0f; }
    b.hue = (uint8_t)(i * 256 / kBalls);
  }
}

void Bouncers::update(uint32_t dt_ms) {
  float dt = dt_ms * 0.001f;
  if (dt > 0.05f) dt = 0.05f;
  shake_cool_ -= dt;
  const float g = 5.5f;
  const int sub = 2;
  const float h = dt / sub;
  if (in_.shake > 0.5f && shake_cool_ <= 0) {
    shake_cool_ = 0.3f;
    for (Ball &b : b_) for (int k = 0; k < 3; k++) b.v[k] += (rnd() - 0.5f) * 5.0f;
  }
  for (int s = 0; s < sub; s++) {
    for (Ball &b : b_) {
      for (int k = 0; k < 3; k++) {
        b.v[k] += in_.down[k] * g * h;
        b.v[k] *= std::exp(-0.12f * h);  // etwas Luftwiderstand
        b.p[k] += b.v[k] * h;
        const float lim = 1.0f - kRadius;
        if (b.p[k] > lim) { b.p[k] = lim; if (b.v[k] > 0) b.v[k] = -b.v[k] * 0.88f; }
        if (b.p[k] < -lim) { b.p[k] = -lim; if (b.v[k] < 0) b.v[k] = -b.v[k] * 0.88f; }
      }
      // Ruhende Baelle nicht einschlafen lassen, solange noch Schwung gewuenscht ist: kleine Stoesse am Boden
      float sp2 = b.v[0] * b.v[0] + b.v[1] * b.v[1] + b.v[2] * b.v[2];
      if (sp2 < 0.02f && std::fabs(in_.down[0]) + std::fabs(in_.down[1]) + std::fabs(in_.down[2]) > 0.3f) {
        b.v[0] += (rnd() - 0.5f) * 3.0f; b.v[1] += (rnd() - 0.5f) * 3.0f; b.v[2] += (rnd() - 0.5f) * 3.0f;
      }
    }
    for (int i = 0; i < kBalls; i++)
      for (int j = i + 1; j < kBalls; j++) {
        float d[3] = {b_[i].p[0] - b_[j].p[0], b_[i].p[1] - b_[j].p[1], b_[i].p[2] - b_[j].p[2]};
        float r2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2], R = 2 * kRadius;
        if (r2 < R * R && r2 > 1e-8f) {
          float r = std::sqrt(r2), n[3] = {d[0] / r, d[1] / r, d[2] / r};
          float rv = (b_[i].v[0] - b_[j].v[0]) * n[0] + (b_[i].v[1] - b_[j].v[1]) * n[1] + (b_[i].v[2] - b_[j].v[2]) * n[2];
          float push = (R - r) * 0.5f;
          for (int k = 0; k < 3; k++) { b_[i].p[k] += n[k] * push; b_[j].p[k] -= n[k] * push; }
          if (rv < 0) for (int k = 0; k < 3; k++) { b_[i].v[k] -= rv * n[k]; b_[j].v[k] += rv * n[k]; }  // gleich schwere Baelle tauschen die Normalgeschwindigkeit
        }
      }
  }
}

void Bouncers::render(Frame &f) {
  uint8_t *out = f.raw();
  // Hintergrund: echtes Schwarz (ein Grundton von 2/2/6 leuchtete auf den Panels sichtbar blau)
  memset(out, 0, (size_t)W * H * 3);
  const float Rg = 0.75f, Rg2 = Rg * Rg, pitch = SkinGeo::kPitch;
  for (const Ball &b : b_) {
    const uint8_t *col = hp_.c[b.hue];
    for (int fc = 0; fc < 6; fc++) {
      const SkinGeo::Face &g = skin_.g[fc];
      const int n = fc % 3;
      const float dn = b.p[n] - SkinGeo::sign(fc);  // Abstand zur Ebene
      const float d2n = dn * dn;
      if (d2n >= Rg2) continue;
      // Lot des Mittelpunkts auf die Flaeche -> Pixelkoordinaten
      float rel[3] = {b.p[0] - g.p0[0], b.p[1] - g.p0[1], b.p[2] - g.p0[2]};
      float cu = SkinGeo::dot(rel, g.ru) / (pitch * pitch), cv = SkinGeo::dot(rel, g.rv) / (pitch * pitch);
      float rr = std::sqrt(Rg2 - d2n) / pitch;
      int u0 = std::max(0, (int)(cu - rr)), u1 = std::min(FACE - 1, (int)(cu + rr) + 1);
      int v0 = std::max(0, (int)(cv - rr)), v1 = std::min(FACE - 1, (int)(cv + rr) + 1);
      const PanelMap &m = pm_[fc];
      const float inv = 1.0f / Rg2;
      for (int v = v0; v <= v1; v++) {
        float dv = (v - cv) * pitch;
        for (int u = u0; u <= u1; u++) {
          float du = (u - cu) * pitch;
          float d2 = d2n + du * du + dv * dv;
          if (d2 >= Rg2) continue;
          float q = 1.0f - d2 * inv;
          q *= q;
          int a = (int)(q * 255.0f);
          uint8_t *p = out + m.base + u * m.du + v * m.dv;
          int core = d2 < 0.045f ? (int)((0.045f - d2) * 3000.0f) : 0;  // heller Kern, wo der Ball die Wand beruehrt
          p[0] = clamp8i(p[0] + (col[0] * a >> 8) + core);
          p[1] = clamp8i(p[1] + (col[1] * a >> 8) + core);
          p[2] = clamp8i(p[2] + (col[2] * a >> 8) + core);
        }
      }
    }
  }
}

// ------------------------------------------------------------------- Lebensspiel

ConwayLife::ConwayLife(const CubeLayout &layout, uint32_t seed) : graph(N, 1.5f) {
  rng_ = seed * 2654435761U + 3333U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  // Alter -> Farbe: neu weiss-cyan, dann gruen, gelb, orange, rot, dunkelrot
  static const ColorStop st[] = {{0, 0, 0, 0}, {1, 220, 255, 255}, {6, 40, 230, 160}, {30, 220, 230, 40}, {90, 240, 120, 20}, {180, 200, 30, 20}, {255, 110, 10, 40}};
  build_palette(pal_, st, 7, false);
  ensure();
}

ConwayLife::~ConwayLife() {}

bool ConwayLife::ensure() {
  bool fresh;
  uint8_t *m = life_pool_acquire(this, fresh);
  if (!m) return false;
  if (fresh) flip_ = false;
  uint8_t *a = m, *b = m + CELLS;
  alive_ = flip_ ? b : a;
  next_ = flip_ ? a : b;
  age_ = m + 2 * CELLS;
  if (fresh) seed(30);
  return true;
}

void ConwayLife::seed(int percent) {
  if (!alive_) return;
  for (int i = 0; i < CELLS; i++) {
    bool on = (int)(rbits() % 100) < percent;
    alive_[i] = on;
    age_[i] = on ? 1 : 0;
  }
  gen_ = 0;
  calm_ = 0;
}

int ConwayLife::population() const {
  int n = 0;
  if (alive_) for (int i = 0; i < CELLS; i++) n += alive_[i];
  return n;
}

void ConwayLife::step() {
  if (!ensure()) return;
  int changes = 0;
  for (int i = 0; i < CELLS; i++) {
    int n = 0;
    for (uint32_t k = graph.off[i]; k < graph.off[i + 1]; k++) n += alive_[graph.idx[k]];
    bool a = alive_[i];
    bool nx = a ? (n == 2 || n == 3) : (n == 3);
    next_[i] = nx;
    if (nx != a) changes++;
    age_[i] = nx ? (a ? (age_[i] < 255 ? age_[i] + 1 : 255) : 1) : 0;
  }
  flip_ = !flip_;
  std::swap(alive_, next_);
  gen_++;
  // Stillstand oder Schwingen mit wenig Aenderungen erkennen
  if (changes < 6 || changes == last_changes_) calm_++; else calm_ = 0;
  last_changes_ = changes;
}

void ConwayLife::update(uint32_t dt_ms) {
  if (!ensure()) return;
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  acc_ += 9.0f * dt;
  int n = (int)acc_;
  acc_ -= (float)n;
  if (n > 3) n = 3;
  for (int i = 0; i < n; i++) step();
  if (in_.shake > 0.6f) {  // Schuetteln streut neues Leben ein
    for (int k = 0; k < 120; k++) { int c = (int)(rbits() % CELLS); alive_[c] = 1; age_[c] = 1; }
    calm_ = 0;
  }
  if (calm_ > 25 || population() < CELLS / 50) seed(28);
}

void ConwayLife::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!ensure()) return;
  const Up2x &U = up2x();
  (void)U;
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const uint8_t *ag = age_ + fc * N * N;
    SKIN_FACE_LOOP(m, {
      int a = ag[(v >> 1) * N + (u >> 1)];
      const uint8_t *c = pal_[a];
      // 2x2-Bloecke mit schmalem Rand, damit die Zellen einzeln erkennbar bleiben
      bool edge = ((u & 1) == 1) && ((v & 1) == 1);
      if (a && edge) { p[0] = c[0] >> 2; p[1] = c[1] >> 2; p[2] = c[2] >> 2; }
      else { p[0] = c[0]; p[1] = c[1]; p[2] = c[2]; }
    });
  }
}

}  // namespace cube
