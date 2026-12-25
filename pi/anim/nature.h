// Natur und Physik auf der Wuerfelhaut. Reines C++17, ohne Hardware. Eingaben ueber Animation::set_inputs.
//   Stroemung     tausend Farbpunkte treiben durch ein verwirbeltes Stroemungsfeld (ABC-Fluss), Schwerkraft zieht mit
//   Gluehwuermchen  ca. 70 Leuchtkaefer blinken und gleichen ihren Takt nach und nach an (Pulskopplung), Schuetteln scheucht sie auf
//   Galaxie       Spiralarme mit Kernen an beiden Ecken, drehen sich langsam, Sternenstaub
//   Wellenwanne   Wellengleichung auf der Haut: Tropfen fallen, Wellen laufen ueber Kanten, interferieren und laufen aus
#pragma once
#include <cstdint>

#include "life.h"
#include "skin.h"
#include "walk.h"

namespace cube {

class Flow : public InputAnimation {
 public:
  explicit Flow(const CubeLayout &layout, uint32_t seed = 1);
  ~Flow();
  Flow(const Flow &) = delete;
  Flow &operator=(const Flow &) = delete;
  const char *name() const override { return "Stroemung"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  static constexpr int kParticles = 1100;
  struct P { float p[3]; uint8_t face, hue; uint16_t age; };
  P *pt_ = nullptr;
  SkinGeo skin_;
  TrailField tf_;
  float t_ = 0;
  void flow_at(const float p[3], float v[3]) const;  // Stroemungsvektor (3D, noch nicht in die Flaeche projiziert)

 private:
  bool ensure();
  void respawn(P &q);
  PanelMap pm_[6];
  HuePalette hp_;
};

class Fireflies : public InputAnimation {
 public:
  explicit Fireflies(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Gluehwuermchen"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  static constexpr int kFlies = 70;
  struct Fly { float p[3], h[3]; int face; float phase; float freq; uint8_t hue; };
  Fly fl_[kFlies];
  SkinGeo skin_;
  TrailField tf_;
  float sync_order() const;  // 0..1: wie gleichzeitig blinken sie (Betrag des mittleren Phasenzeigers)

 private:
  bool ensure();
  PanelMap pm_[6];
  HuePalette hp_;
};

class Galaxy : public InputAnimation {
 public:
  explicit Galaxy(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Galaxie"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

 private:
  PanelMap pm_[6];
  HeightMap hm_;
  AzimuthMap az_;
  float sin_[256];
  uint8_t pal_[256][3];
  float t_ = 0, spin_ = 0;
  double ts_ = 0;      // Zeit fuer das Funkeln (double: auch nach Tagen noch feine Schritte)
  float tinv_[256];    // 1 / Dauer eines Auf- und Abglimmens, je nach Zufallswert des Pixels (ca. 2,5 bis 6,5 s)
};

class Ripples : public InputAnimation {
 public:
  explicit Ripples(const CubeLayout &layout, uint32_t seed = 1);
  ~Ripples();
  Ripples(const Ripples &) = delete;
  Ripples &operator=(const Ripples &) = delete;
  const char *name() const override { return "Wellenwanne"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  static constexpr int N = 32, CELLS = 6 * N * N;
  int16_t *h_ = nullptr, *v_ = nullptr;
  SurfaceGraph graph;
  void step();
  void drop(int cell, int amp);
  int energy();  // mittlere |h| (zum Testen)

 private:
  bool ensure();
  PanelMap pm_[6];
  uint8_t pal_[256][3];
  float step_acc_ = 0, rain_ = 0;
  float shake_cool_ = 0;
};

}  // namespace cube
