#include "timerviz.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace cube {

namespace {

constexpr float kStepHz = 90.0f;   // Takte des Sandes je Sekunde

void rgb_of(int col, int mode, const HuePalette &pal, int &r, int &g, int &b) {
  if (mode == 2) {   // bernstein, leicht verschieden
    r = 255; g = 130 + (col & 7) * 7; b = 20 + (col & 3) * 8;
    return;
  }
  r = pal.c[col][0]; g = pal.c[col][1]; b = pal.c[col][2];
}

}  // namespace

// ------------------------------------------------------------------- Sanduhr

// Form: unten ein Trichter (45 Grad, damit der Sand sicher rutscht), oben rund, begrenzt von der Raute der Flaeche (|X|+|Y| < 44)
float SandGlass::half_width(float cy) {
  const float y = std::fabs(cy);
  const float funnel = 1.0f + 0.95f * y;
  const float diamond = 42.0f - y;
  const float yc = 19.0f, rx = 19.0f, ry = 18.0f;
  float bulb = 99.0f;
  if (y > yc) {
    const float t = (y - yc) / ry;
    bulb = 1.0f + rx * std::sqrt(std::max(0.0f, 1.0f - t * t));
  }
  return std::min(funnel, std::min(diamond, bulb));
}

int SandGlass::capacity() {
  int n = 0;
  for (int gy = kC - kHalf; gy < kC; gy++)
    for (int gx = 0; gx < kW; gx++) if (inside(gx, gy)) n++;
  return n;
}

bool SandGlass::inside(int gx, int gy) {
  if (gx < 0 || gy < 0 || gx >= kW || gy >= kW) return false;
  const float cx = (float)(gx - kC) + 0.5f, cy = (float)(gy - kC) + 0.5f;
  if (std::fabs(cy) >= (float)kHalf) return false;
  return std::fabs(cx) <= half_width(cy);
}

SandGlass::SandGlass(const CubeLayout &layout, uint32_t seed) {
  make_panel_maps(layout, pm_);
  g_.assign((size_t)kW * kW, 0);
  rng_ = seed ? seed : 1;
}

void SandGlass::restart(double total_s, int mode) {
  std::fill(g_.begin(), g_.end(), 0);
  total_ = std::max(1.0, total_s);
  mode_ = mode;
  n_ = (int)(capacity() * (0.45 + 0.25 * std::min(1.0, total_ / 120.0)));   // Fuellung: knapp die Haelfte bis zu Dreivierteln der oberen Kolbenhaelfte
  top_ = n_;
  passed_ = 0;
  elapsed_ = 0;
  credit_ = 0;
  acc_ = 0;
  int left = n_;
  // von der Engstelle nach oben auffuellen; die letzte Reihe von der Mitte aus
  for (int gy = kC - 1; gy >= kC - kHalf && left > 0; gy--) {
    std::vector<int> xs;
    for (int gx = 0; gx < kW; gx++) if (inside(gx, gy)) xs.push_back(gx);
    std::sort(xs.begin(), xs.end(), [](int a, int b) { return std::abs(2 * a - 2 * kC + 1) < std::abs(2 * b - 2 * kC + 1); });
    const int take = std::min<int>(left, (int)xs.size());
    for (int k = 0; k < take; k++) {
      int col;
      if (mode == 0) col = 1 + (int)(rbits() % 255u);
      else if (mode == 1) col = 1 + std::min(254, (kC - 1 - gy) * 230 / kHalf);
      else col = 1 + (int)(rbits() % 8u);
      g_[(size_t)gy * kW + xs[(size_t)k]] = (uint8_t)col;
    }
    left -= take;
  }
  n_ -= left;   // falls das Glas nicht reicht
  top_ = n_;
}

void SandGlass::step() {
  tick_odd_ = !tick_odd_;
  auto freecell = [&](int x, int y) { return inside(x, y) && !g_[(size_t)y * kW + x]; };
  for (int gy = kC + kHalf - 2; gy >= kC - kHalf; gy--) {
    for (int k = 0; k < kW; k++) {
      const int gx = tick_odd_ ? k : kW - 1 - k;
      const uint8_t c = g_[(size_t)gy * kW + gx];
      if (!c) continue;
      const int ny = gy + 1;
      int tx = -1;
      if (freecell(gx, ny)) tx = gx;
      else {
        const int d = (rbits() & 1u) ? 1 : -1;
        if (freecell(gx + d, ny)) tx = gx + d;
        else if (freecell(gx - d, ny)) tx = gx - d;
      }
      if (tx < 0) continue;
      if (gy == kC - 1) {   // Engstelle: nur so viele Koerner, wie die Zeit freigibt
        if (credit_ < 1.0) continue;
        credit_ -= 1.0;
        passed_++;
        top_--;
      }
      g_[(size_t)gy * kW + gx] = 0;
      g_[(size_t)ny * kW + tx] = c;
    }
  }
}

