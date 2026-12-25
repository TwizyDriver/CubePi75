#include "eyecatch.h"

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
inline float smooth01(float x) { x = clampf(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }
inline float mix(float a, float b, float t) { return a + (b - a) * t; }

inline float fast_atan2(float y, float x) {
  const float ax = std::fabs(x), ay = std::fabs(y);
  const float mx = std::max(ax, ay), mn = std::min(ax, ay);
  if (mx < 1e-9f) return 0.0f;
  const float a = mn / mx, s = a * a;
  float r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
  if (ay > ax) r = 1.57079637f - r;
  if (x < 0) r = kPi - r;
  if (y < 0) r = -r;
  return r;
}

struct Xs {  // kleiner Zufallszahlengenerator (xorshift32) fuer reproduzierbare Blitzformen
  uint32_t s;
  explicit Xs(uint32_t seed) : s(seed ? seed : 1) {}
  uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
  float rnd() { return (next() & 0xFFFFFF) / 16777216.0f; }
};

}  // namespace

// ------------------------------------------------------------------------ Basis

SkinShow::SkinShow(const CubeLayout &layout, uint32_t seed) {
  rng_ = seed * 2654435761U + 31337U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  rgb_.assign((size_t)SkinGeo::CELLS * 3, 0);
  holo_dirs();
  stable_basis(up_, helper_, e1_, e2_);
}

int SkinShow::lit() const {
  int n = 0;
  for (int c = 0; c < SkinGeo::CELLS; c++) n += (rgb_[3 * c] | rgb_[3 * c + 1] | rgb_[3 * c + 2]) != 0;
  return n;
}

void SkinShow::update(uint32_t dt_ms) {
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  t_ += dt;
  update_up();
  stable_basis(up_, helper_, e1_, e2_);
  tick(dt);
}

void SkinShow::render(Frame &f) {
  draw();
  uint8_t *out = f.raw();
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const int base = fc << 12;
    SKIN_FACE_LOOP(m, {
      const uint8_t *c = &rgb_[3 * (size_t)(base | (v << 6) | u)];
      p[0] = c[0]; p[1] = c[1]; p[2] = c[2];
    });
  }
}

// ------------------------------------------------------------------------ Plasmakugel

PlasmaBall::PlasmaBall(const CubeLayout &layout, uint32_t seed) : SkinShow(layout, seed) {
  glow_.assign(SkinGeo::CELLS, 0);
  static const ColorStop stops[] = {{0, 0, 0, 0}, {30, 25, 0, 60}, {90, 100, 15, 190}, {150, 185, 70, 255}, {210, 235, 170, 255}, {255, 255, 245, 255}};
  build_palette(pal_, stops, 6, false);
  const int n = 8;  // Wurzeln gleichmaessig ueber die Kugel verteilt (Fibonacci-Gitter)
  for (int i = 0; i < n; i++) {
    Fil f;
    const float zz = 1.0f - 2.0f * (i + 0.5f) / n, rr = std::sqrt(std::max(0.0f, 1.0f - zz * zz)), ga = (float)i * 2.39996323f;
    f.base[0] = rr * std::cos(ga); f.base[1] = rr * std::sin(ga); f.base[2] = zz;
    for (int k = 0; k < 3; k++) f.dir[k] = f.base[k];
    f.az0 = rnd() * 6.28f;
    f.vaz = (rnd() - 0.5f) * 0.30f;
    f.amp = 0.07f + 0.04f * rnd();
    for (int b = 0; b < 5; b++) {
      f.lph[b] = rnd() * 6.28f;
      f.lf[b] = 0.10f + 0.12f * rnd();
      for (int k = 0; k < 3; k++) f.ph[b][k] = rnd() * 6.28f;
    }
    f.fr[0] = 0.5f + 0.5f * rnd(); f.fr[1] = 0.9f + 0.9f * rnd(); f.fr[2] = 2.5f + 2.0f * rnd();
    fil_.push_back(f);
  }
}

int PlasmaBall::glow_cells() const {
  int n = 0;
  for (uint8_t v : glow_) n += v > 20;
  return n;
}

void PlasmaBall::spawn(float strength) {
  if (bolts_.size() >= 48) return;
  Bolt b;
  const bool from_top = rnd() < 0.75f;
  for (int i = 0; i < 3; i++) b.a[i] = up_[i];
  if (!from_top) {  // Flaechenblitz zwischen zwei Punkten der Haut
    for (int i = 0; i < 3; i++) b.a[i] = rnd() * 2.0f - 1.0f;
    norm3(b.a);
  } else {  // leicht neben der Spitze starten
    for (int i = 0; i < 3; i++) b.a[i] += 0.06f * (rnd() - 0.5f);
    norm3(b.a);
  }
  // Ziel: zufaellige Richtung, meist oben und in der Mitte, manchmal bis unten
  const float c = -0.8f + 1.5f * rnd();  // Kosinus des Winkels zur Spitze
  const float s = std::sqrt(std::max(0.0f, 1.0f - c * c));
  const float az = rnd() * 2.0f * kPi;
  for (int i = 0; i < 3; i++) b.b[i] = c * up_[i] + s * (std::cos(az) * e1_[i] + std::sin(az) * e2_[i]);
  if (!from_top) {  // kurzer Bogen: Ziel in der Naehe des Startpunkts
    float r[3] = {rnd() - 0.5f, rnd() - 0.5f, rnd() - 0.5f};
    for (int i = 0; i < 3; i++) b.b[i] = b.a[i] + 0.9f * r[i];
    norm3(b.b);
  }
  b.age = 0;
  b.life = 0.18f + 0.35f * rnd();
  b.strength = strength * (0.65f + 0.35f * rnd());
  b.seed = rbits();
  bolts_.push_back(b);
}

