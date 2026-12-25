#include "world.h"

#include <cmath>
#include <cstring>

namespace cube {

float ClockSim::parse_hms(const char *s) {
  int h = 12, m = 0, sec = 0;
  if (s && std::strlen(s) >= 8 && s[2] == ':' && s[5] == ':') {
    h = (s[0] - '0') * 10 + (s[1] - '0');
    m = (s[3] - '0') * 10 + (s[4] - '0');
    sec = (s[6] - '0') * 10 + (s[7] - '0');
  }
  return (float)(h * 3600 + m * 60 + sec);
}

void WeatherSim::step(float dt) {
  t_ += dt;
  if (t_ >= hold_) {
    t_ = 0;
    code = (code + 1) % 6;
    static const float base[6] = {18.0f, 11.0f, 7.0f, -2.0f, 15.0f, 3.0f};
    target_ = base[code];
  }
  temp += (target_ - temp) * (1.0f - std::exp(-dt / 5.0f));
}

void GaugeSim::step(float dt) {
  t_ += dt;
  static const float per[4] = {37.0f, 23.0f, 53.0f, 29.0f}, ph[4] = {0.0f, 1.7f, 3.1f, 4.4f};
  for (int i = 0; i < 4; i++) v[i] = 0.5f + 0.45f * std::sin(6.2831853f * t_ / per[i] + ph[i]);
}

int weather_from_text(const char *s) {
  if (!s) return -1;
  struct E { const char *k; int c; };
  static const E tab[] = {{"sunny", 0}, {"clear", 0}, {"partlycloudy", 1}, {"cloudy", 1}, {"rainy", 2}, {"pouring", 2},
                          {"snowy", 3}, {"hail", 3}, {"lightning", 4}, {"fog", 5}};
  for (const E &e : tab) if (std::strstr(s, e.k)) return e.c;
  return -1;
}

bool ha_parse_text(const char *json, char *out, int out_size) {
  if (!json || out_size < 2) return false;
  const char *p = std::strstr(json, "\"state\"");
  if (!p) return false;
  p += 7;
  while (*p == ' ' || *p == ':') p++;
  if (*p != '"') return false;
  p++;
  int n = 0;
  while (*p && *p != '"' && n < out_size - 1) out[n++] = *p++;
  out[n] = 0;
  return *p == '"' && n > 0;
}

}  // namespace cube
