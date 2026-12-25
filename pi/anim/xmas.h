// Weihnachts-Animationen auf der Wuerfelhaut. Reines C++17, ohne Hardware. Schwerkraft ueber Animation::set_inputs.
//   Schneefall    Flocken rieseln in Schwerkraftrichtung ueber die Haut, unten sammelt sich eine Schneehaube
//   Lichterkette  drei Lichterketten laufen ueber Flaechen und Kanten, Muster wechseln (ruhig, Lauflicht, Funkeln, Blinken)
//   Sternenhimmel Sterne funkeln, eine Milchstrasse, Sternschnuppen
//   Zuckerstange  rot/weisse (oder gruen/weisse) Spiralstreifen drehen sich um die Raumdiagonale
#pragma once
#include <cstdint>

#include "life.h"
#include "skin.h"
#include "walk.h"

namespace cube {

class Snowfall : public InputAnimation {
 public:
  explicit Snowfall(const CubeLayout &layout, uint32_t seed = 1);
  ~Snowfall();
  Snowfall(const Snowfall &) = delete;
  Snowfall &operator=(const Snowfall &) = delete;
  const char *name() const override { return "Schneefall"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  static constexpr int kFlakes = 260;
  struct Flake { float p[3]; uint8_t face; uint8_t big; uint16_t life; float sway; };
  Flake *fl_ = nullptr;
  SkinGeo skin_;
  TrailField tf_;

 private:
  bool ensure();
  void respawn(Flake &q);
  PanelMap pm_[6];
  HeightMap hm_;
  float t_ = 0;
};

class FairyLights : public InputAnimation {
 public:
  explicit FairyLights(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Lichterkette"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  static constexpr int kStrands = 3, kPath = 630, kEvery = 7, kBulbs = kPath / kEvery;
  uint16_t path_[kStrands][kPath];  // Zellen entlang der Kette
  SkinGeo skin_;
  TrailField tf_;
  int mode() const { return mode_; }

 private:
  bool ensure();
  float bulb(int strand, int i) const;  // Helligkeit 0..1 im aktuellen Muster
  PanelMap pm_[6];
  HuePalette hp_;
  float t_ = 0;
  int mode_ = 0;
};

class Starfield : public InputAnimation {
 public:
  explicit Starfield(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Sternenhimmel"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  static constexpr int kBig = 36, kMeteors = 3;
  uint16_t big_[kBig];
  struct Meteor { bool on = false; float p[3], h[3]; int face = 0; float life = 0; };
  Meteor m_[kMeteors];
  SkinGeo skin_;
  TrailField tf_;

 private:
  bool ensure();
  PanelMap pm_[6];
  float t_ = 0, next_meteor_ = 1.0f;
  float band_[256];
};

class CandyCane : public InputAnimation {
 public:
  explicit CandyCane(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Zuckerstange"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

 private:
  PanelMap pm_[6];
  HeightMap hm_;
  AzimuthMap az_;
  float sin_[256];
  float t_ = 0, spin_ = 0;
};

}  // namespace cube
