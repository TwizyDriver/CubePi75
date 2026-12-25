#include "cosmos.h"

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
inline float sqr(float x) { return x * x; }

// Sternenhimmel: ca. 4 % der Zellen, Farbe leicht getoent
void make_stars(std::vector<uint8_t> &st, uint32_t seed, int per256) {
  st.assign(SkinGeo::CELLS, 0);
  for (int c = 0; c < SkinGeo::CELLS; c++) {
    const uint32_t h = hash32((uint32_t)c * 2654435761u + seed * 97u);
    if ((int)(h & 255) < per256) st[c] = (uint8_t)(45 + ((h >> 8) & 127));
  }
}

// weiches "Rauschen" auf der Kugel (ueber die Richtung), 0..1, deterministisch aus den Offsets o[0..2]
inline float nz(const float d[3], float f, const float o[3]) {
  const float x = d[0] * f + o[0], y = d[1] * f + o[1], z = d[2] * f + o[2];
  const float a = std::sin(x + 1.5f * std::sin(y * 1.2f + z));
  const float b = std::sin(y * 1.3f + 1.5f * std::sin(z * 1.1f + x));
  const float c = std::sin(z * 0.9f + 1.5f * std::sin(x * 1.4f + y));
  return clampf(0.5f + 0.5f * (a + b + c) * 0.55f, 0.0f, 1.0f);
}

}  // namespace

// ------------------------------------------------------------------------ Supernova

Supernova::Supernova(const CubeLayout &layout, uint32_t seed) : SkinShow(layout, seed) {
  make_stars(star_, seed, 8);
  neb_.assign(SkinGeo::CELLS, 0.0f);
  hue_.assign(SkinGeo::CELLS, 0.0f);
  new_star();
}

void Supernova::new_star() {
  for (int i = 0; i < 3; i++) S_[i] = rnd() * 2.0f - 1.0f;
  norm3(S_);
  float o1[3], o2[3], o3[3];
  for (int i = 0; i < 3; i++) { o1[i] = rnd() * 6.28f; o2[i] = rnd() * 6.28f; o3[i] = rnd() * 6.28f; }
  const float *dirs = holo_dirs().d.data();
  for (int c = 0; c < SkinGeo::CELLS; c++) {
    const float *w = dirs + 3 * (size_t)c;
    const float n = 0.55f * nz(w, 2.8f, o1) + 0.45f * nz(w, 8.0f, o2);
    neb_[c] = smooth01((n - 0.38f) / 0.45f);
    hue_[c] = nz(w, 3.1f, o3);
  }
}

float Supernova::shock_radius() const {
  if (cyc_ < kBoom) return 0.0f;
  return 3.5f * (1.0f - std::exp(-(cyc_ - kBoom) / 3.2f));
}

void Supernova::tick(float dt) {
  cyc_ += dt;
  if (cyc_ > 2.0f && cyc_ < kStar - 0.4f && in_.shake > 0.8f) cyc_ = kStar;  // geschuettelt: der Stern kollabiert sofort
  if (cyc_ >= kCycle) { cyc_ = 0; cycles_++; new_star(); }
}