void SandGlass::update(uint32_t dt_ms) {
  double dt = dt_ms * 0.001;
  if (dt > 0.1) dt = 0.1;
  const TimerSnap t = override_ ? *override_ : alarm_hub().timer();
  const SandCfg sc = sand_override_ ? *sand_override_ : alarm_hub().sand();
  const bool b = t.active && t.view == 0;
  double frac;
  if (b) {
    if (!bound_ || t.id != last_id_ || n_ == 0 || sc.mode != mode_) restart(t.total_s, sc.mode);
    last_id_ = t.id;
    frac = t.total_s > 0 ? std::min(1.0, std::max(0.0, 1.0 - t.left_s / t.total_s)) : 1.0;
  } else {
    if (bound_ || n_ == 0 || sc.mode != mode_ || (int)total_ != sc.default_s || elapsed_ > total_ + 3.0) restart(sc.default_s, sc.mode);
    elapsed_ += dt;
    frac = std::min(1.0, elapsed_ / total_);
  }
  bound_ = b;
  credit_ = n_ * frac - passed_ + 1e-6;
  acc_ += dt;
  int guard = 0;
  while (acc_ >= 1.0 / kStepHz && guard++ < 12) { step(); acc_ -= 1.0 / kStepHz; }
  if (acc_ > 0.2) acc_ = 0;
}

void SandGlass::render(Frame &f) {
  uint8_t *out = f.raw();
  const float gx = (float)kHalf;
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const float ox = ff_.ox[fc], ax = ff_.ax[fc], bx = ff_.bx[fc], oy = ff_.oy[fc], ay = ff_.ay[fc], by = ff_.by[fc];
    SKIN_FACE_LOOP(m, {
      const float X = ox + ax * u + bx * v, Y = oy + ay * u + by * v;
      const float aX = std::fabs(X), aY = std::fabs(Y);
      int r = 2, g = 3 + (int)((Y + 45.0f) * 0.04f), b = 8 + (int)((Y + 45.0f) * 0.12f);
      if (aY < gx && aX < half_width(aY) + 1.0f) { r += 1; g += 5; b += 12; }   // Glasraum: leichter Blauschimmer
      // Glas: Waende und Deckel
      const float wall = half_width(aY) + 1.3f;
      if (aY < gx + 0.6f && std::fabs(aX - wall) < 0.75f) { r = 90; g = 150; b = 190; }
      else if (aY >= gx + 0.6f && aY < gx + 2.2f && aX < half_width(gx - 0.5f) + 2.6f && aX + aY < 44.5f) { r = 150; g = 120; b = 80; }
      p[0] = clamp8i(r); p[1] = clamp8i(g); p[2] = clamp8i(b);
    });
  }
  // Koerner: jedes in das naechste Pixel jeder Flaeche setzen
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const float ox = ff_.ox[fc], ax = ff_.ax[fc], bx = ff_.bx[fc], oy = ff_.oy[fc], ay = ff_.ay[fc], by = ff_.by[fc];
    const float det = ax * by - bx * ay;
    if (std::fabs(det) < 1e-3f) continue;
    const float id = 1.0f / det;
    for (int cy = kC - kHalf; cy < kC + kHalf; cy++) {
      for (int cx = 0; cx < kW; cx++) {
        const uint8_t c = g_[(size_t)cy * kW + cx];
        if (!c) continue;
        const float X = (float)(cx - kC) + 0.5f - ox, Y = (float)(cy - kC) + 0.5f - oy;
        const int u = (int)std::lround((by * X - bx * Y) * id), v = (int)std::lround((-ay * X + ax * Y) * id);
        if (u < 0 || v < 0 || u >= FACE || v >= FACE) continue;
        uint8_t *p = f.raw() + m.base + v * m.dv + u * m.du;
        int r, g, b;
        rgb_of(c, mode_, pal_, r, g, b);
        p[0] = (uint8_t)r; p[1] = (uint8_t)g; p[2] = (uint8_t)b;
      }
    }
  }
}

// ------------------------------------------------------------------- Timer

TimerViz::TimerViz(const CubeLayout &layout) { make_panel_maps(layout, pm_); }

void TimerViz::update(uint32_t dt_ms) {
  float dt = dt_ms * 0.001f;
  if (dt > 0.1f) dt = 0.1f;
  t_ += dt;
  const TimerSnap t = override_ ? *override_ : alarm_hub().timer();
  active_ = t.active;
  running_ = t.running;
  char buf[24];
  if (!t.active) {
    frac_ = 1.0f;
    sign_.one("TIMER", true, 2.4f);
    sign_.color(0, 90, 130, 170);
    return;
  }
  frac_ = t.total_s > 0 ? (float)std::max(0.0, std::min(1.0, t.left_s / t.total_s)) : 0.0f;
  const int left = (int)std::ceil(t.left_s - 1e-9);
  const int hh = left / 3600, mm = (left / 60) % 60, ss = left % 60;
  if (hh > 0) std::snprintf(buf, sizeof buf, "%d:%02d:%02d", hh, mm, ss);
  else std::snprintf(buf, sizeof buf, "%02d:%02d", mm, ss);
  sign_.one(buf, t.running ? true : ((int)(t_ * 2.0f) & 1) == 0, 2.5f, hh > 0 ? 0 : 27);
  // Farbe: gruen, wird gelb, dann rot
  const float k = frac_;
  int r = k > 0.5f ? (int)(255 * (1.0f - k) * 2) : 255;
  int g = k > 0.5f ? 235 : (int)(235 * k * 2);
  sign_.color(0, std::min(255, r + 40), std::min(255, g + 20), 90);
  bar_[0] = (uint8_t)std::min(255, r); bar_[1] = (uint8_t)std::min(255, g); bar_[2] = 60;
}

