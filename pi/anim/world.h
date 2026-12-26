// Simulierte Welt fuer die Uhr-/Wetter-/Messwerte-Anzeigen: Uhrzeit, Wetter, vier Messwerte. Reines C++17, ohne Hardware.
#pragma once
#include <cstdint>

#include "anim.h"

namespace cube {

// Uhr ab einer Startzeit (z. B. Zeit des Uebersetzens), laeuft mit der Betriebszeit weiter; ohne echte Uhr (WLAN/NTP) wird sie so simuliert.
class ClockSim {
 public:
  explicit ClockSim(float start_s = 12 * 3600.0f) : t_(start_s) {}
  void step(float dt_s) { t_ += dt_s; if (t_ >= 86400.0f) t_ -= 86400.0f; }
  void set(float s) { t_ = s; }
  void fill(Inputs &in) const { in.clock_s = t_; }
  float seconds() const { return t_; }
  // "hh:mm:ss" aus __TIME__ als Startsekunden
  static float parse_hms(const char *s);

 private:
  float t_;
};

// Wetter: wechselt alle `hold` Sekunden; Temperatur folgt der Wetterlage und driftet.
class WeatherSim {
 public:
  explicit WeatherSim(float hold_s = 24.0f) : hold_(hold_s) {}
  void step(float dt_s);
  void fill(Inputs &in) const {
    in.temp_out = temp; in.weather = code;
    in.weather_ok = true; in.weather_place = true;   // Simulation: immer Daten (fuer GIFs und Tests)
    in.temp_min = temp - 3.0f; in.temp_max = temp + 4.0f;
    in.rain_pct = code == 2 || code == 4 ? 80 : (code == 1 ? 30 : (code == 3 ? 60 : 5));
    in.wind_kmh = 8.0f + 4.0f * code; in.wind_deg = 45 * code + 200;
  }
  int code = 0;
  float temp = 12.0f;

 private:
  float hold_, t_ = 0, target_ = 12.0f;
};

// Vier Messwerte, die langsam auf und ab laufen (jeder mit eigener Periode)
class GaugeSim {
 public:
  void step(float dt_s);
  void fill(Inputs &in) const { for (int i = 0; i < 4; i++) in.gauge[i] = v[i]; }
  float v[4] = {0.6f, 0.4f, 0.5f, 0.7f};

 private:
  float t_ = 0;
};

// Wetterzustand aus dem Home-Assistant-Text ("sunny", "rainy", "snowy", "lightning" ...) in den Code 0..5; -1 unbekannt
int weather_from_text(const char *s);
// Liest aus der Home-Assistant-Antwort den Text hinter "state" (z. B. "rainy"); false, wenn nicht gefunden
bool ha_parse_text(const char *json, char *out, int out_size);

}  // namespace cube