void PlasmaBall::tick(float dt) {
  const float shake = in_.shake;
  const float level = in_.level;
  if (!beat_init_) { last_beat_ = in_.beat_id; beat_init_ = true; }
  if (in_.beat_id != last_beat_) {  // Schlag erkannt: Salve
    last_beat_ = in_.beat_id;
    for (int i = 0; i < 4; i++) spawn(1.0f);
    flash_ = 1.0f;
  }
  // zusaetzliches Knistern nur bei Schuetteln und Ton, sonst ruhig
  spawn_acc_ += dt * (0.4f + 30.0f * shake + 18.0f * level);
  while (spawn_acc_ >= 1.0f) { spawn_acc_ -= 1.0f; spawn(0.6f + 0.3f * shake); }
  // Wurzeln wandern langsam um die Hochachse; Schuetteln macht alles schneller
  const float speed = 1.0f + 1.5f * shake;
  rot_ += 0.10f * dt * speed;
  const float ca = std::cos(rot_), sa = std::sin(rot_);
  for (Fil &f : fil_) {
    // Drehung der Basisrichtung um up_ (Rodrigues) plus leichtes Pendeln
    const float pend = 0.18f * std::sin(t_ * 0.23f + f.az0);
    const float cp = std::cos(rot_ + pend), sp = std::sin(rot_ + pend);
    (void)ca; (void)sa;
    const float *v = f.base;
    const float ud = dot3(up_, v);
    float uxv[3];
    cross3(up_, v, uxv);
    for (int k = 0; k < 3; k++) f.dir[k] = v[k] * cp + uxv[k] * sp + up_[k] * ud * (1.0f - cp);
    norm3(f.dir);
    f.az0 += f.vaz * dt * speed;
    f.vaz += (rnd() - 0.5f) * 0.8f * dt;
    f.vaz = clampf(f.vaz, -0.35f, 0.35f);
    for (int b = 0; b < 5; b++) {
      f.lph[b] += f.lf[b] * dt * speed * 2.0f * kPi;
      for (int k = 0; k < 3; k++) f.ph[b][k] += f.fr[k] * dt * speed * 2.0f * kPi * 0.35f;
    }
  }
  flash_ = std::max(0.0f, flash_ - dt * 3.0f);
  for (Bolt &b : bolts_) b.age += dt;
  bolts_.erase(std::remove_if(bolts_.begin(), bolts_.end(), [](const Bolt &b) { return b.age >= b.life; }), bolts_.end());
  const float k = std::exp(-dt / 0.05f);  // Nachleuchten
  for (uint8_t &g : glow_) g = (uint8_t)(g * k);
}

void PlasmaBall::plot(const float d[3], int v) {
  int face;
  float p[3];
  if (!project_dir(d, face, p)) return;
  const int c = skin_.cell_of(p, face);
  if (v > glow_[c]) glow_[c] = (uint8_t)std::min(v, 255);
  int nb[4];
  skin_.neighbors4(c, nb);
  const int w = v * 2 / 5;
  for (int k = 0; k < 4; k++) if (w > glow_[nb[k]]) glow_[nb[k]] = (uint8_t)w;
}

namespace {
// Blitzlinie auf der Kugel von a nach b: Mittelpunktverschiebung (je Stufe kleinere Abweichung), Ergebnis 2^levels + 1 Punkte (Einheitsvektoren)
int bolt_path(const float a[3], const float b[3], Xs &r, int levels, float disp, float pts[][3], int max_pts) {
  int n = 2;
  for (int i = 0; i < 3; i++) { pts[0][i] = a[i]; pts[1][i] = b[i]; }
  for (int lv = 0; lv < levels; lv++) {
    if (2 * n - 1 > max_pts) break;
    // von hinten nach vorn: Punkt i nach 2i verschieben, dazwischen den neuen Mittelpunkt setzen
    for (int i = n - 1; i >= 0; i--) {
      for (int k = 0; k < 3; k++) pts[2 * i][k] = pts[i][k];
    }
    for (int i = 0; i + 1 < n; i++) {
      float m[3];
      for (int k = 0; k < 3; k++) m[k] = 0.5f * (pts[2 * i][k] + pts[2 * i + 2][k]);
      float seg[3] = {pts[2 * i + 2][0] - pts[2 * i][0], pts[2 * i + 2][1] - pts[2 * i][1], pts[2 * i + 2][2] - pts[2 * i][2]};
      const float sl = std::sqrt(dot3(seg, seg));
      float mn[3] = {m[0], m[1], m[2]};
      norm3(mn);
      float rv[3] = {r.rnd() - 0.5f, r.rnd() - 0.5f, r.rnd() - 0.5f};
      const float d = dot3(rv, mn);
      for (int k = 0; k < 3; k++) rv[k] -= d * mn[k];
      norm3(rv);
      const float amp = disp * sl * (0.4f + 1.2f * r.rnd());
      for (int k = 0; k < 3; k++) m[k] += rv[k] * amp;
      norm3(m);
      for (int k = 0; k < 3; k++) pts[2 * i + 1][k] = m[k];
    }
    n = 2 * n - 1;
    disp *= 0.72f;
  }
  return n;
}
}  // namespace

