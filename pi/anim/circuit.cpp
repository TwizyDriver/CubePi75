#include "circuit.h"

#include <algorithm>
#include <cmath>

#include "life.h"

namespace cube {

namespace {
constexpr float kSqrt2 = 1.41421356f;
constexpr int kBase = 140;  // Grundhelligkeit einer Bahn ohne Puls (von 255)
constexpr float kCross = 1.2f;  // Aufschlag je Pixel Abstand von der Kante auf Keime der Nachbarflaeche: sie wirken nur kantennah
}  // namespace

Circuit::Circuit(const CubeLayout &layout, uint32_t seed) {
  rng_ = seed * 2654435761U + 977U;
  if (!rng_) rng_ = 1;
  make_panel_maps(layout, pm_);
  px_ = (Px *)life_alloc(sizeof(Px) * 6 * FACE * FACE, false);
  // Pulsprofil: Kopf bei Index 0, davor ein kurzer Anstieg, dahinter ein Schweif (Index 511 = direkt hinter dem Kopf)
  for (int i = 0; i < kPulse; i++) {
    float v;
    if (i < 6) v = 1.0f - i / 6.0f;
    else v = std::exp(-(float)(kPulse - i) / 56.0f);
    if (v < 0.02f) v = 0;
    pulse_[i] = (uint8_t)std::lround(255.0f * v);
  }
  restart();
}

Circuit::~Circuit() { life_free(px_); }

const char *Circuit::status() const {
  static const char *s[] = {"rechnet", "baut auf", "laeuft", "baut ab"};
  return s[(int)phase_];
}

void Circuit::reshuffle(uint32_t seed) {
  rng_ ^= seed * 747796405U + 2891336453U;
  if (!rng_) rng_ = 1;
  restart();
}

int Circuit::lit_pixels() const {
  if (!px_) return 0;
  int n = 0;
  for (int i = 0; i < 6 * FACE * FACE; i++) n += px_[i].lvl != 0;
  return n;
}

void Circuit::restart() {
  new_scene();
  for (int f = 0; f < 6; f++) gen_face(f);
  finish_scene();
  phase_ = Build;
  reveal2_ = 0;
  erase_fast_ = false;
}

void Circuit::new_scene() {
  static const float kPitch[4] = {4, 4, 5, 6};
  for (int f = 0; f < 6; f++) {
    ns_[f] = 5 + (int)(rbits() % 4);
    for (int s = 0; s < ns_[f]; s++) {
      Seed &S = seeds_[f][s];
      S.x = -8.0f + rnd() * 80.0f;
      S.y = -8.0f + rnd() * 80.0f;
      const float kind = rnd();
      if (kind < 0.45f) { S.hx = S.hy = 0; S.body = 255; S.r0 = 2.6f; }
      else if (kind < 0.80f) { S.hx = 2.0f + rnd() * 7.0f; S.hy = 2.0f + rnd() * 7.0f; S.body = 34; S.r0 = 2.0f; }
      else {
        const float lng = 8.0f + rnd() * 14.0f, sht = rnd() * 2.0f;
        if (rbits() & 1) { S.hx = lng; S.hy = sht; } else { S.hx = sht; S.hy = lng; }
        S.body = 34;
        S.r0 = 2.0f;
      }
      S.k = rnd() < 0.2f ? 1.0f : 0.3f + 0.4f * rnd();
      S.c = 1.0f / (1.0f + S.k);
      S.pitch = kPitch[rbits() & 3];
      S.w = S.pitch <= 4.0f ? 2.0f : (S.pitch <= 5.0f ? 2.6f : 3.2f);
      S.ph = rnd() * S.pitch;
      S.off = rnd() * 5.0f;
      S.gs = 2 + (int)(rbits() % 3);
      S.chunk = 8.0f + rnd() * 18.0f;
      S.thr = 0.55f + 0.30f * rnd();
      S.salt = rbits();
      S.hue = (int8_t)((int)(rnd() * 50.0f) - 25);
      S.delay2 = (uint8_t)(rnd() * 20.0f);
    }
  }
}

void Circuit::gen_face(int f) {
  if (!px_) return;
  Px *P = px_ + (f << 12);
  // Kandidaten dieser Flaeche: eigene Keime, danach die Keime der vier Nachbarflaechen (Kante 0: +r, 1: +d, 2: -r, 3: -d)
  const FaceFrame &ff = geom_.face(f);
  int nbf[4];
  int ndir[4][3];
  for (int e = 0; e < 4; e++) {
    const int *src = (e & 1) ? ff.d : ff.r;
    const int sg = e < 2 ? 1 : -1;
    for (int i = 0; i < 3; i++) ndir[e][i] = sg * src[i];
    nbf[e] = geom_.face_with_normal(ndir[e]);
  }
  int nx = 0;
  for (int s = 0; s < ns_[f]; s++) ext_[f][nx++] = {(uint8_t)f, (uint8_t)s};
  const int n_own = nx;
  int ext_edge[kMaxExt] = {};  // -1 eigene Flaeche, sonst Kante
  for (int e = 0; e < 4; e++) {
    if (nbf[e] < 0) continue;
    for (int s = 0; s < ns_[nbf[e]]; s++) { ext_edge[nx] = e; ext_[f][nx++] = {(uint8_t)nbf[e], (uint8_t)s}; }
  }
  for (int i = 0; i < n_own; i++) ext_edge[i] = -1;
  next_[f] = nx;
  for (int v = 0; v < FACE; v++) {
    for (int u = 0; u < FACE; u++) {
      // Lage dieses Pixels in der aufgeklappten Ebene jeder Nachbarflaeche (Koordinaten dieser Flaeche, ganzzahlig)
      float pu[4] = {0, 0, 0, 0}, pv[4] = {0, 0, 0, 0};
      double pf[3];
      geom_.pixel_pos(f, u, v, pf);
      for (int e = 0; e < 4; e++) {
        if (nbf[e] < 0) continue;
        const FaceFrame &gf = geom_.face(nbf[e]);
        double c = 0;
        for (int i = 0; i < 3; i++) c += pf[i] * ndir[e][i];
        double pu_s = 0, pv_s = 0;
        for (int i = 0; i < 3; i++) {
          const double p = pf[i] + (1.0 - c) * (ff.n[i] + ndir[e][i]);  // Punkt in der Ebene der Nachbarflaeche
          pu_s += p * gf.r[i];
          pv_s += p * gf.d[i];
        }
        pu[e] = (float)std::lround((pu_s + 1.0) * 32.0 - 0.5);
        pv[e] = (float)std::lround((pv_s + 1.0) * 32.0 - 0.5);
      }
      // Gebiet: kleinster Abstand (Achtecknorm um den Kern) plus Vorsprung
      int bi = 0;
      float bd = 1e9f, bdx = 0, bdy = 0, bex = 0, bey = 0, br = 0;
      for (int k = 0; k < nx; k++) {
        const Seed &S = seeds_[ext_[f][k].face][ext_[f][k].seed];
        const int e = ext_edge[k];
        const float cu = e < 0 ? (float)u : pu[e], cv = e < 0 ? (float)v : pv[e];
        const float dx = cu - S.x, dy = cv - S.y;
        const float ex = std::max(std::fabs(dx) - S.hx, 0.0f), ey = std::max(std::fabs(dy) - S.hy, 0.0f);
        const float r = std::max(std::max(ex, ey), S.c * (ex + ey));
        float d = r + S.off;
        if (e >= 0) d += kCross * (float)(e == 0 ? 63 - u : e == 1 ? 63 - v : e == 2 ? u : v);
        if (d < bd) { bd = d; bi = k; bdx = dx; bdy = dy; bex = ex; bey = ey; br = r; }
      }
      const Seed &S = seeds_[ext_[f][bi].face][ext_[f][bi].seed];
      Px &q = P[(v << 6) | u];
      q.lvl = 0;
      q.amp = 0;
      q.arc = 0;
      q.reg = (uint8_t)bi;
      q.rr = (uint8_t)std::min(255, (int)(br * 2.0f + 0.5f));
      if (br < 1.1f && S.hx + S.hy < 1.0f) { q.lvl = S.body; continue; }  // Pad
      if (br < 0.5f) { q.lvl = S.body; continue; }                          // Chipkoerper
      if (br < S.r0) continue;                                              // dunkler Graben um den Kern
      // Bahn: Abstand zur Bahnmitte
      const float rp = br + S.ph;
      const int m = (int)std::floor(rp / S.pitch);
      const float fr = rp - m * S.pitch;
      const float dd = std::fabs(fr - 0.5f * S.pitch);
      float line = S.w * 0.5f + 0.5f - dd;
      if (line <= 0) continue;
      if (line > 1.0f) line = 1.0f;
      const int g = m / S.gs;  // Buendel
      // Lage auf dem Ring: Sektor (3 je Quadrant) und Koordinate quer zum Buendel, damit die Stuecke eines Buendels buendig enden
      const float rc = std::max(m * S.pitch - S.ph + 0.5f * S.pitch, 0.5f);
      const float Q = (S.hy + S.k * rc) + kSqrt2 * (1.0f - S.k) * rc + (S.hx + S.k * rc);
      const float ax = std::fabs(bdx), ay = std::fabs(bdy);
      int sector;
      float coord, sI;
      if (S.c * (bex + bey) > std::max(bex, bey) + 1e-4f) {
        sector = 1;
        sI = (S.hy + S.k * rc) + kSqrt2 * (bey - S.k * rc);
        coord = bex - bey + 128.0f;
      } else if (bex >= bey) {
        sector = 0;
        sI = ay;
        coord = ay;
      } else {
        sector = 2;
        sI = Q - ax;
        coord = ax;
      }
      sI = std::min(std::max(sI, 0.0f), Q);
      const int quad = bdx >= 0 ? (bdy >= 0 ? 0 : 3) : (bdy >= 0 ? 1 : 2);
      float s_tot;
      switch (quad) {
        case 0: s_tot = sI; break;
        case 1: s_tot = 2.0f * Q - sI; break;
        case 2: s_tot = 2.0f * Q + sI; break;
        default: s_tot = 4.0f * Q - sI; break;
      }
      const int chunk = (int)std::floor(coord / S.chunk);
      const uint32_t hh = hash32(S.salt ^ (uint32_t)(g * 0x9E3779B1u) ^ (uint32_t)((sector + 3 * quad) * 0x85EBCA6Bu) ^ (uint32_t)(chunk * 0xC2B2AE35u));
      if ((hh & 1023) >= (uint32_t)(S.thr * 1024.0f)) continue;  // Stueck fehlt
      q.lvl = (uint8_t)(line * 255.0f + 0.5f);
      // Eigenschaften des Buendels: Richtung, Phase, Pulsstaerke, Tempo, Farbton
      const uint32_t hg = hash32(S.salt * 31u + (uint32_t)g * 7919u + 13u);
      const int dir = (hg & 1) ? 1 : -1;
      const int amp = ((hg >> 4) & 7) < 3 ? 0 : 1 + (int)((hg >> 24) % 15);
      const int fast = (hg >> 2) & 1, hs = (hg >> 5) & 7;
      q.amp = (uint8_t)(amp | (fast << 4) | (hs << 5));
      const float per = 4.0f * Q;
      const int n = std::max(1, (int)(per / 128.0f + 0.5f));
      float cyc = (s_tot / per) * n + (float)((hg >> 8) & 0xFFFF) / 65536.0f;
      cyc *= (float)dir;
      cyc -= std::floor(cyc);
      q.arc = (uint16_t)((int)(cyc * 65536.0f) & 0xFFFF);
    }
  }
}

void Circuit::finish_scene() {
  float mx = 0;
  if (px_) {
    for (int f = 0; f < 6; f++)
      for (int i = 0; i < FACE * FACE; i++) {
        const Px &q = px_[(f << 12) + i];
        if (q.lvl) mx = std::max(mx, (float)q.rr + (float)ext_seed(f, q.reg).delay2);
      }
  }
  rt_end_ = mx + 12.0f;
  vgrow_ = 26.0f + rnd() * 12.0f;
  run_len_ = 12.0f + rnd() * 8.0f;
  hue_rate_ = 2.0f + rnd() * 3.0f;
  hue_t_ = (float)(rbits() & 255);
  scenes_++;
}

void Circuit::update(uint32_t dt_ms) {
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  pulse_t_ += dt;
  if (pulse_t_ > 1000.0f) pulse_t_ -= 1000.0f;  // 1000 s sind fuer 0.30 und 0.52 Perioden/s ganzzahlig: kein Sprung
  hue_t_ += dt * hue_rate_;
  if (hue_t_ > 256.0f) hue_t_ -= 256.0f;
  if (!px_) return;
  if (in_.shake > 0.8f && (phase_ == Build || phase_ == Run)) { phase_ = Erase; erase_fast_ = true; }
  switch (phase_) {
    case Gen:
      if (gen_face_ == 0) new_scene();
      gen_face(gen_face_++);
      if (gen_face_ >= 6) {
        finish_scene();
        phase_ = Build;
        reveal2_ = 0;
        erase_fast_ = false;
      }
      break;
    case Build:
      reveal2_ += vgrow_ * dt;
      if (reveal2_ >= rt_end_) { reveal2_ = rt_end_; phase_ = Run; run_t_ = 0; }
      break;
    case Run:
      run_t_ += dt;
      if (run_t_ >= run_len_) phase_ = Erase;
      break;
    case Erase:
      reveal2_ -= vgrow_ * (erase_fast_ ? 3.5f : 1.8f) * dt;
      if (reveal2_ <= -10.0f) { reveal2_ = -10.0f; phase_ = Gen; gen_face_ = 0; }
      break;
  }
}

void Circuit::render(Frame &f) {
  uint8_t *out = f.raw();
  if (!px_ || !az_.ok()) { f.clear(); return; }
  const uint16_t tslow = (uint16_t)((int)(std::fmod(pulse_t_ * 0.30f, 1.0f) * 65536.0f) & 0xFFFF);
  const uint16_t tfast = (uint16_t)((int)(std::fmod(pulse_t_ * 0.52f, 1.0f) * 65536.0f) & 0xFFFF);
  const int hue_t = (int)hue_t_ & 255;
  const int rev = (int)reveal2_;
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &pm = pm_[fc];
    const Px *P = px_ + (fc << 12);
    const uint8_t *az = az_.face(fc);
    int dly[kMaxExt], hoff[kMaxExt];
    for (int s = 0; s < kMaxExt; s++) {
      if (s < next_[fc]) {
        const Seed &sd = ext_seed(fc, s);
        dly[s] = sd.delay2;
        hoff[s] = sd.hue;
      } else {
        dly[s] = 0;
        hoff[s] = 0;
      }
    }
    SKIN_FACE_LOOP(pm, {
      const Px &q = P[(v << 6) | u];
      const int lvl = q.lvl;
      int gate = ((rev - dly[q.reg]) - (int)q.rr) * 40;
      if (lvl == 0 || gate <= 0) { p[0] = p[1] = p[2] = 0; continue; }
      if (gate > 255) gate = 255;
      const int amp = q.amp & 15;
      int pul = 0;
      if (amp) {
        const uint16_t ph = (uint16_t)(q.arc - ((q.amp & 16) ? tfast : tslow));
        pul = (pulse_[ph >> 7] * (amp * 17)) >> 8;
      }
      int bri = kBase + (((255 - kBase) * pul) >> 8);
      int v8 = (lvl * bri) >> 8;
      v8 = (v8 * gate) >> 8;
      const int front = (gate * (255 - gate)) >> 8;  // 0..63 an der Wachstumsfront
      v8 += (lvl * front) >> 7;
      if (v8 > 255) v8 = 255;
      int wmix = (((pul * pul) >> 8) * 3) / 5 + front;
      if (wmix > 255) wmix = 255;
      const int h = (az[(v << 6) | u] + hoff[q.reg] + (int)(q.amp >> 5) * 5 + hue_t) & 255;
      const uint8_t *c = hp_.c[h];
      p[0] = (uint8_t)(((c[0] + (((255 - c[0]) * wmix) >> 8)) * v8) >> 8);
      p[1] = (uint8_t)(((c[1] + (((255 - c[1]) * wmix) >> 8)) * v8) >> 8);
      p[2] = (uint8_t)(((c[2] + (((255 - c[2]) * wmix) >> 8)) * v8) >> 8);
    });
  }
}

}  // namespace cube
