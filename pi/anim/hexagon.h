// Hexagon: Bienenwabenmuster aus leuchtenden Sechsecken. Ueber die Waben laufen ringfoermige und schraege Wellen, dazu blitzen einzelne
// Waben auf. Jede Flaeche zeigt das Muster aufrecht (wie die Uhr), die Wellen sind je Flaeche leicht versetzt. Reines C++17, ohne Hardware.
#pragma once
#include <cstdint>

#include "anim.h"
#include "clockviz.h"
#include "walk.h"

namespace cube {

class Hexagon : public Animation {
 public:
  explicit Hexagon(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Hexagon"; }
  void update(uint32_t dt_ms) override { t_ += dt_ms * 0.001f; }
  void render(Frame &f) override;
  void reshuffle(uint32_t seed) override { pal_ = (int)(seed % kPalettes); }

  static constexpr float kR = 7.0f;   // Umkreisradius einer Wabe in Pixeln
  static constexpr int kPalettes = 5;

  // Wabe zu einem Punkt (x, y): Achsenkoordinaten q, r und Mittelpunkt cx, cy (Spitze oben)
  static void cell_of(float x, float y, int &q, int &r, float &cx, float &cy);
  // Abstand zum Rand: Apothema minus Sechseckabstand (> 0 innen, 0 am Rand)
  static float edge_dist(float px, float py);

 private:
  PanelMap pm_[6];
  TextFrame ff_;
  float t_ = 0;
  int pal_ = 0;
  uint32_t seed_;
};

}  // namespace cube
