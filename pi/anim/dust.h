// Sternenstaub (sternenstaub): Tausende glitzernde Staubkoerner treiben um den Wuerfel, sammeln sich langsam zu einer Figur
// (Herz, Stern, Mond, Weihnachtsbaum, Katze, Schneeflocke), halten sie kurz funkelnd und zerfallen wieder zu Staub.
// Die Figur steht aufrecht zur Schwerkraft; Schuetteln laesst sie sofort zerstieben. Reines C++17, ohne Hardware.
#pragma once
#include <cstdint>
#include <vector>

#include "eyecatch.h"

namespace cube {

class StarDust : public SkinShow {
 public:
  explicit StarDust(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Sternenstaub"; }
  static constexpr int kN = 1500, kFigures = 6;
  enum Phase { Dust = 0, Gather, Hold, Disperse, Rest };
  struct Grain {
    float p[3], v[3];  // Richtung (Einheitsvektor) und Geschwindigkeit auf der Haut
    float a, b;        // Zielpunkt in Figurkoordinaten (-1..1, b nach oben)
    float tgt[3], arr; // Zielrichtung (aktuell, folgt der Schwerkraft) und Ankunft 0..1
    float delay;       // Verzoegerung, bevor das Korn zur Figur fliegt (s)
    float base[3];     // Farbe in der Figur
    float bright, ph;  // Grundhelligkeit, Funkelphase
  };
  std::vector<Grain> g_;
  Phase phase_ = Dust;
  int figure_ = -1;      // aktuelle Figur (0 = Herz ...)
  int cycles_ = 0;       // fertige Durchlaeufe
  float cycle_t_ = 0;    // Zeit seit Beginn des Durchlaufs (s)
  float phase_t_ = 0;    // Zeit seit Beginn der Phase (s)
  float centre_[3] = {1, 0, 0};
  int formed() const;    // Koerner, die ihren Zielpunkt fast erreicht haben
  static const char *figure_name(int i);
  static bool inside(int fig, float a, float b);  // liegt (a,b) in der Figur?

 protected:
  void tick(float dt) override;
  void draw() override;

 private:
  void start_cycle();
  void burst();
  void basis(float n[3], float r[3], float u[3]) const;
  void target(const Grain &gr, const float n[3], const float r[3], const float u[3], float out[3]) const;
  void plotc(const float d[3], float r, float g, float b);
  std::vector<uint8_t> buf_, star_;
  float face_n_[6][3];  // Mittelpunkt-Richtungen der sechs Flaechen (dort wird die Figur nicht verzerrt)
  int started_ = 0;
  float decay_ = 0.5f, fade_ = 0;
};

}  // namespace cube
