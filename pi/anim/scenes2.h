// Weitere Szenen: Kamin, Unterwasser, Fraktal. Reines C++17, ohne Hardware.
//   Kamin        niedrige Flammen ueber einem Bett aus glimmender Glut, aufsteigende Funken, ruhiges Flackern (Feuer-Simulation, andere Farben)
//   Unterwasser  Wasser mit Tiefenverlauf (oben hell, unten dunkel), wandernde Lichtmuster (Kaustiken), Lichtstrahlen, Luftblasen und leuchtende Quallen
//   Fraktal      Julia-Menge auf der Kugeloberflaeche (stereografisch abgebildet, daher ohne Naht ueber Kanten und Ecken); der Parameter wandert langsam, die Kugel dreht sich
// Oben/unten kommt vom Lagesensor (Animation::set_inputs).
#pragma once
#include <cstdint>

#include "effects.h"
#include "scenes.h"
#include "skin.h"
#include "walk.h"

namespace cube {

// ------------------------------------------------------------------ Kamin
class Hearth : public Fire {
 public:
  Hearth(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Kamin"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  static constexpr int kSparks = 14;
  struct Spark { float u = 0, v = 0, du = 0, dv = 0, life = 0, max_life = 1; int face = 3; bool on = false; };
  Spark spark_[kSparks];
  int active_sparks() const { int n = 0; for (const Spark &s : spark_) if (s.on) n++; return n; }

 private:
  uint32_t rb();
  float rf() { return (rb() & 0xFFFFFF) / 16777216.0f; }
  PanelMap pm2_[6];
  float t_ = 0, spark_timer_ = 0.2f;
  uint32_t r_ = 1;
};

// ------------------------------------------------------------------ Unterwasser
class Aquarium : public InputAnimation {
 public:
  explicit Aquarium(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Unterwasser"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  static constexpr int kBubbles = 30, kJellies = 4, kTrail = 10;
  struct Bubble { float p[3], h[3]; int face; float phase, speed, life; };
  struct Jelly { float p[3], h[3]; int face; float phase; uint8_t hue; float trail[kTrail][3]; float acc; };
  Bubble bub_[kBubbles];
  Jelly jel_[kJellies];

 private:
  void respawn_bubble(Bubble &b, bool anywhere);
  Splatter spl_;
  PanelMap pm_[6];
  DirTable dir_;
  SkinGeo sk_;
  float t_ = 0;
  float e1_[3] = {0.70710678f, -0.70710678f, 0}, e2_[3] = {0.40824829f, 0.40824829f, -0.81649658f};
};

// ------------------------------------------------------------------ Fraktal
class JuliaSphere : public InputAnimation {
 public:
  explicit JuliaSphere(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Fraktal"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  static constexpr int N = 32, CELLS = 6 * N * N, kMaxIter = 48;
  void compute();                       // Zellfarben neu rechnen
  const uint8_t *cells() const { return rgb_; }
  float c_re() const { return cre_; }
  float c_im() const { return cim_; }

 private:
  PanelMap pm_[6];
  float cdir_[CELLS * 3];
  uint8_t rgb_[CELLS * 3];
  uint8_t pal_[256][3];
  float t_ = 0, acc_ = 1.0f, cre_ = 0.7885f, cim_ = 0;
};

}  // namespace cube