void PlasmaBall::draw_bolt(const Bolt &b) {
  Xs r(b.seed);
  float pts[130][3];
  const int n = bolt_path(b.a, b.b, r, 6, 0.55f, pts, 129);
  const float fade = 1.0f - b.age / b.life;
  const int v = (int)(255.0f * b.strength * (0.55f + 0.45f * fade));
  for (int i = 0; i < n; i++) {
    plot(pts[i], v);
    if (i + 1 < n) {
      const float m[3] = {pts[i][0] + pts[i + 1][0], pts[i][1] + pts[i + 1][1], pts[i][2] + pts[i + 1][2]};
      plot(m, v);
    }
    // Abzweig
    if (i > 4 && i + 6 < n && r.rnd() < 0.10f) {
      float t[3] = {r.rnd() - 0.5f, r.rnd() - 0.5f, r.rnd() - 0.5f};
      float e[3];
      for (int k = 0; k < 3; k++) e[k] = pts[i + 5][k] * 0.55f + pts[i][k] * 0.45f + 0.45f * t[k];
      norm3(e);
      float bp[40][3];
      const int bn = bolt_path(pts[i], e, r, 4, 0.5f, bp, 39);
      for (int j = 0; j < bn; j++) plot(bp[j], v * 55 / 100);
    }
  }
}

void PlasmaBall::draw_fil(const Fil &f) {
  const float *D = f.dir;
  // Tangentenbasis an der Wurzel
  float h[3] = {0, 0, 0};
  int k0 = 0;
  for (int i = 1; i < 3; i++) if (std::fabs(D[i]) < std::fabs(D[k0])) k0 = i;
  h[k0] = 1.0f;
  float ta[3], tb[3];
  const float dh = dot3(h, D);
  for (int i = 0; i < 3; i++) ta[i] = h[i] - dh * D[i];
  norm3(ta);
  cross3(D, ta, tb);
  const float boost = 1.0f + 0.5f * flash_;
  // Stamm aus der Mitte: kurzes helles Gewackel um die Wurzel
  {
    for (int i = 0; i <= 8; i++) {
      const float s = (float)i / 8.0f;
      const float wa = 0.05f * (1.0f - s) * std::sin(t_ * 3.1f + f.ph[0][0] + s * 9.0f), wb = 0.05f * (1.0f - s) * std::sin(t_ * 2.3f + f.ph[0][1] + s * 7.0f);
      float d[3];
      for (int k = 0; k < 3; k++) d[k] = D[k] + wa * ta[k] + wb * tb[k];
      norm3(d);
      plot(d, (int)(255.0f * boost));
    }
  }
  const int nb = 3 + (int)(2.0f * in_.shake + 0.5f);
  for (int b = 0; b < nb; b++) {
    const float az = f.az0 + b * (2.0f * kPi / nb) + 0.35f * std::sin(f.lph[b] * 0.7f);
    const float len = 0.45f + 0.30f * std::sin(f.lph[b]);  // 0.15 .. 0.75 rad
    float dirv[3], nv[3];
    for (int i = 0; i < 3; i++) { dirv[i] = std::cos(az) * ta[i] + std::sin(az) * tb[i]; nv[i] = -std::sin(az) * ta[i] + std::cos(az) * tb[i]; }
    const int N = 30;
    float prev[3] = {0, 0, 0}, d[3] = {0, 0, 0};
    for (int i = 0; i <= N; i++) {
      const float s = (float)i / N;
      const float th = 0.05f + s * len;
      const float g = std::pow(s, 0.8f);
      const float w = f.amp * g * (0.55f * std::sin(6.28f * 1.3f * s + f.ph[b][0]) + 0.35f * std::sin(6.28f * 2.7f * s + f.ph[b][1]) + 0.10f * std::sin(6.28f * 7.0f * s + f.ph[b][2]));
      for (int k = 0; k < 3; k++) d[k] = std::cos(th) * D[k] + std::sin(th) * dirv[k] + w * nv[k];
      norm3(d);
      const float v = 255.0f * boost * (0.95f - 0.45f * s);
      plot(d, (int)v);
      if (i > 0) {
        const float m[3] = {d[0] + prev[0], d[1] + prev[1], d[2] + prev[2]};
        plot(m, (int)v);
      }
      for (int k = 0; k < 3; k++) prev[k] = d[k];
    }
    // Endpunkt am "Glas": leuchtender Fleck
    for (int ring = 1; ring <= 2; ring++) {
      for (int a = 0; a < 6; a++) {
        const float ang = a * 1.0472f, rr = 0.02f * ring;
        float q[3];
        for (int k = 0; k < 3; k++) q[k] = d[k] + rr * (std::cos(ang) * nv[k] + std::sin(ang) * dirv[k]);
        norm3(q);
        plot(q, (int)(255.0f * boost * (ring == 1 ? 0.55f : 0.30f)));
      }
    }
  }
}

