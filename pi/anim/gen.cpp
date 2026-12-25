#include "gen.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace cube {

namespace {

constexpr float kPi = 3.14159265f;

inline float dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline void norm3(float v[3]) {
  const float l = std::sqrt(dot3(v, v));
  if (l > 1e-9f) for (int i = 0; i < 3; i++) v[i] /= l;
}
inline void cross3(const float a[3], const float b[3], float o[3]) {
  o[0] = a[1] * b[2] - a[2] * b[1];
  o[1] = a[2] * b[0] - a[0] * b[2];
  o[2] = a[0] * b[1] - a[1] * b[0];
}
inline float mix(float a, float b, float t) { return a + (b - a) * t; }
inline float smooth01(float x) { x = clampf(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

void rotate_about(const float v[3], const float axis[3], float ang, float out[3]) {
  const float c = std::cos(ang), s = std::sin(ang);
  float x[3];
  cross3(axis, v, x);
  const float d = dot3(axis, v);
  for (int i = 0; i < 3; i++) out[i] = v[i] * c + x[i] * s + axis[i] * d * (1.0f - c);
}

void fib_point(int i, int n, float p[3]) {
  const float zz = 1.0f - 2.0f * (i + 0.5f) / n, rr = std::sqrt(std::max(0.0f, 1.0f - zz * zz)), ga = (float)i * 2.39996323f;
  p[0] = rr * std::cos(ga); p[1] = rr * std::sin(ga); p[2] = zz;
}

}  // namespace

// ------------------------------------------------------------------------ Reaktion-Diffusion (Gray-Scott)

namespace {
struct Preset { float f, k; };
// getestet (numpy, 96x96, 5000 Schritte): Streifen, Labyrinth, Loecher, dichte Punkte, Punkte; die dazwischenliegenden "Teilung"-Werte (0.0367/0.0649 u. a.) sterben aus
const Preset kPresets[5] = {{0.0260f, 0.0550f}, {0.0290f, 0.0570f}, {0.0390f, 0.0580f}, {0.0460f, 0.0630f}, {0.0250f, 0.0600f}};
}  // namespace

Reaction::Reaction(const CubeLayout &layout, uint32_t seed) : SkinShow(layout, seed) {
  const int N = SkinGeo::CELLS;
  A_.assign(N, 1.0f); B_.assign(N, 0.0f); A2_.assign(N, 1.0f); B2_.assign(N, 0.0f);
  nb_.resize((size_t)N * 4);
  for (int c = 0; c < N; c++) skin_.neighbors4(c, &nb_[4 * (size_t)c]);
  static const ColorStop s0[] = {{0, 4, 8, 25}, {90, 10, 60, 120}, {170, 40, 190, 230}, {255, 250, 255, 255}};
  static const ColorStop s1[] = {{0, 10, 3, 2}, {80, 120, 20, 10}, {170, 255, 120, 20}, {255, 255, 240, 150}};
  static const ColorStop s2[] = {{0, 3, 10, 8}, {90, 0, 90, 70}, {170, 60, 230, 150}, {255, 230, 255, 230}};
  static const ColorStop s3[] = {{0, 12, 2, 18}, {80, 100, 10, 120}, {170, 255, 70, 160}, {255, 255, 230, 120}};
  static const ColorStop s4[] = {{0, 2, 6, 16}, {90, 0, 70, 160}, {170, 0, 200, 255}, {255, 230, 255, 255}};
  const ColorStop *ss[5] = {s0, s1, s2, s3, s4};
  for (int i = 0; i < 5; i++) build_palette(pal_[i], ss[i], 4, false);
  reseed(0);
}

void Reaction::blob(const float d[3], float radius) {
  const float *dirs = holo_dirs().d.data();
  const float cr = std::cos(radius);
  for (int c = 0; c < SkinGeo::CELLS; c++) {
    const float *w = dirs + 3 * (size_t)c;
    if (dot3(w, d) > cr) { A_[c] = 0.45f; B_[c] = 0.5f + 0.1f * rnd(); }
  }
}

void Reaction::reseed(int preset) {
  preset_ = preset;
  f_ = kPresets[preset].f; k_ = kPresets[preset].k;
  age_ = 0;
  std::fill(A_.begin(), A_.end(), 1.0f);
  std::fill(B_.begin(), B_.end(), 0.0f);
  for (int i = 0; i < 30; i++) {
    float d[3] = {rnd() * 2.0f - 1.0f, rnd() * 2.0f - 1.0f, rnd() * 2.0f - 1.0f};
    norm3(d);
    blob(d, 0.10f + 0.04f * rnd());
  }
}

void Reaction::step() {
  const float Da = 0.24f, Db = 0.12f;
  const int N = SkinGeo::CELLS;
  const float *A = A_.data(), *B = B_.data();
  float *A2 = A2_.data(), *B2 = B2_.data();
  const int *nb = nb_.data();
  const float f = f_, fk = f_ + k_;
  for (int i = 0; i < N; i++) {
    const int *n = nb + 4 * i;
    const float a = A[i], b = B[i];
    const float la = A[n[0]] + A[n[1]] + A[n[2]] + A[n[3]] - 4.0f * a;
    const float lb = B[n[0]] + B[n[1]] + B[n[2]] + B[n[3]] - 4.0f * b;
    const float r = a * b * b;
    A2[i] = a + Da * la - r + f * (1.0f - a);
    B2[i] = b + Db * lb + r - fk * b;
  }
  A_.swap(A2_);
  B_.swap(B2_);
}

void Reaction::tick(float dt) {
  if (!beat_init_) { last_beat_ = in_.beat_id; beat_init_ = true; }
  shake_cool_ -= dt;
  if (in_.shake > 0.6f && shake_cool_ <= 0) {  // Schuetteln: neue Keime
    for (int i = 0; i < 6; i++) { float d[3] = {rnd() * 2.0f - 1.0f, rnd() * 2.0f - 1.0f, rnd() * 2.0f - 1.0f}; norm3(d); blob(d, 0.11f); }
    shake_cool_ = 1.0f;
  }
  if (in_.beat_id != last_beat_) {
    last_beat_ = in_.beat_id;
    for (int i = 0; i < 3; i++) { float d[3] = {rnd() * 2.0f - 1.0f, rnd() * 2.0f - 1.0f, rnd() * 2.0f - 1.0f}; norm3(d); blob(d, 0.10f); }
  }
  age_ += dt;
  if (age_ > 70.0f) reseed((preset_ + 1) % 5);
  const int n = dt > 0.028f ? std::max(1, steps_per_frame_ / 2) : steps_per_frame_;  // bei langsamen Bildern weniger Schritte
  for (int i = 0; i < n; i++) step();
}

void Reaction::draw() {
  const uint8_t(*pal)[3] = pal_[preset_];
  const float fade = age_ < 1.5f ? age_ / 1.5f : 1.0f;
  const float out = age_ > 68.0f ? clampf((70.0f - age_) / 2.0f, 0.0f, 1.0f) : 1.0f;
  const float k = fade * out;
  for (int c = 0; c < SkinGeo::CELLS; c++) {
    const int idx = (int)std::min(255.0f, B_[c] * 760.0f);
    rgb_[3 * (size_t)c] = (uint8_t)(pal[idx][0] * k);
    rgb_[3 * (size_t)c + 1] = (uint8_t)(pal[idx][1] * k);
    rgb_[3 * (size_t)c + 2] = (uint8_t)(pal[idx][2] * k);
  }
}

float Reaction::mean_b() const {
  double s = 0;
  for (float v : B_) s += v;
  return (float)(s / B_.size());
}
float Reaction::var_b() const {
  const double m = mean_b();
  double s = 0;
  for (float v : B_) s += (v - m) * (v - m);
  return (float)(s / B_.size());
}

// ------------------------------------------------------------------------ Lorenz

Lorenz::Lorenz(const CubeLayout &layout, uint32_t seed) : SkinShow(layout, seed) {
  buf_.assign((size_t)SkinGeo::CELLS * 3, 0);
  for (int i = 0; i < kTrails; i++) {
    trail_[i].x = 1.0f + 0.6f * i; trail_[i].y = 1.0f - 0.4f * i; trail_[i].z = 1.0f + 0.3f * i;
    for (int k = 0; k < 800; k++) integrate(trail_[i], 0.005f);  // auf den Attraktor einschwingen
  }
}

void Lorenz::integrate(Trail &t, float h) {
  auto f = [](const float p[3], float o[3]) { o[0] = 10.0f * (p[1] - p[0]); o[1] = p[0] * (28.0f - p[2]) - p[1]; o[2] = p[0] * p[1] - 2.6666667f * p[2]; };
  const float p0[3] = {t.x, t.y, t.z};
  float k1[3], k2[3], k3[3], k4[3], q[3];
  f(p0, k1);
  for (int i = 0; i < 3; i++) q[i] = p0[i] + 0.5f * h * k1[i];
  f(q, k2);
  for (int i = 0; i < 3; i++) q[i] = p0[i] + 0.5f * h * k2[i];
  f(q, k3);
  for (int i = 0; i < 3; i++) q[i] = p0[i] + h * k3[i];
  f(q, k4);
  t.x = p0[0] + h / 6.0f * (k1[0] + 2 * k2[0] + 2 * k3[0] + k4[0]);
  t.y = p0[1] + h / 6.0f * (k1[1] + 2 * k2[1] + 2 * k3[1] + k4[1]);
  t.z = p0[2] + h / 6.0f * (k1[2] + 2 * k2[2] + 2 * k3[2] + k4[2]);
}

void Lorenz::tick(float dt) {
  rot_ += 0.10f * dt;
  acc_ += dt * 0.55f * (1.0f + 2.0f * in_.shake);
  const float h = 0.005f;
  while (acc_ >= h) {
    acc_ -= h;
    for (Trail &t : trail_) {
      integrate(t, h);
      t.pts.push_back(t.x); t.pts.push_back(t.y); t.pts.push_back(t.z);
      if (t.pts.size() > (size_t)kLen * 3) t.pts.erase(t.pts.begin(), t.pts.begin() + 3);
    }
  }
}

void Lorenz::plotc(const float d[3], float r, float g, float b) {
  int face;
  float p[3];
  if (!project_dir(d, face, p)) return;
  const int c = skin_.cell_of(p, face);
  uint8_t *o = &buf_[3 * (size_t)c];
  o[0] = std::max(o[0], to8(r)); o[1] = std::max(o[1], to8(g)); o[2] = std::max(o[2], to8(b));
  int nb[4];
  skin_.neighbors4(c, nb);
  for (int k = 0; k < 4; k++) {
    uint8_t *q = &buf_[3 * (size_t)nb[k]];
    q[0] = std::max(q[0], to8(r * 0.35f)); q[1] = std::max(q[1], to8(g * 0.35f)); q[2] = std::max(q[2], to8(b * 0.35f));
  }
}

void Lorenz::draw() {
  std::fill(buf_.begin(), buf_.end(), 0);
  static const float tail[kTrails][3] = {{20, 60, 255}, {180, 20, 220}, {255, 80, 10}};
  static const float head[kTrails][3] = {{120, 255, 255}, {255, 150, 255}, {255, 240, 120}};
  const float cr = std::cos(rot_), sr = std::sin(rot_);
  auto mapd = [&](const float *p, float d[3]) {
    const float xr = (p[0] * cr - p[1] * sr) * 2.5f, yr = (p[0] * sr + p[1] * cr) * 2.5f, zr = p[2] + 10.0f;
    for (int k = 0; k < 3; k++) d[k] = xr * e1_[k] + yr * e2_[k] + zr * up_[k];
    norm3(d);
  };
  for (int ti = 0; ti < kTrails; ti++) {
    const Trail &t = trail_[ti];
    const size_t n = t.pts.size() / 3;
    float prev[3] = {0, 0, 0};
    for (size_t i = 0; i < n; i++) {
      float d[3];
      mapd(&t.pts[3 * i], d);
      const float a = (float)(i + 1) / (float)n;
      const float m = std::pow(a, 1.6f), ch = std::pow(a, 2.2f);
      const float r = mix(tail[ti][0], head[ti][0], ch) * m, g = mix(tail[ti][1], head[ti][1], ch) * m, b = mix(tail[ti][2], head[ti][2], ch) * m;
      plotc(d, r, g, b);
      if (i > 0 && dot3(d, prev) < 0.9996f) {  // Luecke zwischen zwei Punkten fuellen
        float mid[3] = {d[0] + prev[0], d[1] + prev[1], d[2] + prev[2]};
        norm3(mid);
        plotc(mid, r, g, b);
      }
      for (int k = 0; k < 3; k++) prev[k] = d[k];
    }
    if (n > 0) {  // heller Kopf
      float d[3];
      mapd(&t.pts[3 * (n - 1)], d);
      plotc(d, 255, 255, 255);
    }
  }
  for (int c = 0; c < SkinGeo::CELLS; c++) {
    const uint8_t *o = &buf_[3 * (size_t)c];
    rgb_[3 * (size_t)c] = (uint8_t)(o[0] * 0.97f);       // Hintergrund echtes Schwarz
    rgb_[3 * (size_t)c + 1] = (uint8_t)(o[1] * 0.97f);
    rgb_[3 * (size_t)c + 2] = (uint8_t)(o[2] * 0.97f);
  }
}

// ------------------------------------------------------------------------ Voronoi

Voronoi::Voronoi(const CubeLayout &layout, uint32_t seed) : SkinShow(layout, seed) {
  static const float pal[6][3] = {{40, 220, 255}, {255, 60, 200}, {150, 255, 60}, {255, 140, 30}, {80, 90, 255}, {30, 255, 170}};
  for (int i = 0; i < kSeeds; i++) {
    fib_point(i, kSeeds, base_[i]);
    for (int k = 0; k < 3; k++) base_[i][k] += 0.22f * (rnd() - 0.5f);
    norm3(base_[i]);
    for (int k = 0; k < 3; k++) axis_[i][k] = rnd() * 2.0f - 1.0f;
    norm3(axis_[i]);
    omega_[i] = (0.04f + 0.10f * rnd()) * (rnd() < 0.5f ? -1.0f : 1.0f);
    for (int k = 0; k < 3; k++) hue_[i][k] = pal[(int)(rbits() % 6)][k];
    for (int k = 0; k < 3; k++) seed_dir_[i][k] = base_[i][k];
  }
}

void Voronoi::tick(float dt) {
  const float target = 1.0f + 3.0f * in_.shake;
  speed_ += (target - speed_) * (1.0f - std::exp(-dt / 0.5f));
  phase_ += dt * speed_;
  for (int i = 0; i < kSeeds; i++) rotate_about(base_[i], axis_[i], omega_[i] * phase_, seed_dir_[i]);
}

void Voronoi::draw() {
  const float *dirs = holo_dirs().d.data();
  int edges = 0;
  float breathe[kSeeds];
  for (int i = 0; i < kSeeds; i++) breathe[i] = 0.6f + 0.4f * std::sin(t_ * 0.9f + i * 1.7f);
  for (int c = 0; c < SkinGeo::CELLS; c++) {
    const float *w = dirs + 3 * (size_t)c;
    float m1 = -2, m2 = -2;
    int i1 = 0;
    for (int i = 0; i < kSeeds; i++) {
      const float d = dot3(w, seed_dir_[i]);
      if (d > m1) { m2 = m1; m1 = d; i1 = i; }
      else if (d > m2) m2 = d;
    }
    const float e = m1 - m2;
    const float memb = std::exp(-e / 0.010f) * (0.75f + 0.25f * breathe[i1]);
    const float dens = clampf((m1 - 0.86f) / 0.14f, 0.0f, 1.0f);
    const float fill = 0.06f + 0.26f * dens * dens * breathe[i1];
    const float core = std::exp(-(1.0f - m1) / 0.0035f);
    const float *C = hue_[i1];
    float r = 3.0f + C[0] * fill + (C[0] * 0.45f + 120.0f) * memb + (C[0] * 0.5f + 128.0f) * core;
    float g = 4.0f + C[1] * fill + (C[1] * 0.45f + 190.0f) * memb + (C[1] * 0.5f + 128.0f) * core;
    float b = 8.0f + C[2] * fill + (C[2] * 0.45f + 210.0f) * memb + (C[2] * 0.5f + 128.0f) * core;
    if (memb > 0.5f) edges++;
    rgb_[3 * (size_t)c] = to8(r);
    rgb_[3 * (size_t)c + 1] = to8(g);
    rgb_[3 * (size_t)c + 2] = to8(b);
  }
  edge_cells_ = edges;
}

// ------------------------------------------------------------------------ Glasfaser

FiberNet::FiberNet(const CubeLayout &layout, uint32_t seed) : SkinShow(layout, seed) {
  base_.assign(SkinGeo::CELLS, 0);
  trail_.assign((size_t)SkinGeo::CELLS * 3, 0);
  for (int i = 0; i < kNodes; i++) fib_point(i, kNodes, node_dir_[i]);
  // Kanten: jeder Knoten zu seinen 3 naechsten Nachbarn
  for (int i = 0; i < kNodes; i++) {
    int best[3] = {-1, -1, -1};
    float bd[3] = {-2, -2, -2};
    for (int j = 0; j < kNodes; j++) {
      if (j == i) continue;
      const float d = dot3(node_dir_[i], node_dir_[j]);
      for (int k = 0; k < 3; k++)
        if (d > bd[k]) { for (int m = 2; m > k; m--) { bd[m] = bd[m - 1]; best[m] = best[m - 1]; } bd[k] = d; best[k] = j; break; }
    }
    for (int k = 0; k < 3; k++) {
      const int a = std::min(i, best[k]), b = std::max(i, best[k]);
      bool have = false;
      for (const Edge &e : edges_) if (e.a == a && e.b == b) have = true;
      if (have) continue;
      Edge e;
      e.a = a; e.b = b;
      const float cd = clampf(dot3(node_dir_[a], node_dir_[b]), -1.0f, 1.0f);
      e.len = std::acos(cd);
      const int n = std::max(2, (int)std::ceil(e.len / 0.02f) + 1);
      const float sl = std::sin(e.len);
      for (int s = 0; s < n; s++) {
        const float f = (float)s / (float)(n - 1);
        float p[3];
        if (sl < 1e-4f) for (int q = 0; q < 3; q++) p[q] = node_dir_[a][q];
        else {
          const float wa = std::sin((1.0f - f) * e.len) / sl, wb = std::sin(f * e.len) / sl;
          for (int q = 0; q < 3; q++) p[q] = wa * node_dir_[a][q] + wb * node_dir_[b][q];
        }
        for (int q = 0; q < 3; q++) e.pts.push_back(p[q]);
      }
      adj_[a].push_back((int)edges_.size());
      adj_[b].push_back((int)edges_.size());
      edges_.push_back(e);
    }
  }
  // Grundlinien in die Zellen schreiben
  for (const Edge &e : edges_) {
    const size_t n = e.pts.size() / 3;
    for (size_t i = 0; i < n; i++) {
      int face; float p[3];
      if (!project_dir(&e.pts[3 * i], face, p)) continue;
      const int c = skin_.cell_of(p, face);
      base_[c] = 60;
      int nb[4];
      skin_.neighbors4(c, nb);
      for (int k = 0; k < 4; k++) base_[nb[k]] = std::max<uint8_t>(base_[nb[k]], 18);
    }
  }
  // Knotenscheiben
  const float *dirs = holo_dirs().d.data();
  const float cr = std::cos(0.075f);
  for (int n = 0; n < kNodes; n++)
    for (int c = 0; c < SkinGeo::CELLS; c++) {
      const float d = dot3(dirs + 3 * (size_t)c, node_dir_[n]);
      if (d > cr) { node_cells_[n].push_back(c); node_w_[n].push_back(clampf((std::acos(std::min(1.0f, d))) / 0.075f, 0.0f, 1.0f)); }
    }
  // Pulse
  static const float cols[5][3] = {{60, 220, 255}, {255, 70, 210}, {255, 220, 60}, {140, 255, 140}, {255, 255, 255}};
  for (int i = 0; i < 36; i++) {
    Pulse p;
    p.edge = (int)(rbits() % edges_.size());
    p.fwd = (rbits() & 1) != 0;
    p.s = rnd();
    p.speed = 0.9f + 0.9f * rnd();
    const float *c = cols[rbits() % 5];
    for (int k = 0; k < 3; k++) p.col[k] = c[k];
    pulses_.push_back(p);
  }
}

void FiberNet::tick(float dt) {
  if (!beat_init_) { last_beat_ = in_.beat_id; beat_init_ = true; }
  if (in_.beat_id != last_beat_) { last_beat_ = in_.beat_id; for (float &f : flash_) f = std::max(f, 0.7f); }
  const float sp = 1.0f + 0.8f * in_.shake + 0.5f * in_.level;
  for (Pulse &p : pulses_) {
    const Edge &e = edges_[p.edge];
    p.s += p.speed * sp / e.len * dt;
    if (p.s >= 1.0f) {
      const int node = p.fwd ? e.b : e.a;
      flash_[node] = 1.0f;
      arrivals_++;
      const std::vector<int> &opts = adj_[node];
      int ne = opts[rbits() % opts.size()];
      if (opts.size() > 1) { int tries = 0; while (ne == p.edge && tries++ < 6) ne = opts[rbits() % opts.size()]; }
      p.edge = ne;
      p.fwd = edges_[ne].a == node;
      p.s = 0.0f;
    }
  }
  const float k = std::exp(-dt / 0.5f);
  for (float &f : flash_) f *= k;
  const float tk = std::exp(-dt / 0.15f);
  for (uint8_t &v : trail_) v = (uint8_t)(v * tk);
}

void FiberNet::plotc(const float d[3], float r, float g, float b) {
  int face; float p[3];
  if (!project_dir(d, face, p)) return;
  const int c = skin_.cell_of(p, face);
  uint8_t *o = &trail_[3 * (size_t)c];
  o[0] = std::max(o[0], to8(r)); o[1] = std::max(o[1], to8(g)); o[2] = std::max(o[2], to8(b));
  int nb[4];
  skin_.neighbors4(c, nb);
  for (int k = 0; k < 4; k++) {
    uint8_t *q = &trail_[3 * (size_t)nb[k]];
    q[0] = std::max(q[0], to8(r * 0.3f)); q[1] = std::max(q[1], to8(g * 0.3f)); q[2] = std::max(q[2], to8(b * 0.3f));
  }
}

void FiberNet::draw() {
  for (const Pulse &p : pulses_) {
    const Edge &e = edges_[p.edge];
    const size_t n = e.pts.size() / 3;
    const float f = p.fwd ? p.s : 1.0f - p.s;
    const float fi = f * (float)(n - 1);
    const size_t i0 = std::min((size_t)fi, n - 2);
    const float fr = fi - (float)i0;
    float d[3];
    for (int k = 0; k < 3; k++) d[k] = mix(e.pts[3 * i0 + k], e.pts[3 * (i0 + 1) + k], fr);
    norm3(d);
    plotc(d, p.col[0], p.col[1], p.col[2]);
  }
  const float breathe = 0.85f + 0.15f * std::sin(t_ * 1.3f);
  for (int c = 0; c < SkinGeo::CELLS; c++) {
    const float bl = base_[c] / 60.0f * breathe;
    const uint8_t *tr = &trail_[3 * (size_t)c];
    rgb_[3 * (size_t)c] = to8(3.0f + 14.0f * bl + tr[0]);
    rgb_[3 * (size_t)c + 1] = to8(5.0f + 70.0f * bl + tr[1]);
    rgb_[3 * (size_t)c + 2] = to8(10.0f + 105.0f * bl + tr[2]);
  }
  for (int n = 0; n < kNodes; n++) {
    const float fl = flash_[n];
    for (size_t i = 0; i < node_cells_[n].size(); i++) {
      const int c = node_cells_[n][i];
      const float w = 1.0f - node_w_[n][i];
      const float k = w * w * (0.45f + 1.6f * fl);
      uint8_t *o = &rgb_[3 * (size_t)c];
      o[0] = to8(o[0] + (50.0f + 200.0f * fl) * k);
      o[1] = to8(o[1] + (170.0f + 80.0f * fl) * k);
      o[2] = to8(o[2] + (255.0f) * k);
    }
  }
}

// ------------------------------------------------------------------------ Reaktorkern

ReactorCore::ReactorCore(const CubeLayout &layout, uint32_t seed) : SkinShow(layout, seed) {
  static const ColorStop st[] = {{0, 10, 0, 0}, {70, 120, 10, 0}, {130, 255, 100, 10}, {190, 255, 210, 60}, {255, 255, 250, 230}};
  build_palette(pal_, st, 5, false);
  blk_.resize(6 * 64);
  for (float &v : blk_) v = rnd();
}

void ReactorCore::tick(float dt) {
  const bool building = cyc_ < kBuild;
  cyc_ += dt * (building && in_.shake > 0.5f ? 4.0f : 1.0f);  // Schuetteln heizt schneller
  if (cyc_ >= kBuild + kCritical + kPurge) { cyc_ = 0; cycles_++; heat_ = kHeat0; front_ = 1.3f; return; }
  if (cyc_ < kBuild) heat_ = kHeat0 + (1.0f - kHeat0) * std::pow(cyc_ / kBuild, 1.2f);
  else if (cyc_ < kBuild + kCritical) heat_ = 1.0f;
  else {
    heat_ = 1.0f;
    const float p = (cyc_ - kBuild - kCritical) / kPurge;
    front_ = 1.3f - 2.6f * p;
  }
}

void ReactorCore::draw() {
  const float *dirs = holo_dirs().d.data();
  const int ph = phase();
  const float alarm = ph == 1 ? 0.7f + 0.3f * std::sin(2.0f * kPi * 2.2f * t_) : 1.0f;
  for (int c = 0; c < SkinGeo::CELLS; c++) {
    const float *w = dirs + 3 * (size_t)c;
    const int face = c >> 12, v = (c >> 6) & 63, u = c & 63;
    const int bu = u & 7, bv = v & 7;
    const int du = bu == 7 ? 0 : ((bu == 6 || bu == 0) ? 1 : 2), dv = bv == 7 ? 0 : ((bv == 6 || bv == 0) ? 1 : 2);
    const int d = std::min(du, dv);
    const float bk = blk_[face * 64 + (v >> 3) * 8 + (u >> 3)];
    const float hgt = dot3(w, up_);
    float hl = heat_ * (0.78f + 0.22f * bk) + 0.07f * heat_ * std::sin(hgt * 9.0f - t_ * 2.0f);
    const bool cooled = ph == 2 && hgt > front_;
    if (cooled) hl = 0.10f;
    hl = clampf(hl, 0.0f, 1.0f);
    const float pulse = 0.72f + 0.28f * std::sin(hgt * 7.0f - t_ * 2.6f + bk * 6.0f);  // Energie laeuft durch die Fugen
    float seam = std::pow(hl, 0.85f) * alarm * pulse;
    const float bloom = d == 0 ? 1.0f : (d == 1 ? 0.32f : (d == 2 ? 0.07f : 0.0f));
    const int gi = (int)std::min(255.0f, seam * bloom * 255.0f);
    float r = 0, g = 0, b = 0;
    if (d >= 1) {  // Blockflaeche
      const float metal = 12.0f + 14.0f * bk;
      r = metal; g = metal + 2.0f; b = metal + 8.0f;
      const float hb = clampf((hl - 0.5f) * 2.0f, 0.0f, 1.0f) * (0.35f + 0.65f * bk) * 0.55f;
      const int hi = (int)(hb * 255.0f);
      r += pal_[hi][0] * hb; g += pal_[hi][1] * hb; b += pal_[hi][2] * hb;
    }
    r += pal_[gi][0] * (d == 0 ? 1.0f : 0.9f); g += pal_[gi][1] * (d == 0 ? 1.0f : 0.9f); b += pal_[gi][2] * (d == 0 ? 1.0f : 0.9f);
    if (ph == 2) {  // Kuehlwelle: blau-weisse Front von oben nach unten, dahinter blaues Nachleuchten
      if (hgt > front_) {
        const float k = std::exp(-(hgt - front_) / 0.35f);
        const float sk = d == 0 ? 1.0f : 0.25f;
        r += 40.0f * k * sk; g += 190.0f * k * sk; b += 255.0f * k * sk;
        r += 8.0f * k; g += 30.0f * k; b += 45.0f * k;
      }
      const float fr = std::exp(-std::pow((hgt - front_) / 0.06f, 2.0f));
      r += 200.0f * fr; g += 235.0f * fr; b += 255.0f * fr;
    }
    rgb_[3 * (size_t)c] = to8(r);
    rgb_[3 * (size_t)c + 1] = to8(g);
    rgb_[3 * (size_t)c + 2] = to8(b);
  }
}

}  // namespace cube
