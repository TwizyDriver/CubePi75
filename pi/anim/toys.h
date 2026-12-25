// Weitere Animationen fuer die Wuerfelhaut. Reines C++17, ohne Hardware. Alle laufen ohne Naht ueber Kanten und Ecken.
//   Korallen  Reaktions-Diffusion (Gray-Scott): Korallen, Teilungen, Labyrinthe; Schuetteln streut neue Keime
//   Blitze    Gewitter: Blitze mit Verzweigungen laufen von oben (Schwerkraft!) nach unten ueber die Haut
//   Wasser    Wasser im Wuerfel: der Spiegel schwappt nach, wenn man kippt, Schuetteln macht Wellen
//   Murmeln   sechs Murmeln rollen bergab (Schwerkraft), stossen sich ab und ziehen Farbspuren
//   Schlange  Schlange mit Autopilot jagt Aepfel ueber die Kanten, Kippen zieht sie zur Seite
//   Schwarm   vier bunte Fischschwaerme (Boids) fliehen vor einem Raubfisch
// Schwerkraft/Schuetteln kommen ueber Animation::set_inputs (echter IMU oder MotionSim).
#pragma once
#include <cstdint>

#include "anim.h"
#include "effects.h"
#include "life.h"
#include "skin.h"
#include "walk.h"

namespace cube {

// ------------------------------------------------------------------ Korallen
class Coral : public InputAnimation {
 public:
  explicit Coral(const CubeLayout &layout, uint32_t seed = 1);
  ~Coral();
  Coral(const Coral &) = delete;
  Coral &operator=(const Coral &) = delete;
  const char *name() const override { return "Korallen"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  const char *status() const override;

  static constexpr int N = 32;
  static constexpr int CELLS = 6 * N * N;
  static constexpr float kStepsPerSec = 360.0f;
  struct Regime { float f, k; const char *name; };
  static constexpr int kRegimes = 4;
  static const Regime regimes[kRegimes];
  static constexpr float kRegimeSecs = 80.0f;

  void step();
  void reseed(int blobs);
  void set_regime(int r);
  float mean_b();
  SurfaceGraph graph;
  uint16_t *a_ = nullptr, *b_ = nullptr, *a2_ = nullptr, *b2_ = nullptr;  // Zustand 0..65535, im gemeinsamen Arbeitsspeicher
  int regime_ = 0;
  float da = 0.20f, db = 0.10f;

 private:
  bool ensure();
  PanelMap pm_[6];
  uint8_t pal_[256][3];
  bool flip_ = false;
  float step_acc_ = 0, regime_t_ = 0;
  float shake_cool_ = 0;
};

// ------------------------------------------------------------------ Blitze
class Lightning : public InputAnimation {
 public:
  explicit Lightning(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Blitze"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  struct Walker { bool on = false; float p[3], h[3]; int face = 0; int left = 0; int power = 255; bool main = false; };
  static constexpr int kWalkers = 12;
  Walker w_[kWalkers];
  SkinGeo skin_;
  TrailField tf_;
  void strike();  // neuen Blitz starten
  int active() const;
  float flash_ = 0;

 private:
  bool ensure();
  void advance(Walker &w);
  PanelMap pm_[6];
  uint8_t pal_[256][3];
  float next_ = 1.0f, second_ = -1.0f, step_acc_ = 0;
};

// ------------------------------------------------------------------ Wasser
class Water : public InputAnimation {
 public:
  explicit Water(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Wasser"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  float u_[3] = {0.57735027f, 0.57735027f, 0.57735027f};  // Richtung "oben" des Wasserspiegels (hinkt der Schwerkraft nach)
  float vel_[3] = {0, 0, 0};
  float energy_ = 0;  // Unruhe: Wellenhoehe
  static constexpr float kLevel = -0.18f;  // Fuellstand (Hoehe der Wasserebene im Wuerfel, 0 = halb voll)
  float t() const { return (float)t_; }

 private:
  PanelMap pm_[6];
  SkinGeo skin_;
  float sin_[1024];
  uint8_t pal_[256][3];  // Tiefenfarbe
  double t_ = 0;
};

// ------------------------------------------------------------------ Murmeln
class Marbles : public InputAnimation {
 public:
  explicit Marbles(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Murmeln"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  struct Marble { float p[3], v[3]; int face; uint8_t hue; };
  static constexpr int kMarbles = 6;
  Marble m_[kMarbles];
  SkinGeo skin_;
  TrailField tf_;

 private:
  bool ensure();
  void draw(const Marble &m);
  PanelMap pm_[6];
  HuePalette hp_;
};

// ------------------------------------------------------------------ Schlange
class Snake : public InputAnimation {
 public:
  explicit Snake(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Schlange"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  static constexpr int kMaxLen = 110, kStartLen = 18;
  float p_[3], h_[3];
  int face_ = 0;
  uint16_t hist_[kMaxLen + 8];  // Zellen der letzten Schritte, Kopf bei hist_[head_]
  int head_ = 0, len_ = kStartLen;
  float apple_[3];
  int apple_face_ = 0, via_ = 0;
  int eaten_ = 0, games_ = 0;
  SkinGeo skin_;
  TrailField tf_;

 private:
  bool ensure();
  void new_apple();
  void restart();
  void step_move(float dist);
  PanelMap pm_[6];
  HuePalette hp_;
  float acc_ = 0, t_ = 0;
  uint8_t hue0_ = 90;
};

// ------------------------------------------------------------------ Schwarm
class Boids : public InputAnimation {
 public:
  explicit Boids(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Schwarm"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  struct Boid { float p[3], h[3]; int face; uint8_t group; };
  static constexpr int kBoids = 120;
  Boid b_[kBoids];
  Boid pred_;
  SkinGeo skin_;
  TrailField tf_;

 private:
  bool ensure();
  PanelMap pm_[6];
  HuePalette hp_;
  float pred_turn_ = 0;
};

}  // namespace cube