void PlasmaBall::draw() {
  for (const Fil &f : fil_) draw_fil(f);
  for (const Bolt &b : bolts_) draw_bolt(b);
  const float *dirs = holo_dirs().d.data();
  const float flick = 0.75f + 0.25f * std::sin(t_ * 23.0f) + 0.1f * std::sin(t_ * 7.3f);
  for (int c = 0; c < SkinGeo::CELLS; c++) {
    const float *w = dirs + 3 * (size_t)c;
    float v = glow_[c];
    for (const Fil &f : fil_) {  // Leuchten um jede Wurzel (dort kommt der Stamm aus der Mitte an)
      const float cu = dot3(w, f.dir);
      if (cu > 0.95f) {
        const float k = (cu - 0.95f) / 0.05f;
        v = std::max(v, k * k * 200.0f * flick + 30.0f * k);
      }
    }
    const int iv = (int)std::min(255.0f, v);
    const uint8_t *col = pal_[iv];
    rgb_[3 * (size_t)c] = col[0];
    rgb_[3 * (size_t)c + 1] = col[1];
    rgb_[3 * (size_t)c + 2] = col[2];
  }
}

// ------------------------------------------------------------------------ Schwarzes Loch

BlackHole::BlackHole(const CubeLayout &layout, uint32_t seed) : SkinShow(layout, seed) {
  star_.assign((size_t)SkinGeo::CELLS * 3, 0);
  for (int c = 0; c < SkinGeo::CELLS; c++) {
    const uint32_t h = hash32((uint32_t)c * 2654435761u + seed * 97u);
    if ((h & 255) >= 10) continue;  // ca. 4 % der Zellen sind Sterne
    const float br = 60.0f + (float)((h >> 8) & 127) * 1.5f;
    const float tt = ((h >> 16) & 255) / 255.0f;  // 0 blauweiss .. 1 warm
    star_[3 * (size_t)c] = (uint8_t)(br * mix(0.80f, 1.0f, tt));
    star_[3 * (size_t)c + 1] = (uint8_t)(br * mix(0.88f, 0.78f, tt));
    star_[3 * (size_t)c + 2] = (uint8_t)(br * mix(1.0f, 0.60f, tt));
  }
  tick(0);
}

void BlackHole::tick(float dt) {
  azim_ += 0.12f * dt;
  const float el = 0.14f + 0.06f * std::sin(t_ * 0.21f);
  for (int i = 0; i < 3; i++) center_[i] = std::cos(el) * (std::cos(azim_) * e1_[i] + std::sin(azim_) * e2_[i]) + std::sin(el) * up_[i];
  norm3(center_);
}