void TimerViz::render(Frame &f) {
  uint8_t *out = f.raw();
  const float tw0 = sign_.tw[0] * sign_.scale[0];
  const bool bar_on = active_;
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const float ox = ff_.ox[fc], ax = ff_.ax[fc], bx = ff_.bx[fc], oy = ff_.oy[fc], ay = ff_.ay[fc], by = ff_.by[fc];
    SKIN_FACE_LOOP(m, {
      const float X = ox + ax * u + bx * v, Y = oy + ay * u + by * v;
      const int bg = 6 + (int)((Y + 45.0f) * 0.12f);
      int r = 2, g = 3 + bg / 3, b = 8 + bg;
      const float sc = sign_.scale[0];
      const float dy = Y;
      if (!(dy < -4.5f * sc || dy > 4.5f * sc || X < -(sign_.tw[0] * 0.5f + 1.5f) * sc || X > (sign_.tw[0] * 0.5f + 1.5f) * sc)) {
        const int cv = face_text_cover(sign_.line[0], ff_, fc, u, v, sc, sign_.tw[0], 7.0f, 0.0f);
        if (cv) { r += (sign_.rgb[0][0] - r) * cv / 4; g += (sign_.rgb[0][1] - g) * cv / 4; b += (sign_.rgb[0][2] - b) * cv / 4; }
      }
      if (bar_on) {   // Fortschrittsbalken unter der Zahl: bleibt so lang wie die Restzeit
        const float sy = Y / sc;
        const float x0 = -tw0 * 0.5f;
        if (sy > 5.0f && sy < 5.9f && X >= x0 && X < x0 + tw0 * frac_) { r = bar_[0]; g = bar_[1]; b = bar_[2]; }
        else if (sy > 5.0f && sy < 5.9f && X >= x0 && X < x0 + tw0) { r = 14; g = 18; b = 30; }
      }
      p[0] = clamp8i(r); p[1] = clamp8i(g); p[2] = clamp8i(b);
    });
  }
}

// ------------------------------------------------------------------- Alarm

AlarmOverlay::AlarmOverlay(const CubeLayout &layout) { make_panel_maps(layout, pm_); }

void AlarmOverlay::apply(Frame &f, const RingSnap &r) {
  if (!r.on) return;
  char buf[16];
  if (r.kind == 1) sign_.two("TIMER", -9.5f, 2.4f, "ENDE", 8.0f, 2.4f);
  else {
    std::snprintf(buf, sizeof buf, "%02d:%02d", r.h, r.m);
    sign_.two("WECKER", -9.5f, 2.0f, buf, 8.0f, 2.2f);
  }
  phase_ = ((int)(r.since_s * 2.5) & 1) == 0;
  const int bgr = phase_ ? 190 : 0, bgg = phase_ ? 60 : 0, bgb = 0;
  const int tr = phase_ ? 25 : 255, tg = phase_ ? 6 : 200, tb = phase_ ? 0 : 40;
  uint8_t *out = f.raw();
  for (int fc = 0; fc < 6; fc++) {
    const PanelMap &m = pm_[fc];
    const float ox = ff_.ox[fc], ax = ff_.ax[fc], bx = ff_.bx[fc], oy = ff_.oy[fc], ay = ff_.ay[fc], by = ff_.by[fc];
    SKIN_FACE_LOOP(m, {
      const float X = ox + ax * u + bx * v, Y = oy + ay * u + by * v;
      int rr = bgr, gg = bgg, bb = bgb;
      for (int k = 0; k < sign_.n; k++) {
        const float sc = sign_.scale[k];
        const float dy = Y - sign_.yc[k];
        if (dy < -4.5f * sc || dy > 4.5f * sc || X < -(sign_.tw[k] * 0.5f + 1.5f) * sc || X > (sign_.tw[k] * 0.5f + 1.5f) * sc) continue;
        const int cv = face_text_cover(sign_.line[k], ff_, fc, u, v, sc, sign_.tw[k], 7.0f, sign_.yc[k]);
        if (cv) { rr += (tr - rr) * cv / 4; gg += (tg - gg) * cv / 4; bb += (tb - bb) * cv / 4; }
      }
      p[0] = clamp8i(rr); p[1] = clamp8i(gg); p[2] = clamp8i(bb);
    });
  }
}

}  // namespace cube
