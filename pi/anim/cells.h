// Zellautomaten und Voronoi-Glas auf der Wuerfelhaut (32 x 32 Zellen je Flaeche, Nachbarschaft ueber die Kanten, 48-KB-Pool). Reines C++17.
//   Zyklisch    Zellen ruecken im Kreis der Zustaende vor, wenn genug Nachbarn schon einen Schritt weiter sind: farbige Spiralwellen
//   Gehirn      Brians Gehirn: bereit -> feuernd -> sterbend; Gleiter und Funkenschwaerme
//   Hodgepodge  Belousov-Zhabotinsky-artige Wellen (Hodgepodge-Maschine): Spiralen und Zielscheiben
//   Sandhaufen  Abelscher Sandhaufen: Koerner fallen auf eine Stelle und rutschen als Lawinen ab, die Ecken des Wuerfels sind Abfluss
//   Buntglas    Voronoi-Zellen wandern wie Bleiglasscheiben, dunkle Bleilinien, leuchtende Scheiben
#pragma once
#include <cstdint>

#include "art.h"
#include "life.h"

namespace cube {

class CyclicCA : public InputAnimation {
 public:
  static constexpr int N = 32, CELLS = 6 * N * N;
  explicit CyclicCA(const CubeLayout &layout, uint32_t seed = 1);
  ~CyclicCA() override {}
  const char *name() const override { return "Spiralen"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  void reshuffle(uint32_t seed) override;
  void reseed();
  void set_variant(int v, const int *custom = nullptr);  // custom = {Zustaende, Schwelle}, zum Ausprobieren
  void step();
  int states() const { return n_; }
  int changes() const { return last_changes_; }
  const uint8_t *cells() const { return a_; }

 private:
  bool ensure();
  SurfaceGraph graph;
  PanelMap pm_[6];
  PalFader pal_;
  uint8_t *a_ = nullptr, *b_ = nullptr, *pool_tmp_ = nullptr;
  bool flip_ = false;
  int n_ = 14, thr_ = 3, last_changes_ = 0, calm_ = 0, variant_ = 0;
  float acc_ = 0, speed_ = 18, age_ = 0;
};

class BriansBrain : public InputAnimation {
 public:
  static constexpr int N = 32, CELLS = 6 * N * N;
  explicit BriansBrain(const CubeLayout &layout, uint32_t seed = 1);
  ~BriansBrain() override {}
  const char *name() const override { return "Gehirn"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  void reshuffle(uint32_t seed) override;
  void reseed(int percent);
  void step();
  int firing() const;
  const uint8_t *cells() const { return a_; }

 private:
  bool ensure();
  SurfaceGraph graph;
  PanelMap pm_[6];
  uint8_t pal_[3][3];
  uint8_t *a_ = nullptr, *b_ = nullptr;
  bool flip_ = false;
  float acc_ = 0, age_ = 0;
  int low_ = 0;
};

class Hodgepodge : public InputAnimation {
 public:
  static constexpr int N = 32, CELLS = 6 * N * N;
  static constexpr int kMax = 99;  // Zustaende 0 (gesund) .. kMax (krank)
  explicit Hodgepodge(const CubeLayout &layout, uint32_t seed = 1);
  ~Hodgepodge() override {}
  const char *name() const override { return "Hodgepodge"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  void reshuffle(uint32_t seed) override;
  void reseed();
  void step();
  int infected() const;  // Zellen mit 0 < Zustand
  const uint8_t *cells() const { return a_; }

 private:
  bool ensure();
  SurfaceGraph graph;
  PanelMap pm_[6];
  PalFader pal_;
  uint8_t *a_ = nullptr, *b_ = nullptr, *pool_tmp_ = nullptr;
  bool flip_ = false;
  int k1_ = 2, k2_ = 3, g_ = 28;
  float acc_ = 0, age_ = 0;
};

class Sandpile : public InputAnimation {
 public:
  static constexpr int N = 32, CELLS = 6 * N * N;
  explicit Sandpile(const CubeLayout &layout, uint32_t seed = 1);
  ~Sandpile() override {}
  const char *name() const override { return "Sandhaufen"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  void reshuffle(uint32_t seed) override;
  void reset();
  bool relax(int max_sweeps);  // true, wenn stabil
  long grains() const { return added_; }
  int max_height() const;
  bool stable() const;
  const uint8_t *heights() const { return h_; }

 private:
  bool ensure();
  SurfaceGraph graph;
  PanelMap pm_[6];
  PalFader pal_;
  uint8_t *h_ = nullptr, *flash_ = nullptr, *deg_ = nullptr;
  int src_[3] = {0, 0, 0}, nsrc_ = 1;
  long added_ = 0;
  float age_ = 0, acc_ = 0;
  int base_ = 0;
};

class StainedGlass : public InputAnimation {
 public:
  static constexpr int N = 32, CELLS = 6 * N * N, kSeeds = 12;
  explicit StainedGlass(const CubeLayout &layout, uint32_t seed = 1);
  ~StainedGlass() override {}
  const char *name() const override { return "Buntglas"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  void reshuffle(uint32_t seed) override;
  struct Seed { float p[3], h[3]; int face; uint8_t hue; };
  Seed s_[kSeeds];
  const uint8_t *owner() const { return owner_; }

 private:
  bool ensure();
  void assign();
  SkinGeo skin_;
  FaceVec fv_[6];
  PanelMap pm_[6];
  PalFader pal_;
  uint8_t *owner_ = nullptr, *margin_ = nullptr, *shade_ = nullptr;
  float t_ = 0, jump_t_ = 6.0f, pal_t_ = 45.0f;
};

}  // namespace cube
