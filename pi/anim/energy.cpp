#include "energy.h"

#include <cmath>
#include <cstdlib>
#include <cstring>

namespace cube {

void EnergySim::step(float dt) {
  if (dt > 0.2f) dt = 0.2f;
  t_ += dt;
  float ph = std::fmod(t_ / day_, 1.0f);
  // Sonne zwischen 0,25 und 0,75 des Tages; Wolken flackern leicht
  float sun = 0;
  if (ph > 0.22f && ph < 0.78f) sun = std::sin((ph - 0.22f) / 0.56f * 3.14159265f);
  float cloud = 0.82f + 0.18f * std::sin(t_ * 1.3f) * std::sin(t_ * 0.37f + 1.0f);
  pv_w = 4200.0f * sun * sun * cloud;
  // Hausverbrauch: Grundlast plus Spitzen morgens (0,3), mittags (0,5), abends (0,82)
  auto bump = [](float x, float c, float w) { float d = (x - c) / w; return std::exp(-d * d); };
  load_w = 350.0f + 900.0f * bump(ph, 0.30f, 0.04f) + 500.0f * bump(ph, 0.52f, 0.05f) + 1800.0f * bump(ph, 0.84f, 0.05f);
  float want = pv_w - load_w;  // > 0: Ueberschuss
  float b = want;
  if (b > 2500.0f) b = 2500.0f;
  if (b < -2500.0f) b = -2500.0f;
  if (soc >= 0.99f && b > 0) b = 0;
  if (soc <= 0.08f && b < 0) b = 0;
  batt_w = batt_w + (b - batt_w) * (1.0f - std::exp(-dt / 0.6f));
  grid_w = load_w + batt_w - pv_w;
  // 5,1 kWh Akku; Tag in day_ s gerafft
  float scale = 86400.0f / day_;
  soc += batt_w * dt * scale / 3600.0f / 5120.0f;
  if (soc > 1) soc = 1;
  if (soc < 0) soc = 0;
}

void EnergySim::fill(Inputs &in) const {
  in.soc = soc; in.pv_w = pv_w; in.batt_w = batt_w; in.grid_w = grid_w;
}

bool ha_parse_state(const char *json, float &value) {
  if (!json) return false;
  const char *p = std::strstr(json, "\"state\"");
  if (!p) return false;
  p += 7;
  while (*p == ' ' || *p == ':') p++;
  if (*p != '"') return false;
  p++;
  char buf[24];
  int n = 0;
  while (*p && *p != '"' && n < 23) buf[n++] = *p++;
  buf[n] = 0;
  if (*p != '"' || n == 0) return false;
  char *end = nullptr;
  float v = std::strtof(buf, &end);
  if (end == buf || *end != 0 || std::isnan(v)) return false;
  value = v;
  return true;
}

}  // namespace cube