void Supernova::draw() {
  const float *dirs = holo_dirs().d.data();
  const float cyc = cyc_;
  const float fadeout = cyc > kCycle - 3.0f ? clampf((kCycle - cyc) / 3.0f, 0.0f, 1.0f) : 1.0f;
  const float prog = clampf(cyc / kStar, 0.0f, 1.0f);
  const float tau = cyc - kBoom;
  const float R = shock_radius();
  const float flash = (tau >= 0 && tau < 0.9f) ? std::pow(1.0f - tau / 0.9f, 1.6f) : 0.0f;
  // Stern vor der Explosion
  float rad = 0.07f, bright = 0.0f;
  if (cyc < kStar) {
    const float f = 1.5f + 18.0f * prog * prog;
    rad = 0.07f + 0.025f * prog;
    bright = (0.45f + 0.55f * prog) * (0.78f + 0.22f * std::sin(2.0f * kPi * f * cyc));
  } else if (cyc < kBoom) {
    const float q = (cyc - kStar) / (kBoom - kStar);
    rad = 0.095f * (1.0f - q) + 0.02f;
    bright = 1.0f + 1.5f * q;
  }
  const float pulsar = 0.35f + 0.65f * std::pow(0.5f + 0.5f * std::sin(2.0f * kPi * 2.6f * cyc), 4.0f);
  const float gas_fade = std::exp(-tau / 15.0f) * 0.8f + 0.20f;
  for (int c = 0; c < SkinGeo::CELLS; c++) {
    const float *w = dirs + 3 * (size_t)c;
    const float cs = clampf(dot3(w, S_), -1.0f, 1.0f);
    const float rho = std::acos(cs);
    float r = 2.0f, g = 4.0f, b = 10.0f;
    if (star_[c]) {
      const float tw = 0.75f + 0.25f * std::sin(t_ * 2.0f + (float)c * 0.61f);
      const float s = star_[c] * tw;
      r += s * 0.9f; g += s * 0.95f; b += s;
    }
    if (cyc < kBoom) {
      const float core = std::exp(-sqr(rho / rad));
      const float halo = std::exp(-rho / (rad * 4.0f)) * 0.35f;
      const float I = (core + halo) * bright;
      r += mix(150.0f, 255.0f, prog) * I; g += mix(185.0f, 235.0f, prog) * I; b += mix(255.0f, 190.0f, prog) * I;
    } else {
      if (flash > 0) { const float k = 235.0f * flash; r += k; g += k; b += k; }
      if (rho < R + 0.25f) {
        const float u = clampf(rho / std::max(R, 0.05f), 0.0f, 1.0f);
        float gas = neb_[c];
        gas = gas * gas * 1.25f;
        const float edge = clampf((R - rho) / 0.35f, 0.0f, 1.0f);
        const float hh = hue_[c];
        float cr, cg, cb;
        if (u > 0.65f) { const float k = (u - 0.65f) / 0.35f; cr = mix(230.0f, 255.0f, k); cg = mix(60.0f, 110.0f, k); cb = mix(170.0f, 30.0f, k); }
        else { const float k = u / 0.65f; cr = mix(70.0f, 230.0f, k); cg = mix(130.0f, 60.0f, k); cb = mix(255.0f, 170.0f, k); }
        const float tealk = smooth01((hh - 0.62f) / 0.25f) * 0.7f;
        cr = mix(cr, 40.0f, tealk); cg = mix(cg, 230.0f, tealk); cb = mix(cb, 190.0f, tealk);
        const float I = gas * gas_fade * edge * 0.95f;
        r += cr * I; g += cg * I; b += cb * I;
        // Stossfront
        const float ring = std::exp(-sqr((rho - R) / 0.13f)) * 1.1f * std::exp(-tau / 11.0f);
        const float warm = clampf(tau / 8.0f, 0.0f, 1.0f);
        r += 255.0f * ring; g += mix(235.0f, 150.0f, warm) * ring; b += mix(200.0f, 80.0f, warm) * ring;
      }
      // Pulsar im Zentrum
      const float p = std::exp(-sqr(rho / 0.04f)) * pulsar;
      r += 150.0f * p; g += 235.0f * p; b += 255.0f * p;
    }
    rgb_[3 * (size_t)c] = to8(r * fadeout);
    rgb_[3 * (size_t)c + 1] = to8(g * fadeout);
    rgb_[3 * (size_t)c + 2] = to8(b * fadeout);
  }
}

// ------------------------------------------------------------------------ Planet

Planet::Planet(const CubeLayout &layout, uint32_t seed) : SkinShow(layout, seed) {
  make_stars(star_, seed + 5, 10);
  tick(0);
}

