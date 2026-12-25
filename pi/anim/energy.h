// Energie-Daten fuer die Energie-Anzeige: simulierter Tagesverlauf (ohne Home Assistant) und ein kleiner JSON-Leser.
// Reines C++17, ohne Hardware.
#pragma once
#include <cstdint>

#include "anim.h"

namespace cube {

// Ein Tag (Sonne, Hausverbrauch, Akku laden/entladen, Netz) in ca. 90 s gerafft.
class EnergySim {
 public:
  explicit EnergySim(float day_seconds = 90.0f) : day_(day_seconds) {}
  void step(float dt_s);
  void fill(Inputs &in) const;
  float soc = 0.45f, pv_w = 0, batt_w = 0, grid_w = 0, load_w = 0;  // batt_w > 0: laedt, grid_w > 0: Bezug
  float phase() const { return t_ / day_; }

 private:
  float day_, t_ = 0.18f * 90.0f;  // Start am fruehen Morgen
};

// Liest aus der Home-Assistant-Antwort ({"entity_id":..., "state":"123.4", ...}) den Zustand als Zahl.
// false bei fehlendem "state", "unavailable", "unknown" oder Nicht-Zahl.
bool ha_parse_state(const char *json, float &value);

}  // namespace cube