void BlackHole::draw() {
  const float *dirs = holo_dirs().d.data();
  const float rs = kShadow;
  const float a_in = 1.6f * rs, a_out = 4.0f * rs, q = 0.22f;
  const float *B = center_;
  // Bildebene am Schwarzen Loch: V = Hoehe (up senkrecht zu B), T = rechts
  float V[3], T[3];
  {
    const float d = dot3(up_, B);
    for (int i = 0; i < 3; i++) V[i] = up_[i] - d * B[i];
    norm3(V);
    cross3(V, B, T);
  }
  const float flare = 1.0f + 0.7f * in_.shake;
  for (int c = 0; c < SkinGeo::CELLS; c++) {
    const float *w = dirs + 3 * (size_t)c;
    const float cb = dot3(w, B);
    float r = 3.0f, g = 4.0f, b = 10.0f;  // Hintergrund: ganz schwach blau
    if (cb < 0.07f) {  // weit weg vom Schwarzen Loch (mehr als ca. 86 Grad): nur Sterne
      const uint8_t *s = &star_[3 * (size_t)c];
      if (s[0] | s[1] | s[2]) {
        const float tw = 0.8f + 0.2f * std::sin(t_ * 2.3f + (float)c * 0.37f);
        r += s[0] * tw; g += s[1] * tw; b += s[2] * tw;
      }
      rgb_[3 * (size_t)c] = to8(r); rgb_[3 * (size_t)c + 1] = to8(g); rgb_[3 * (size_t)c + 2] = to8(b);
      continue;
    }
    const float rho = std::acos(std::min(1.0f, cb));
    float dp[3] = {w[0] - cb * B[0], w[1] - cb * B[1], w[2] - cb * B[2]};
    const float len = std::sqrt(dot3(dp, dp));
    float ux = 0, uy = 0;
    if (len > 1e-6f) { ux = dot3(dp, T) / len; uy = dot3(dp, V) / len; }
    const float x = rho * ux, y = rho * uy;
    // Sterne mit Lichtkruemmung: Blick auf Winkel rho_s < rho (Sterne erscheinen nach aussen verschoben)
    if (rho > rs) {
      const float rho_s = std::max(0.02f, rho - 0.85f * rs * rs / rho);
      float d2[3];
      const float cs = std::cos(rho_s), sn = std::sin(rho_s);
      for (int i = 0; i < 3; i++) d2[i] = B[i] * cs + (len > 1e-6f ? dp[i] / len : 0.0f) * sn;
      int face;
      float p[3];
      if (project_dir(d2, face, p)) {
        const int sc = skin_.cell_of(p, face);
        const uint8_t *s = &star_[3 * (size_t)sc];
        if (s[0] | s[1] | s[2]) {
          const float tw = 0.8f + 0.2f * std::sin(t_ * 2.3f + (float)sc * 0.37f);
          const float mag = 1.0f + 1.6f * std::exp(-(rho - 1.25f * rs) * (rho - 1.25f * rs) / (0.5f * rs * rs));  // heller am Einsteinring
          r += s[0] * tw * mag; g += s[1] * tw * mag; b += s[2] * tw * mag;
        }
      }
    } else {
      r = g = b = 0.0f;  // Ereignishorizont
    }
    // Photonenring
    {
      const float dr = (rho - 1.04f * rs) / (0.05f * rs);
      if (std::fabs(dr) < 3.0f) {
        const float k = std::exp(-dr * dr) * 0.95f * flare;
        r += 255.0f * k; g += 225.0f * k; b += 180.0f * k;
      }
    }
    // Halo: das um das Loch gebogene Bild der Rueckseite der Scheibe (oben und unten heller)
    if (rho > rs * 0.9f && rho < 2.6f * rs) {
      const float dr = (rho - 1.38f * rs) / (0.24f * rs);
      if (std::fabs(dr) < 3.0f) {
        const float dop = 0.55f + 0.45f * (0.5f + 0.5f * ux);
        const float k = std::exp(-dr * dr) * (0.35f + 0.65f * std::fabs(uy)) * dop * 0.85f * flare;
        r += 255.0f * k; g += 150.0f * k; b += 60.0f * k;
      }
    }
    // Akkretionsscheibe: Ellipse (flach von der Seite gesehen); der hintere Teil (y > 0) wird vom Schatten verdeckt
    {
      const float yy = y / q;
      const float e = std::sqrt(x * x + yy * yy);
      if (e >= a_in && e <= a_out && (y < 0 || rho > rs)) {
        const float inten = std::pow(a_in / e, 1.5f) * 1.25f;
        const float ct = clampf((e - a_in) / (a_out - a_in) * 1.6f, 0.0f, 1.0f);
        float cr, cg, cb2;  // innen weissgelb, aussen orange bis dunkelrot
        if (ct < 0.35f) { const float k = ct / 0.35f; cr = 255; cg = mix(240, 170, k); cb2 = mix(215, 70, k); }
        else { const float k = (ct - 0.35f) / 0.65f; cr = mix(255, 130, k); cg = mix(170, 30, k); cb2 = mix(70, 10, k); }
        const float azi = fast_atan2(yy, x);
        const float swirl = 0.62f + 0.38f * std::sin(azi * 5.0f - t_ * (3.2f / std::pow(e / a_in, 1.5f)) + e * 14.0f);
        const float dop = 0.40f + 0.95f * (0.5f + 0.5f * (x / e));  // eine Seite heller (Doppler)
        const float edge = smooth01((e - a_in) / (0.12f * a_in)) * smooth01((a_out - e) / (0.5f * a_in));
        const float k = inten * swirl * dop * edge * flare;
        r = r * 0.35f + cr * k; g = g * 0.35f + cg * k; b = b * 0.35f + cb2 * k;
      }
    }
    rgb_[3 * (size_t)c] = to8(r);
    rgb_[3 * (size_t)c + 1] = to8(g);
    rgb_[3 * (size_t)c + 2] = to8(b);
  }
}

// ------------------------------------------------------------------------ Polarlicht

Aurora::Aurora(const CubeLayout &layout, uint32_t seed) : SkinShow(layout, seed) {
  star_.assign(SkinGeo::CELLS, 0);
  for (int c = 0; c < SkinGeo::CELLS; c++) {
    const uint32_t hh = hash32((uint32_t)c * 2246822519u + seed * 131u);
    if ((hh & 255) < 7) star_[c] = (uint8_t)(40 + ((hh >> 8) & 127));
  }
}

