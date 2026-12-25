// Weitere Musik-Animationen fuer den Wuerfel (zusaetzlich zu Musik und Musikkreis in viz.h). Reines C++17, ohne Hardware.
// Alle lesen dieselben Eingaben (16 Frequenzbaender, Pegel, Schlag, Lagesensor) und bleiben auch ohne Ton lebendig.
//   MusicShock    Schockwelle: bei jedem Schlag laeuft ein Ring von der obersten Ecke ueber alle Flaechen nach unten
//   MusicFall     Spektrogramm-Wasserfall: die letzten Sekunden der 16 Baender fliessen in Fallrichtung ueber die Kanten
//   MusicLiquid   Fluessigkeit: Pegel = Fuellhoehe, Baesse und Hoehen machen Wellen, der Lagesensor kippt die Oberflaeche
//   MusicWarp     Sternenflug: Sterne rasen von der obersten Ecke nach aussen, der Bass bestimmt die Geschwindigkeit
//   MusicMandala  Kaleidoskop: sechszaehlige Blume um die obere und die untere Ecke, die Baender bestimmen die Blattlaengen
//   MusicBurst    Feuerwerk: jeder Schlag zuendet eine Kugel im Innern, die Funken treffen die Haut (Schwerkraft nach Lagesensor)
//   MusicBass     Bassdrum: auf jeder Flaeche pumpt ein Lautsprecher mit Ringen, die nach aussen laufen
//   MusicPlasma   Plasma: drehende Farbwolke im Raum, Bass = Tempo, Mitten = Massstab, Hoehen = Farbe
//   MusicLife     Lebensspiel: jeder Schlag saet eine Kolonie, die Zellen leben ueber die Kanten weiter
//   MusicScope    Oszilloskop: Summe von 16 Sinuswellen (je ein Band) mit Nachleuchten, auf allen Flaechen gleich
#pragma once
#include <cstdint>
#include <vector>

#include "life.h"
#include "skin.h"
#include "viz.h"

namespace cube {

// Gemeinsame Basis: glaettet die Eingaben (Baender, Pegel, Bass/Mitten/Hoehen, Schlag) und ruft dann step(dt) der Animation auf.
class MusicFx : public VizBase {
 public:
  void update(uint32_t dt_ms) override;

 protected:
  explicit MusicFx(const CubeLayout &layout) : VizBase(layout) {}
  virtual void step(float dt) {}
  float bar_[16] = {}, peak_[16] = {};
  float peak_hold_[16] = {};
  float lvl_ = 0, bass_ = 0, mid_ = 0, treb_ = 0, flash_ = 0, hue_ = 0, t_ = 0, dt_ = 0;
  bool beat_ = false;     // in diesem update() kam ein neuer Schlag
  uint32_t beats_ = 0, last_beat_ = 0;
};

class MusicShock : public MusicFx {
 public:
  explicit MusicShock(const CubeLayout &layout);
  const char *name() const override { return "Schockwelle"; }
  void render(Frame &f) override;
  static constexpr int kWaves = 8;
  struct Wave { float pos = 0, speed = 1, amp = 0, hue = 0; bool on = false; };
  Wave w_[kWaves];
  int active() const;

 protected:
  void step(float dt) override;

 private:
  void spawn(float amp, float speed);
  float idle_ = 0;
};

class MusicFall : public MusicFx {
 public:
  explicit MusicFall(const CubeLayout &layout);
  const char *name() const override { return "Wasserfall"; }
  void render(Frame &f) override;
  static constexpr int kRows = 64;
  float hist_[kRows][16] = {};
  float row_beat_[kRows] = {};

 protected:
  void step(float dt) override;

 private:
  int head_ = 0;
  bool pend_ = false;
  float acc_ = 0, frac_ = 0;
  uint8_t pal_[256][3];
};

class MusicLiquid : public MusicFx {
 public:
  explicit MusicLiquid(const CubeLayout &layout);
  const char *name() const override { return "Fluessigkeit"; }
  void render(Frame &f) override;
  float level() const { return level_; }              // Fuellhoehe der Oberflaeche laengs "oben" (Wuerfelkoordinaten, -1.73..1.73)
  const float *gravity() const { return gd_; }         // geglaettete Schwerkraftrichtung

 protected:
  void step(float dt) override;