void Planet::tick(float dt) {
  const float old = azim_;
  azim_ += 0.07f * dt;
  spin_ += 0.10f * dt;
  moon_ += 0.45f * dt;
  // Wechsel der Planetenart, wenn eine Runde voll ist (der neue Planet waechst aus dem Nichts)
  if (std::floor(azim_ / (2.0f * kPi)) != std::floor(old / (2.0f * kPi))) { variant_ = (variant_ + 1) % 3; grow_ = 0.0f; }
  grow_ = std::min(1.0f, grow_ + dt / 2.5f);
  const float el = 0.12f + 0.06f * std::sin(t_ * 0.17f);
  for (int i = 0; i < 3; i++) center_[i] = std::cos(el) * (std::cos(azim_) * e1_[i] + std::sin(azim_) * e2_[i]) + std::sin(el) * up_[i];
  norm3(center_);
}

void Planet::draw() {
  const float *dirs = holo_dirs().d.data();
  const float *B = center_;
  float V[3], T[3];
  {
    const float d = dot3(up_, B);
    for (int i = 0; i < 3; i++) V[i] = up_[i] - d * B[i];
    norm3(V);
    cross3(V, B, T);
  }
  const float Rp = kRadius * smooth01(grow_);
  const float tilt = 0.38f;
  const float ct = std::cos(tilt), st = std::sin(tilt);
  const float L[3] = {-0.55f, 0.45f, 0.70f};
  const float ll = std::sqrt(dot3(L, L));
  const float Lx = L[0] / ll, Ly = L[1] / ll, Lz = L[2] / ll;
  const bool rings = variant_ != 1;
  const float ring_in = variant_ == 0 ? 1.38f : 1.55f, ring_out = variant_ == 0 ? 2.35f : 1.95f;
  // Mond: Mitte in Scheibenkoordinaten (Einheit Rp)
  const float mx = 2.9f * std::cos(moon_), my = 0.75f * std::sin(moon_), mz = std::sin(moon_);  // mz > 0: vor dem Planeten
  for (int c = 0; c < SkinGeo::CELLS; c++) {
    const float *w = dirs + 3 * (size_t)c;
    const float cb = dot3(w, B);
    float r = 2.0f, g = 4.0f, b = 10.0f;
    if (star_[c]) {
      const float tw = 0.75f + 0.25f * std::sin(t_ * 2.0f + (float)c * 0.47f);
      const float s = star_[c] * tw;
      r += s * 0.9f; g += s * 0.95f; b += s;
    }
    if (cb > 0.02f && Rp > 0.02f) {
      const float rho = std::acos(std::min(1.0f, cb));
      float dp[3] = {w[0] - cb * B[0], w[1] - cb * B[1], w[2] - cb * B[2]};
      const float len = std::sqrt(dot3(dp, dp));
      float ux = 0, uy = 0;
      if (len > 1e-6f) { ux = dot3(dp, T) / len; uy = dot3(dp, V) / len; }
      const float px = rho * ux / Rp, py = rho * uy / Rp;  // Scheibenkoordinaten, Planetenrand bei 1
      const float q2 = px * px + py * py;
      // gedrehte Koordinaten (Ringebene geneigt)
      const float xr = ct * px + st * py, yr = -st * px + ct * py;
      bool planet = q2 < 1.0f;
      float pr = 0, pg = 0, pb = 0;
      float nz_ = 0;
      if (planet) {
        nz_ = std::sqrt(1.0f - q2);
        const float lat = std::asin(clampf(yr, -0.999f, 0.999f));
        const float cl = std::sqrt(std::max(0.02f, 1.0f - yr * yr));
        const float lon = std::asin(clampf(xr / cl, -0.999f, 0.999f)) + spin_;
        float band, tr_, tg, tb;
        if (variant_ == 0) {  // Gasriese: cremefarbene und ockerfarbene Baender
          band = 0.5f + 0.5f * std::sin(lat * 15.0f + 1.4f * std::sin(lat * 4.0f) + 0.35f * std::sin(lon * 3.0f + lat * 8.0f));
          tr_ = mix(190.0f, 235.0f, band); tg = mix(140.0f, 205.0f, band); tb = mix(85.0f, 150.0f, band);
        } else if (variant_ == 1) {  // Jupiter: orange/braun/weiss, roter Fleck
          band = 0.5f + 0.5f * std::sin(lat * 19.0f + 1.8f * std::sin(lat * 5.0f) + 0.5f * std::sin(lon * 4.0f + lat * 11.0f + t_ * 0.1f));
          tr_ = mix(150.0f, 240.0f, band); tg = mix(85.0f, 195.0f, band); tb = mix(50.0f, 155.0f, band);
          const float sx = (lon - 0.6f) * cl * 2.2f, sy = (lat + 0.33f) * 3.4f;
          const float spot = std::exp(-(sx * sx + sy * sy) * 2.2f);
          tr_ = mix(tr_, 205.0f, spot); tg = mix(tg, 60.0f, spot); tb = mix(tb, 40.0f, spot);
        } else {  // Eisriese: blau-tuerkis, fast glatt
          band = 0.5f + 0.5f * std::sin(lat * 7.0f + 0.5f * std::sin(lon * 2.0f + lat * 3.0f));
          tr_ = mix(60.0f, 110.0f, band); tg = mix(130.0f, 195.0f, band); tb = mix(215.0f, 245.0f, band);
        }
        const float diff = clampf(px * Lx + py * Ly + nz_ * Lz, 0.0f, 1.0f);
        const float lit = 0.06f + 0.94f * std::pow(diff, 0.8f);
        const float rim = std::pow(1.0f - nz_, 3.0f) * 0.55f * (0.3f + 0.7f * clampf(diff * 2.0f, 0.0f, 1.0f));
        pr = tr_ * lit + 120.0f * rim * (variant_ == 2 ? 0.5f : 1.0f);
        pg = tg * lit + 150.0f * rim;
        pb = tb * lit + 200.0f * rim;
      }
      float red = r, grn = g, blu = b;
      if (planet) { red = pr; grn = pg; blu = pb; }
      else {  // dunkle Atmosphaere ausserhalb des Randes
        const float glow = std::exp(-(std::sqrt(q2) - 1.0f) / 0.045f) * 0.35f;
        const float li = clampf((px * Lx + py * Ly) * 0.8f + 0.4f, 0.0f, 1.0f);
        red += (variant_ == 2 ? 70.0f : 190.0f) * glow * li; grn += 160.0f * glow * li; blu += (variant_ == 2 ? 255.0f : 200.0f) * glow * li;
      }
      // Ringe
      if (rings) {
        const float ey = yr / 0.22f;
        const float rr = std::sqrt(xr * xr + ey * ey);
        if (rr > ring_in && rr < ring_out) {
          const bool front = ey > 0.0f;  // vorderer Teil (zum Betrachter hin) wird ueber den Planeten gezeichnet
          if (front || !planet) {
            float tex = 0.62f + 0.38f * std::sin(rr * 19.0f) * std::sin(rr * 6.5f + 1.0f);
            if (variant_ == 0 && rr > 1.86f && rr < 1.94f) tex *= 0.12f;  // Cassini-Teilung
            const float edge = smooth01((rr - ring_in) / 0.04f) * smooth01((ring_out - rr) / 0.06f);
            const float a = clampf(tex * edge * (variant_ == 0 ? 0.9f : 0.45f), 0.0f, 1.0f);
            // Planet wirft Schatten auf den hinteren Ring (links unten dunkel) - einfache Naeherung ueber die Lichtrichtung
            float rc = variant_ == 0 ? 215.0f : 170.0f, gc = variant_ == 0 ? 190.0f : 210.0f, bc = variant_ == 0 ? 150.0f : 235.0f;
            const float shade = 0.55f + 0.45f * clampf(0.5f + 0.5f * (xr * Lx + 0.0f) , 0.0f, 1.0f);
            red = mix(red, rc * shade, a); grn = mix(grn, gc * shade, a); blu = mix(blu, bc * shade, a);
          }
        }
      }
      // Mond (nur wenn nicht vom Planeten verdeckt)
      {
        const float dx = px - mx, dy = py - my;
        const float d2 = dx * dx + dy * dy;
        const float mr = 0.17f;
        if (d2 < mr * mr && (mz > 0 || q2 >= 1.0f)) {
          const float nzm = std::sqrt(1.0f - d2 / (mr * mr));
          const float diff = clampf((dx / mr) * Lx + (dy / mr) * Ly + nzm * Lz, 0.0f, 1.0f);
          const float lit = 0.08f + 0.92f * diff;
          red = 175.0f * lit; grn = 170.0f * lit; blu = 165.0f * lit;
        }
      }
      r = red; g = grn; b = blu;
    }
    rgb_[3 * (size_t)c] = to8(r);
    rgb_[3 * (size_t)c + 1] = to8(g);
    rgb_[3 * (size_t)c + 2] = to8(b);
  }
}

