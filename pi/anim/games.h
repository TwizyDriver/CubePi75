// Spiele und Spielzeug auf der Wuerfelhaut. Reines C++17, ohne Hardware.
//   Tron      vier Lichtmotorraeder fahren ueber die Haut, ziehen Waende, weichen aus, bis nur noch eines uebrig ist
//   Ameise    Langtons Ameisen (drei Stueck) bauen Muster und nach ca. 10000 Schritten ihre "Autobahn" ueber die Kanten
//   Flummis   sechs Gummibaelle hopsen im Innern des Wuerfels (Schwerkraft!); die Haut leuchtet dort, wo sie nah kommen
//   Leben     Conways Game of Life auf der Haut (halbe Aufloesung), Alter als Farbe, setzt sich selbst neu auf
#pragma once
#include <cstdint>

#include "life.h"
#include "skin.h"
#include "walk.h"

namespace cube {

class Tron : public InputAnimation {
 public:
  explicit Tron(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Tron"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  static constexpr int kCycles = 4;
  struct Cyc { float p[3], h[3]; int face; bool alive; uint8_t hue; int cell; };
  Cyc c_[kCycles];
  SkinGeo skin_;
  TrailField tf_;
  int alive() const;
  int rounds() const { return rounds_; }
  void new_round();
  void tick();

 private:
  bool ensure();
  int free_run(const float p[3], const float h[3], int face, int max_steps) const;  // freie Zellen geradeaus
  PanelMap pm_[6];
  HuePalette hp_;
  float acc_ = 0, round_t_ = 0, fade_ = 0;
  bool fading_ = false;
  int rounds_ = 0;
};

class Ants : public InputAnimation {
 public:
  explicit Ants(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Ameise"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  static constexpr int kAnts = 3;
  struct Ant { float p[3], h[3]; int face; uint8_t hue; };
  Ant a_[kAnts];
  SkinGeo skin_;
  uint8_t *cells_ = nullptr;  // 0 = aus, sonst Farbton des letzten Besuchers (1..255)
  long steps_ = 0;
  int colored() const;  // Zahl der gefaerbten Zellen
  void reset();
  void step_ant(Ant &a);

 private:
  bool ensure();
  PanelMap pm_[6];
  HuePalette hp_;
  float acc_ = 0, age_ = 0;
};

class Bouncers : public InputAnimation {
 public:
  explicit Bouncers(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Flummis"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  static constexpr int kBalls = 6;
  static constexpr float kRadius = 0.2f;
  struct Ball { float p[3], v[3]; uint8_t hue; };
  Ball b_[kBalls];

 private:
  PanelMap pm_[6];
  SkinGeo skin_;
  HuePalette hp_;
  float shake_cool_ = 0;
};

class ConwayLife : public InputAnimation {
 public:
  explicit ConwayLife(const CubeLayout &layout, uint32_t seed = 1);
  ~ConwayLife();
  ConwayLife(const ConwayLife &) = delete;
  ConwayLife &operator=(const ConwayLife &) = delete;
  const char *name() const override { return "Leben"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  static constexpr int N = 32, CELLS = 6 * N * N;
  uint8_t *alive_ = nullptr, *next_ = nullptr, *age_ = nullptr;
  SurfaceGraph graph;
  int population() const;
  void step();
  void seed(int percent);
  int generations() const { return gen_; }

 private:
  bool ensure();
  PanelMap pm_[6];
  uint8_t pal_[256][3];
  bool flip_ = false;
  float acc_ = 0;
  int gen_ = 0, calm_ = 0, last_changes_ = 0;
};

}  // namespace cube