 private:
  float gd_[3] = {-0.57735027f, -0.57735027f, -0.57735027f}, gs_[3] = {-0.57735027f, -0.57735027f, -0.57735027f};
  float e1_[3] = {}, e2_[3] = {};
  float fill_ = 0.45f, level_ = 0, slosh_ = 0, splash_ = 0, ph_[3] = {}, amp_[3] = {};
};

class MusicWarp : public MusicFx {
 public:
  explicit MusicWarp(const CubeLayout &layout);
  const char *name() const override { return "Sternenflug"; }
  void render(Frame &f) override;
  float speed() const { return speed_; }

 protected:
  void step(float dt) override;

 private:
  float scroll_ = 0, speed_ = 1;
};

class MusicMandala : public MusicFx {
 public:
  explicit MusicMandala(const CubeLayout &layout);
  const char *name() const override { return "Mandala"; }
  void render(Frame &f) override;
  static constexpr int kBins = 64;
  float petal(float a) const;   // Blattlaenge (0..1) bei Faltwinkel a (0..1), fuer Tests

 protected:
  void step(float dt) override;

 private:
  float prof_[kBins + 1] = {};
  float rot_ = 0;
};

class MusicBurst : public MusicFx {
 public:
  explicit MusicBurst(const CubeLayout &layout);
  const char *name() const override { return "Musik-Feuerwerk"; }
  void render(Frame &f) override;
  static constexpr int kBursts = 6;
  struct Burst { float c[3] = {}, age = 0, life = 1.8f, size = 1, hue = 0; uint32_t seed = 1; bool on = false; };
  Burst b_[kBursts];
  int active() const;

 protected:
  void step(float dt) override;

 private:
  void spawn(float size);
  float idle_ = 0, gd_[3] = {-0.57735027f, -0.57735027f, -0.57735027f}, gs_[3] = {-0.57735027f, -0.57735027f, -0.57735027f};
  uint32_t rng_ = 12345;
  float rnd();
};

class MusicBass : public MusicFx {
 public:
  explicit MusicBass(const CubeLayout &layout);
  const char *name() const override { return "Bassdrum"; }
  void render(Frame &f) override;
  float cone() const { return cone_; }   // Radius der Membran in Pixeln

 protected:
  void step(float dt) override;

 private:
  float cone_ = 6, phase_ = 0, bs_ = 0;
  float rad_[FACE * FACE];
};

class MusicPlasma : public MusicFx {
 public:
  explicit MusicPlasma(const CubeLayout &layout);
  const char *name() const override { return "Audio-Plasma"; }
  void render(Frame &f) override;

 protected:
  void step(float dt) override;

 private:
  float p1_ = 0, p2_ = 0, scale_ = 2.5f, bright_ = 0.4f;
};

class MusicLife : public MusicFx {
 public:
  explicit MusicLife(const CubeLayout &layout);
  const char *name() const override { return "Musik-Leben"; }
  void render(Frame &f) override;
  static constexpr int N = 32, CELLS = 6 * N * N;
  int population() const;
  void seed_at(int cell, float radius, int percent);   // Kolonie um eine Zelle saeen
  int generations() const { return gen_; }
  std::vector<uint8_t> alive_, age_, ghost_;

 protected:
  void step(float dt) override;

 private:
  void life_step();
  SurfaceGraph graph_;
  std::vector<uint8_t> next_;
  std::vector<float> cpos_;   // 3 Floats je Zelle
  float acc_ = 0;
  int gen_ = 0, calm_ = 0, last_changes_ = 0;
  uint32_t rng_ = 987654321u;
  uint32_t rbits();
  uint8_t pal_[256][3];
};

class MusicScope : public MusicFx {
 public:
  explicit MusicScope(const CubeLayout &layout);
  const char *name() const override { return "Oszilloskop"; }
  void render(Frame &f) override;
  float wave_at(float x) const;   // Auslenkung in Pixeln bei Querkoordinate x (-45..45), fuer Tests
  static constexpr int kCols = 256;

 protected:
  void step(float dt) override;

 private:
  float ph_[16] = {};
  float amp_[16] = {};
  float col_[kCols + 1] = {};   // Wellenform je Spalte (x = -45 + 90 * i / kCols)
  float glow_[FACE * FACE] = {};
  uint8_t ghue_[FACE * FACE] = {};
  float ax_[FACE * FACE], al_[FACE * FACE];
};

}  // namespace cube