// ------------------------------------------------------------------------ Sternschnuppen

Meteors::Meteors(const CubeLayout &layout, uint32_t seed) : SkinShow(layout, seed) {
  make_stars(star_, seed + 9, 12);
  trail_.assign((size_t)SkinGeo::CELLS * 3, 0);
}

void Meteors::spawn(bool big) {
  Comet c;
  // zufaelliger Startpunkt und Richtung
  for (int i = 0; i < 3; i++) c.p[i] = rnd() * 2.0f - 1.0f;
  norm3(c.p);
  float t[3] = {rnd() - 0.5f, rnd() - 0.5f, rnd() - 0.5f};
  const float d = dot3(t, c.p);
  for (int i = 0; i < 3; i++) t[i] -= d * c.p[i];
  norm3(t);
  for (int i = 0; i < 3; i++) c.v[i] = t[i];
  c.big = big;
  c.speed = big ? 0.30f + 0.10f * rnd() : 1.0f + 1.4f * rnd();
  c.tail = big ? 1.5f : 0.25f + 0.35f * rnd();
  c.age = 0;
  c.travelled = 0;
  c.maxdist = big ? 4.5f : 1.3f + 1.4f * rnd();
  c.life = 0;
  c.hue = rnd() < 0.3f ? 1.0f : 0.0f;
  comets_.push_back(c);
  spawned_++;
  if (big) spawned_big_++;
}