void Aurora::tick(float dt) {
  // Musik: Baender (tief/mittel/hoch) glaetten, Schlag = Aufblitzen; Lautstaerke treibt den "Sturm" (schneller, heller, rosa Unterrand)
  float bs = 0, ms = 0, ts = 0;
  for (int i = 0; i < 4; i++) bs += in_.bands[i] * 0.25f;
  for (int i = 4; i < 10; i++) ms += in_.bands[i] * (1.0f / 6.0f);
  for (int i = 10; i < 16; i++) ts += in_.bands[i] * (1.0f / 6.0f);
  auto follow = [&](float &v, float x) { v += (x - v) * (1.0f - std::exp(-dt / (x > v ? 0.05f : 0.25f))); };
  follow(bass_, bs); follow(mid_, ms); follow(treb_, ts);
  if (!beat_init_) { last_beat_ = in_.beat_id; beat_init_ = true; }
  if (in_.beat_id != last_beat_) { last_beat_ = in_.beat_id; flash_ = 1.0f; }
  flash_ *= std::exp(-dt / 0.30f);
  const float target = clampf(in_.shake * 1.3f + 1.4f * in_.level, 0.0f, 1.0f);
  const float k = 1.0f - std::exp(-dt / (target > storm_ ? 0.5f : 3.0f));  // schnell auf, langsam ab
  storm_ += (target - storm_) * k;
  ph_ += dt * (1.0f + 2.5f * storm_ + 3.0f * mid_);
  pulse_ += (in_.level - pulse_) * (1.0f - std::exp(-dt / 0.15f));
}

void Aurora::draw() {
  const float *dirs = holo_dirs().d.data();
  const float ph = ph_;
  const float bright = 0.85f + 0.9f * storm_ + 0.5f * pulse_ + 0.8f * flash_ + 0.6f * bass_;
  // Alles, was nur vom Azimut psi abhaengt, einmal je Bild in einer Tabelle (1024 Stufen) berechnen
  constexpr int NB = 1024;
  static float hc_t[2][NB], ray_t[2][NB];
  for (int layer = 0; layer < 2; layer++) {
    const float o = layer * 2.3f;
    const float sp = layer ? -0.7f : 1.0f;
    const float h0 = layer ? -0.05f : 0.28f;
    for (int i = 0; i < NB; i++) {
      const float psi = ((float)i + 0.5f) * (2.0f * kPi / NB) - kPi;
      hc_t[layer][i] = h0 + (0.11f + 0.05f * storm_ + 0.07f * bass_) * std::sin(2.0f * psi + 0.21f * ph * sp + o) + 0.07f * std::sin(3.0f * psi - 0.33f * ph * sp + 1.7f * o) + 0.03f * std::sin(5.0f * psi + 0.5f * ph + o);
      // Strahlen: Streifen in psi, verschieben sich langsam
      const float rr = 0.5f + 0.5f * std::sin(11.0f * psi + 0.6f * ph * sp + 2.0f * std::sin(3.0f * psi - 0.2f * ph + o) + o);
      const float r2 = 0.5f + 0.5f * std::sin(23.0f * psi - 0.45f * ph + 1.3f * o + 1.5f * std::sin(5.0f * psi + 0.3f * ph));
      const float ray = 0.30f + 0.70f * rr * rr * (0.55f + 0.45f * r2);
      const float fade = 0.55f + 0.45f * std::sin(1.0f * psi + 0.17f * ph + o * 2.0f);  // grosse Helligkeitswellen
      ray_t[layer][i] = ray * fade * (layer ? 0.55f : 1.0f) * bright;
    }
  }
  for (int c = 0; c < SkinGeo::CELLS; c++) {
    const float *w = dirs + 3 * (size_t)c;
    const float hgt = dot3(w, up_);
    float r = 2.0f, g = 5.0f, b = 12.0f + 8.0f * std::max(0.0f, hgt);  // Nachthimmel
    if (star_[c] && hgt > -0.2f) {  // Sterne (nur oben sichtbar, funkeln)
      const float tw = 0.7f + 0.3f * std::sin(t_ * 2.1f + (float)c * 0.53f);
      const float s = star_[c] * tw * clampf(0.6f + hgt, 0.0f, 1.0f) * (1.0f + 2.5f * treb_ + 1.5f * flash_);
      r += s * 0.85f; g += s * 0.9f; b += s;
    }
    if (hgt > -0.42f) {  // darunter gibt es keine Vorhaenge
      const float psi = fast_atan2(dot3(w, e2_), dot3(w, e1_));
      int bi = (int)((psi + kPi) * (NB / (2.0f * kPi)));
      bi = bi < 0 ? 0 : (bi >= NB ? NB - 1 : bi);
      for (int layer = 0; layer < 2; layer++) {
        const float dh = hgt - hc_t[layer][bi];
        if (dh < -0.14f || dh > 0.75f) continue;
        float prof;
        if (dh < 0) { const float x = dh / 0.045f; prof = std::exp(-x * x); }   // scharfer, heller Unterrand
        else prof = std::exp(-dh / (0.24f + 0.10f * storm_));                   // nach oben ausfadend
        const float inten = prof * ray_t[layer][bi];
        // Farbe: unten gruen, hoeher blaeulich/violett; im Sturm unten rosa-rot
        const float up_k = clampf(dh / 0.5f, 0.0f, 1.0f);
        float cr = mix(40.0f, 130.0f, up_k), cg = mix(255.0f, 110.0f, up_k), cb = mix(110.0f, 235.0f, up_k);
        const float red = storm_ * clampf(1.0f - dh / 0.12f, 0.0f, 1.0f) * (dh > -0.05f ? 1.0f : 0.0f);
        cr = mix(cr, 255.0f, red * 0.75f); cg = mix(cg, 40.0f, red * 0.6f); cb = mix(cb, 140.0f, red * 0.5f);
        if (layer) { cg *= 0.9f; cb = cb * 1.1f + 20.0f; }
        r += cr * inten; g += cg * inten; b += cb * inten;
      }
    }
    rgb_[3 * (size_t)c] = to8(r);
    rgb_[3 * (size_t)c + 1] = to8(g);
    rgb_[3 * (size_t)c + 2] = to8(b);
  }
}

