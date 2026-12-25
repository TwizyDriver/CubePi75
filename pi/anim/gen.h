// Generative und technische Animationen fuer den Wuerfel (Basisklasse SkinShow aus eyecatch.h). Reines C++17, ohne Hardware.
//   Reaktion      (reaktion)      Gray-Scott-Reaktion-Diffusion auf der Haut: Flecken, Korallen, Labyrinthe und Wuermer wachsen ueber alle Kanten; alle ca. 70 s neues Muster
//   Lorenz        (lorenz)        drei leuchtende Faeden laufen im Lorenz-Attraktor (Schmetterling), von der Wuerfelmitte aus gesehen; Spur mit Farbverlauf
//   Voronoi       (voronoi)       wandernde Zellen mit leuchtenden Membranen und Zellkernen (Zellbiologie-Look)
//   Glasfaser     (glasfaser)     Netz aus Leitungen ueber die Haut, Lichtpulse rasen durch das Netz und blitzen an den Knoten auf
//   Reaktorkern   (reaktorkern)   der Kern heizt sich langsam auf, Hitze scheint durch die Fugen der Metallbloecke, Alarm, dann spuelt eine Kuehlwelle von oben nach unten
#pragma once
#include <cstdint>
#include <vector>

#include "eyecatch.h"

namespace cube {

class Reaction : public SkinShow {
 public:
  explicit Reaction(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Reaktion"; }
  int preset_ = 0;
  float mean_b() const;
  float var_b() const;
  int steps_per_frame_ = 3;

 protected:
  void tick(float dt) override;
  void draw() override;

 private:
  void reseed(int preset);
  void blob(const float d[3], float radius);
  void step();
  std::vector<float> A_, B_, A2_, B2_;
  std::vector<int> nb_;
  float f_ = 0.0367f, k_ = 0.0649f, age_ = 0;
  uint8_t pal_[5][256][3];
  uint32_t last_beat_ = 0;
  bool beat_init_ = false;
  float shake_cool_ = 0;
};

class Lorenz : public SkinShow {
 public:
  explicit Lorenz(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Lorenz"; }
  static constexpr int kTrails = 3, kLen = 1600;
  struct Trail { float x, y, z; std::vector<float> pts; };  // pts: 3 Werte je Punkt, aelteste zuerst
  Trail trail_[kTrails];

 protected:
  void tick(float dt) override;
  void draw() override;

 private:
  void integrate(Trail &t, float h);
  void plotc(const float d[3], float r, float g, float b);
  std::vector<uint8_t> buf_;
  float acc_ = 0, rot_ = 0;
};

class Voronoi : public SkinShow {
 public:
  explicit Voronoi(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Voronoi"; }
  static constexpr int kSeeds = 22;
  float seed_dir_[kSeeds][3];  // aktuelle Position der Zellkerne
  int edge_cells_ = 0;

 protected:
  void tick(float dt) override;
  void draw() override;

 private:
  float base_[kSeeds][3], axis_[kSeeds][3], omega_[kSeeds], hue_[kSeeds][3];
  float phase_ = 0, speed_ = 1.0f;
};

class FiberNet : public SkinShow {
 public:
  explicit FiberNet(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Glasfaser"; }
  static constexpr int kNodes = 24;
  struct Edge { int a, b; float len; std::vector<float> pts; };  // pts: 3 Werte je Stueck, von a nach b
  struct Pulse { int edge; bool fwd; float s, speed; float col[3]; };
  std::vector<Edge> edges_;
  std::vector<Pulse> pulses_;
  float node_dir_[kNodes][3];
  float flash_[kNodes] = {};
  long arrivals_ = 0;  // Zaehler Pulse, die an einem Knoten angekommen sind (Test)

 protected:
  void tick(float dt) override;
  void draw() override;

 private:
  void plotc(const float d[3], float r, float g, float b);
  std::vector<uint8_t> base_, trail_;
  std::vector<int> node_cells_[kNodes];
  std::vector<float> node_w_[kNodes];
  std::vector<int> adj_[kNodes];  // Kanten je Knoten
  uint32_t last_beat_ = 0;
  bool beat_init_ = false;
};

class ReactorCore : public SkinShow {
 public:
  explicit ReactorCore(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Reaktorkern"; }
  static constexpr float kBuild = 30.0f, kCritical = 8.0f, kPurge = 4.0f, kHeat0 = 0.34f;
  float cyc_ = 0;
  float heat() const { return heat_; }
  int phase() const { return cyc_ < kBuild ? 0 : (cyc_ < kBuild + kCritical ? 1 : 2); }
  int cycles_ = 0;

 protected:
  void tick(float dt) override;
  void draw() override;

 private:
  float heat_ = 0.12f;
  float front_ = 1.3f;
  uint8_t pal_[256][3];
  std::vector<float> blk_;  // Zufallswert je Metallblock
};

}  // namespace cube