void Meteors::tick(float dt) {
  if (!beat_init_) { last_beat_ = in_.beat_id; beat_init_ = true; }
  if (in_.beat_id != last_beat_) { last_beat_ = in_.beat_id; for (int i = 0; i < 3; i++) spawn(false); }
  spawn_acc_ += dt * (0.45f + 9.0f * in_.shake + 3.0f * in_.level);
  while (spawn_acc_ >= 1.0f) { spawn_acc_ -= 1.0f; if (comets_.size() < 40) spawn(false); }
  big_wait_ -= dt;
  if (big_wait_ <= 0) { spawn(true); big_wait_ = 18.0f + 10.0f * rnd(); }
  for (Comet &c : comets_) {
    c.age += dt;
    const bool flying = c.travelled < c.maxdist;
    if (flying) {
      const float step = c.speed * dt;
      const float ca = std::cos(step), sa = std::sin(step);
      float np[3], nv[3];
      for (int i = 0; i < 3; i++) { np[i] = c.p[i] * ca + c.v[i] * sa; nv[i] = c.v[i] * ca - c.p[i] * sa; }
      for (int i = 0; i < 3; i++) { c.p[i] = np[i]; c.v[i] = nv[i]; }
      c.travelled += step;
      for (int i = 0; i < 3; i++) c.hist.push_back(c.p[i]);
    } else if (!c.hist.empty()) {  // Kopf erloschen: der Schweif zieht sich ein
      c.hist.erase(c.hist.begin(), c.hist.begin() + std::min<size_t>(3, c.hist.size()));
    }
    // Schweiflaenge in Schritten: tail / (speed*dt) mit dt ~ 1/62
    const size_t maxn = (size_t)(c.tail / (c.speed * 0.016f)) * 3;
    if (c.hist.size() > maxn) c.hist.erase(c.hist.begin(), c.hist.begin() + (c.hist.size() - maxn));
  }
  comets_.erase(std::remove_if(comets_.begin(), comets_.end(), [](const Comet &c) { return c.travelled >= c.maxdist && c.hist.empty(); }), comets_.end());
}

