// Zeichnende Animationen: leuchtende Spuren auf der Wuerfelhaut (TrailField im 48-KB-Pool). Reines C++17, ohne Hardware.
//   Spirograph  fuenf Stifte zeichnen Rosenkurven auf die Kugel um den Wuerfelmittelpunkt; die Haut ist die Projektion von innen
//   Attraktor   seltsame Attraktoren (Thomas, Lorenz, Aizawa): 500 Teilchen zeichnen ihre Form, die Projektion dreht langsam
//   Tesserakt   vierdimensionaler Hyperwuerfel dreht durch die 4D-Ebenen (XW, YW, ZW), seine 32 Kanten werden von der Mitte auf die Haut projiziert
//   Rauch       Teilchen steigen entgegen der Schwerkraft von der tiefsten Stelle auf und verwirbeln (Teilchenrauch, keine Stroemungsrechnung)
#pragma once
#include <cstdint>

#include "art.h"

namespace cube {

// Richtung vom Wuerfelmittelpunkt -> Punkt auf der Haut (face, p). false bei Nullvektor.
bool project_dir(const float d[3], int &face, float p[3]);

class Spirograph : public InputAnimation {
 public:
  static constexpr int kPens = 5;
  explicit Spirograph(const CubeLayout &layout, uint32_t seed = 1);
  ~Spirograph() override {}
  const char *name() const override { return "Spirograph"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  void reshuffle(uint32_t seed) override;
  long drawn() const { return drawn_; }

 private:
  bool ensure();
  void pen_dir(int i, double t, float d[3]) const;
  SkinGeo skin_;
  PanelMap pm_[6];
  HuePalette hp_;
  TrailField tf_;
  double t_ = 0;
  float a_[kPens], b_[kPens], th0_[kPens], th1_[kPens], ph_[kPens];
  float spin_ = 0, decay_s_ = 2.5f;
  long drawn_ = 0;
};

class Attractor : public InputAnimation {
 public:
  static constexpr int kParticles = 500;
  enum Kind { Thomas = 0, Lorenz, Aizawa, KINDS };
  explicit Attractor(const CubeLayout &layout, uint32_t seed = 1);
  ~Attractor() override;
  Attractor(const Attractor &) = delete;
  Attractor &operator=(const Attractor &) = delete;
  const char *name() const override { return "Attraktor"; }
  const char *status() const override;
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  void reshuffle(uint32_t seed) override;
  int kind() const { return kind_; }
  float max_abs() const;  // groesster Betrag einer Koordinate (zum Testen: bleibt endlich)

 private:
  struct P { float x[3]; };
  bool ensure();
  void init_kind(int k);
  void deriv(const float x[3], float d[3]) const;
  SkinGeo skin_;
  PanelMap pm_[6];
  HuePalette hp_;
  TrailField tf_;
  P *pt_ = nullptr;
  int kind_ = 0;
  float t_ = 0, kind_t_ = 0, angle_ = 0, dt_int_ = 0.05f, scale_ = 1, centre_[3] = {0, 0, 0};
  uint8_t hue_base_ = 0;
};

// Tesserakt (4D-Wuerfel): 16 Ecken (+-1,+-1,+-1,+-1), 32 Kanten. Gedreht in allen sechs Ebenen (die drei mit W machen das "Umstuelpen"),
// perspektivisch nach 3D abgebildet und wie bei den anderen Spuren vom Mittelpunkt auf die Haut projiziert. Die Kanten sind Geraden
// im Raum und erscheinen auf jeder Wuerfelflaeche als gerade Linien. Farbe und Helligkeit folgen der vierten Koordinate (W), die
// Verbindungskanten in W-Richtung haben einen eigenen Farbton. Schuetteln beschleunigt die Drehung.
class Tesseract : public InputAnimation {
 public:
  static constexpr int kVerts = 16, kEdges = 32;
  explicit Tesseract(const CubeLayout &layout, uint32_t seed = 1);
  ~Tesseract() override {}
  const char *name() const override { return "Tesserakt"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  void reshuffle(uint32_t seed) override;
  long drawn() const { return drawn_; }
  // Groesster Betrag einer 3D-Koordinate der abgebildeten Ecken (zum Testen: bleibt endlich)
  float max_abs() const { return max_abs_; }

 private:
  bool ensure();
  void pose(float v3[kVerts][3], float w[kVerts]) const;  // gedrehte und abgebildete Ecken
  void line(const float a[3], const float b[3], float wa, float wb, bool w_edge);
  SkinGeo skin_;
  PanelMap pm_[6];
  HuePalette hp_;
  TrailField tf_;
  float ang_[6] = {};      // Winkel der sechs Drehebenen: XW, YW, ZW, XY, XZ, YZ
  float rate_[6] = {};     // Winkelgeschwindigkeit (rad/s)
  float spin_ = 0;         // Drehung um die Raumdiagonale
  float decay_s_ = 0.07f;
  float max_abs_ = 0;
  uint8_t hue_base_ = 0;
  float hue_drift_ = 0;
  long drawn_ = 0;
};

class Smoke : public InputAnimation {
 public:
  static constexpr int kParticles = 1200;
  explicit Smoke(const CubeLayout &layout, uint32_t seed = 1);
  ~Smoke() override;
  Smoke(const Smoke &) = delete;
  Smoke &operator=(const Smoke &) = delete;
  const char *name() const override { return "Rauch"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  void reshuffle(uint32_t seed) override;
  struct P { float p[3]; uint8_t face; uint16_t age, life; };
  P *pt_ = nullptr;
  SkinGeo skin_;
  float mean_height() const;  // mittlere Hoehe der Teilchen entgegen der Schwerkraft (-1..1), zum Testen

 private:
  bool ensure();
  void respawn(P &q);
  PanelMap pm_[6];
  TrailField tf_;
  uint8_t pal_[256][3];
  float t_ = 0;
  int pal_idx_ = 0;
  void set_palette(int k);
};

}  // namespace cube
