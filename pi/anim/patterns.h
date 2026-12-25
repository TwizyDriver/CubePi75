// Muster-Animationen fuer den Wuerfel: Jedes Muster ist eine Funktion der 3D-Position auf der Wuerfelhaut,
// laeuft also ohne Naht ueber alle Kanten und Ecken. Reines C++17, ohne Hardware.
//   Plasma    fliessende Farbwellen aus ebenen und kugelfoermigen Wellen
//   Tropfen   Wasserringe, die sich von zufaelligen Punkten aus ueber die Kanten ausbreiten
//   Lava      weiche Farbblasen (Metaballs), die durch den Wuerfel wandern und die Haut beruehren
//   Aurora    Polarlicht-Vorhaenge, die entlang der Raumdiagonale wehen
//   Gitter    ein drehendes, wanderndes Neon-Raster im Raum, die Haut schneidet es
// Kurzer Tastendruck schaltet das Muster weiter, nach dem letzten kommt die naechste Animation. Von selbst wechselt es alle 45 s.
#pragma once
#include <cstdint>

#include "anim.h"
#include "effects.h"

namespace cube {

class Patterns : public Animation {
 public:
  enum Kind { Plasma = 0, Drops, Lava, Aurora, Grid, KINDS };
  static constexpr float kAutoSecs = 45.0f;  // Dauer je Muster bei Selbstablauf
  static constexpr float kFadeSecs = 0.8f;   // Ein-/Ausblenden beim Wechsel

  explicit Patterns(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Muster"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  bool next_step() override;
  void reshuffle(uint32_t seed) override { set_kind((int)(seed % KINDS)); }
  const char *status() const override { return kind_name(kind_); }

  static const char *kind_name(int k);
  void set_kind(int k);
  int kind() const { return kind_; }
  float time() const { return (float)t_; }

  // --- fuer Tests ---
  struct FaceGeo {
    float p0[3], ru[3], rv[3];  // Position von Pixel (0,0), Schritt in u, Schritt in v (Wuerfelkoordinaten, Kantenlaenge 2)
  };
  const FaceGeo &geo(int f) const { return g_[f]; }

 private:
  struct Rgbf { float r, g, b; };
  struct Pal { uint8_t c[256][3]; };
  struct Drop { bool on = false; float pos[3] = {0, 0, 0}; float age = 0, life = 4.5f; uint8_t hue = 0; };
  struct Rad { float c; float tu[FACE], tv[FACE]; };

  void render_plasma(Frame &f);
  void render_drops(Frame &f);
  void render_lava(Frame &f);
  void render_aurora(Frame &f);
  void render_grid(Frame &f);
  void radial(int face, const float s[3], Rad &r) const;
  uint32_t rbits();
  float rnd();

  CubeLayout lay_;
  PanelMap pm_[6];
  FaceGeo g_[6];
  double t_ = 0;
  float kind_t_ = 0;
  int kind_ = 0;
  uint32_t rng_;
  float spawn_ = 0;
  Drop drops_[6];
  Pal pal_rainbow_, pal_lava_, pal_aurora_, pal_neon_;
  float sin_[1024];
  float gauss_[256];
};

}  // namespace cube