void Meteors::plotc(const float d[3], float r, float g, float b) {
  int face;
  float p[3];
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

void Meteors::draw() {
  std::fill(trail_.begin(), trail_.end(), 0);
  for (const Comet &c : comets_) {
    const size_t n = c.hist.size() / 3;
    for (size_t i = 0; i < n; i++) {
      const float a = (float)(i + 1) / (float)n;  // 0 = Schweifende, 1 = Kopf
      const float *d = &c.hist[3 * i];
      if (c.big) {
        const float k = a * a;
        // Ionenschweif (blau-tuerkis) und Staubschweif (warm), zueinander leicht versetzt
        plotc(d, 90.0f * k, 200.0f * k, 255.0f * k);
        const float off[3] = {d[0] + 0.03f * c.v[0] * (1.0f - a), d[1] + 0.03f * c.v[1] * (1.0f - a), d[2] + 0.03f * c.v[2] * (1.0f - a)};
        float o2[3] = {off[0], off[1], off[2]};
        norm3(o2);
        plotc(o2, 255.0f * k * 0.8f, 190.0f * k * 0.7f, 110.0f * k * 0.5f);
      } else {
        const float k = std::pow(a, 2.2f);
        if (c.hue > 0.5f) plotc(d, 140.0f * k + 100.0f * k * k, 255.0f * k, 200.0f * k + 40.0f * k * k);
        else plotc(d, 255.0f * k, (200.0f + 40.0f * a) * k, (150.0f + 100.0f * a * a) * k);
      }
    }
    if (n > 0 && c.travelled < c.maxdist) {  // Kopf
      const float *d = &c.hist[3 * (n - 1)];
      if (c.big) {
        plotc(d, 255.0f, 255.0f, 255.0f);
        for (int a = 0; a < 8; a++) {  // Koma: kleiner Ring um den Kopf
          float t1[3];
          cross3(d, c.v, t1);
          const float ang = a * 0.7854f, rr = 0.045f;
          float q[3];
          for (int k = 0; k < 3; k++) q[k] = d[k] + rr * (std::cos(ang) * c.v[k] + std::sin(ang) * t1[k]);
          norm3(q);
          plotc(q, 190.0f, 225.0f, 255.0f);
        }
      } else plotc(d, 255.0f, 255.0f, 255.0f);
    }
  }
  for (int c = 0; c < SkinGeo::CELLS; c++) {
    float r = 2.0f, g = 4.0f, b = 10.0f;
    if (star_[c]) {
      const float tw = 0.75f + 0.25f * std::sin(t_ * 2.0f + (float)c * 0.43f);
      const float s = star_[c] * tw;
      r += s * 0.9f; g += s * 0.95f; b += s;
    }
    const uint8_t *tr = &trail_[3 * (size_t)c];
    rgb_[3 * (size_t)c] = to8(r + tr[0]);
    rgb_[3 * (size_t)c + 1] = to8(g + tr[1]);
    rgb_[3 * (size_t)c + 2] = to8(b + tr[2]);
  }
}

}  // namespace cube
