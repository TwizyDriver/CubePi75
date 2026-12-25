// Fliessende Muster als Funktion der 3D-Position auf der Wuerfelhaut (nahtlos ueber alle Kanten und Ecken). Reines C++17, ohne Hardware.
//   Seifenblase  Interferenzfarben eines duennen Films, der verwirbelt und nach unten ablaeuft (Schwerkraft: oben duenner)
//   Marmor       verwirbelte Adern wie in Marmor oder Achat, Farbwelt wechselt
//   Kaleidoskop  Muster in der Grundzelle der Wuerfel-Spiegelsymmetrie (48fach): Mandalas, die ueber alle Flaechen laufen
//   Moire        drei wandernde Wellenquellen ueberlagern sich zu Interferenzringen
//   Chladni      stehende Wellen: leuchtende Knotenlinien wie Sand auf einer schwingenden Platte, die Schwingungsform wechselt fliessend
// Seifenblase, Marmor, Kaleidoskop und Moire rechnen auf 32 x 32 je Flaeche und werden bilinear auf 64 x 64 vergroessert.
#pragma once
#include <cstdint>

#include "anim.h"
#include "effects.h"
#include "skin.h"
#include "walk.h"

namespace cube {

struct FaceVec { float p0[3], ru[3], rv[3]; };  // Mitte von Pixel (0,0) und Schritte in u und v (Wuerfelkoordinaten, Kantenlaenge 2)
void face_vectors(FaceVec out[6]);

float sin_turns(float x);                 // sin(2 pi x), x in Umdrehungen, beliebiger Betrag (Tabelle mit Interpolation)
inline float cos_turns(float x) { return sin_turns(x + 0.25f); }
float fast_sqrt(float x);

// Farbverlaeufe (alle zyklisch, Index 0..255) und weiches Ueberblenden
// Farbverlauf Nummer idx (0..7, wie PalFader) als 256 Eintraege, zyklisch. Fuer die OpenGL-Shader (Palettentextur).
void palette_rgb(int idx, uint8_t out[256][3]);

class PalFader {
 public:
  static constexpr int kCount = 8;  // 0 Seifenfilm, 1 Eis und Feuer, 2 Polarlicht, 3 Neon, 4 Sonnenuntergang, 5 Perlmutt, 6 Marmor blau-gold, 7 Lava
  PalFader();
  ~PalFader();
  PalFader(const PalFader &) = delete;
  PalFader &operator=(const PalFader &) = delete;
  void set(int idx);
  void fade_to(int idx, float secs = 4.0f);
  void step(float dt);
  const uint8_t (*table() const)[3] { return cur_; }
  int index() const { return idx_; }
  bool ok() const { return mem_ != nullptr; }

 private:
  uint8_t *mem_ = nullptr;
  uint8_t (*a_)[3] = nullptr, (*b_)[3] = nullptr, (*cur_)[3] = nullptr;
  int idx_ = 0;
  float k_ = 1.0f, rate_ = 0;
};

// Gemeinsame Basis: Feld 0..255 (zyklisch) je Zelle, Palette, Zeit
class Field32 : public InputAnimation {
 public:
  static constexpr int N = 32, CELLS = 6 * N * N;
  Field32(const CubeLayout &layout, uint32_t seed);
  ~Field32() override;
  Field32(const Field32 &) = delete;
  Field32 &operator=(const Field32 &) = delete;
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  void reshuffle(uint32_t seed) override;
  const uint8_t *field() const { return val_; }

 protected:
  virtual void compute() = 0;                       // val_ fuellen (t_ ist die Zeit)
  virtual const int *palettes(int &n) const = 0;    // erlaubte Paletten
  // Position der Zellmitte (cu, cv) der Flaeche fc
  void cell_pos(int fc, int cu, int cv, float p[3]) const {
    const FaceVec &g = fv_[fc];
    float a = 2.0f * cu + 0.5f, b = 2.0f * cv + 0.5f;
    for (int k = 0; k < 3; k++) p[k] = g.p0[k] + g.ru[k] * a + g.rv[k] * b;
  }
  PanelMap pm_[6];
  FaceVec fv_[6];
  uint8_t *val_ = nullptr;
  PalFader pal_;
  double t_ = 0;
  float pal_timer_ = 40.0f;
  bool inited_ = false;
  void pick_palette(bool fade);
};

class Soap : public Field32 {
 public:
  explicit Soap(const CubeLayout &l, uint32_t seed = 1) : Field32(l, seed) {}
  const char *name() const override { return "Seifenblase"; }
 protected:
  void compute() override;
  const int *palettes(int &n) const override { static const int p[] = {0, 3, 5, 4}; n = 4; return p; }
};

class Marble : public Field32 {
 public:
  explicit Marble(const CubeLayout &l, uint32_t seed = 1) : Field32(l, seed) {}
  const char *name() const override { return "Marmor"; }
 protected:
  void compute() override;
  const int *palettes(int &n) const override { static const int p[] = {6, 7, 1, 2, 4}; n = 5; return p; }
};

class Kaleido : public Field32 {
 public:
  explicit Kaleido(const CubeLayout &l, uint32_t seed = 1) : Field32(l, seed) {}
  const char *name() const override { return "Kaleidoskop"; }
 protected:
  void compute() override;
  const int *palettes(int &n) const override { static const int p[] = {0, 1, 2, 3, 4, 5, 6, 7}; n = 8; return p; }
};

class Moire : public Field32 {
 public:
  explicit Moire(const CubeLayout &l, uint32_t seed = 1) : Field32(l, seed) {}
  const char *name() const override { return "Moire"; }
 protected:
  void compute() override;
  const int *palettes(int &n) const override { static const int p[] = {3, 1, 0, 2, 7}; n = 5; return p; }
};

// Stehende Wellen. Eine Schwingungsform ist die Summe dreier Produkte cos(a pi x) cos(b pi y) cos(c pi z), zyklisch vertauscht
// (dreizaehlige Symmetrie um die Raumdiagonale). Zwei Formen werden fliessend ineinander ueberblendet, alle ca. 10 s kommt eine neue.
class Chladni : public InputAnimation {
 public:
  explicit Chladni(const CubeLayout &layout, uint32_t seed = 1);
  ~Chladni() override;
  Chladni(const Chladni &) = delete;
  Chladni &operator=(const Chladni &) = delete;
  const char *name() const override { return "Chladni"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  void reshuffle(uint32_t seed) override;
  int mode_a(int i) const { return ma_[i]; }
  float blend() const { return s_; }
  // Wert der Schwingung (Summe der Formen) an einem Pixel, zum Testen
  float value(int fc, int u, int v) const;

 private:
  void make_tables(int which);  // Tabellen der Form which (0 = A, 1 = B) aus ma_/mb_
  void new_mode(int *m);
  static constexpr int kTab = 6 * 2 * 3 * 2 * 64;
  PanelMap pm_[6];
  FaceVec fv_[6];
  float *tab_ = nullptr;  // [Flaeche][Form][k][u oder v][64]
  int ma_[3] = {1, 2, 3}, mb_[3] = {2, 3, 1};
  float s_ = 0, hold_ = 0, t_ = 0;
  PalFader pal_;
  float lut_[64];  // Linienprofil
};

}  // namespace cube