// ------------------------------------------------------------------------ Auge

Eye::Eye(const CubeLayout &layout, uint32_t seed) : SkinShow(layout, seed) { iris_ = (int)(seed % 4); }

void Eye::tick(float dt) {
  const float shake = in_.shake;
  if (!slow_init_) { for (int i = 0; i < 3; i++) up_slow_[i] = up_[i]; slow_init_ = true; }
  // Kippen: Blick folgt der Kipprichtung und kehrt zurueck, wenn sich die Lage beruhigt (langsamer Mittelwert holt auf)
  const float ks = 1.0f - std::exp(-dt / 2.0f);
  float tilt[3];
  for (int i = 0; i < 3; i++) { up_slow_[i] += (up_[i] - up_slow_[i]) * ks; tilt[i] = up_[i] - up_slow_[i]; }
  const float tx = clampf(dot3(tilt, e1_) * 1.8f, -0.35f, 0.35f), ty = clampf(dot3(tilt, e2_) * 1.8f, -0.25f, 0.25f);
  // Blicksprung zu einem neuen Ziel; beim Schuetteln hektisch
  sacc_wait_ -= dt;
  if (sacc_wait_ <= 0) {
    const float amp = 1.0f + 0.7f * shake;
    target_[0] = (rnd() * 2.0f - 1.0f) * 0.30f * amp;
    target_[1] = (rnd() * 2.0f - 1.0f) * 0.15f * amp;
    if (rnd() < 0.25f && shake < 0.3f) { target_[0] *= 0.15f; target_[1] *= 0.15f; }  // manchmal geradeaus
    sacc_wait_ = shake > 0.3f ? 0.10f + 0.15f * rnd() : 1.2f + 3.0f * rnd();
  }
  const float gx = clampf(target_[0] + tx, -0.42f, 0.42f), gy = clampf(target_[1] + ty, -0.26f, 0.26f);
  const float kg = 1.0f - std::exp(-dt / 0.07f);
  gaze_[0] += (gx - gaze_[0]) * kg;
  gaze_[1] += (gy - gaze_[1]) * kg;
  // Lidschlag
  blink_wait_ -= dt;
  if (blink_phase_ < 0 && blink_wait_ <= 0) { blink_phase_ = 0.0f; blink_wait_ = 2.5f + 4.5f * rnd(); }
  float lid = 1.0f;
  if (blink_phase_ >= 0) {
    blink_phase_ += dt / 0.24f;
    if (blink_phase_ >= 1.0f) blink_phase_ = -1.0f;
    else lid = blink_phase_ < 0.35f ? 1.0f - smooth01(blink_phase_ / 0.35f) : smooth01((blink_phase_ - 0.35f) / 0.65f);
  }
  lid_ = lid;
  // Pupille: weitet sich beim Schuetteln, atmet leicht
  const float pt = 0.19f + 0.10f * shake + 0.015f * std::sin(t_ * 3.0f);
  pupil_ += (pt - pupil_) * (1.0f - std::exp(-dt / 0.15f));
}

void Eye::draw() {
  static const float kIris[4][3] = {{70, 140, 230}, {70, 175, 90}, {190, 115, 45}, {120, 150, 130}};
  const float *ic = kIris[iris_ & 3];
  const float *dirs = holo_dirs().d.data();
  const float W = 1.05f, HU = 0.55f * (0.15f + 0.85f * lid_) * (1.0f + 0.2f * in_.shake), HL = 0.42f * lid_;
  const float Ri = 0.42f;
  const float gx = gaze_[0], gy = gaze_[1];
  const float pr = pupil_;
  for (int c = 0; c < SkinGeo::CELLS; c++) {
    const float *w = dirs + 3 * (size_t)c;
    const float cu = dot3(w, up_);
    uint8_t *o = &rgb_[3 * (size_t)c];
    if (cu < 0.31f) { o[0] = o[1] = o[2] = 0; continue; }  // weiter als ca. 72 Grad von der Spitze: dunkel
    const float th = std::acos(std::min(1.0f, cu));
    const float psi = fast_atan2(dot3(w, e2_), dot3(w, e1_));
    const float X = th * std::cos(psi), Y = th * std::sin(psi);
    float r = 0, g = 0, b = 0;
    const float ax = std::fabs(X) / W;
    float yu = -1, yl = 1;  // Lidkanten (oben, unten)
    if (ax < 1.0f) {
      const float sh = std::pow(1.0f - ax * ax, 0.9f);
      yu = HU * sh;
      yl = -HL * sh;
    }
    const bool inside = ax < 1.0f && Y < yu && Y > yl;
    if (inside) {
      // Lidschatten am Rand
      const float dd = std::min(yu - Y, Y - yl);
      const float lidsh = 0.35f + 0.65f * smooth01(dd / 0.07f);
      // Augapfel (Lederhaut) mit Kugelschattierung und roten Adern zu den Winkeln hin
      const float shade = 1.0f - 0.38f * ax * ax - 0.18f * (Y / std::max(0.05f, Y > 0 ? HU : HL)) * (Y / std::max(0.05f, Y > 0 ? HU : HL));
      const float vein = 0.5f + 0.5f * std::sin(X * 41.0f + 5.0f * std::sin(Y * 27.0f + X * 9.0f));
      const float red = smooth01((ax - 0.50f) / 0.5f) * vein * 0.55f;
      r = mix(212.0f, 200.0f, red) * shade;
      g = mix(205.0f, 70.0f, red) * shade;
      b = mix(198.0f, 62.0f, red) * shade;
      // Iris
      const float dx = X - gx, dy = Y - gy;
      const float ri = std::sqrt(dx * dx + dy * dy);
      if (ri < Ri * 1.04f) {
        const float ai = fast_atan2(dy, dx);
        const float fib = 0.58f + 0.42f * std::sin(ai * 34.0f + 4.0f * std::sin(ai * 7.0f + ri * 11.0f));
        const float fib2 = 0.80f + 0.20f * std::sin(ai * 91.0f + ri * 40.0f);
        const float rn = ri / Ri;
        float k = fib * fib2 * (0.55f + 0.55f * smooth01((rn - 0.15f) / 0.5f));
        k *= 1.0f - 0.85f * smooth01((rn - 0.84f) / 0.16f);  // dunkler Rand (Limbus)
        float ir = ic[0] * k, ig = ic[1] * k, ib = ic[2] * k;
        const float col = std::exp(-(rn - 0.40f) * (rn - 0.40f) / 0.004f);  // hellerer Ring um die Pupille
        ir = mix(ir, 230.0f, 0.55f * col); ig = mix(ig, 200.0f, 0.55f * col); ib = mix(ib, 120.0f, 0.55f * col);
        const float cover = 1.0f - smooth01((rn - 1.0f) / 0.04f);
        r = mix(r, ir, cover); g = mix(g, ig, cover); b = mix(b, ib, cover);
        // Pupille
        const float pm = 1.0f - smooth01((ri - pr * 0.92f) / (pr * 0.16f));
        r *= 1.0f - pm; g *= 1.0f - pm; b *= 1.0f - pm;
      }
      // Glanzlichter (fest zum Betrachter, wandern mit der Iris)
      {
        const float hx = X - (gx - 0.30f * Ri), hy = Y - (gy + 0.32f * Ri);
        const float hd = std::sqrt(hx * hx + hy * hy);
        const float h1 = 1.0f - smooth01(hd / 0.075f);
        const float qx = X - (gx + 0.26f * Ri), qy = Y - (gy - 0.24f * Ri);
        const float h2 = 0.45f * (1.0f - smooth01(std::sqrt(qx * qx + qy * qy) / 0.035f));
        const float h = std::min(1.0f, h1 + h2);
        r = mix(r, 255.0f, h); g = mix(g, 255.0f, h); b = mix(b, 255.0f, h);
      }
      r *= lidsh; g *= lidsh; b *= lidsh;
    } else {
      // Lid/Haut: dunkle Haut, am Lidrand ein Wimpernstreifen
      float edge = 9.0f;
      if (ax < 1.0f) edge = Y >= yu ? Y - yu : yl - Y;
      else edge = std::sqrt((ax - 1.0f) * W * (ax - 1.0f) * W + Y * Y);
      if (edge < 0.035f) { const float k = 1.0f - edge / 0.035f; r = 140 * k; g = 55 * k; b = 40 * k; }  // Lidrand
      else if (th < 1.15f) { const float k = 0.7f * (1.0f - th / 1.15f); r = 52 * k; g = 22 * k; b = 18 * k; }
    }
    o[0] = to8(r * 0.9f); o[1] = to8(g * 0.9f); o[2] = to8(b * 0.9f);
  }
}

}  // namespace cube
