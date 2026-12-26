// Szenen fuer die Wuerfelhaut: Kantenlauf, Wuerfeln, Tageshimmel, Wetterszene. Reines C++17, ohne Hardware.
//   Kantenlauf   Funken laufen mit Leuchtspur ueber die zwoelf Kanten des Wuerfels und blitzen an den Ecken auf
//   Wuerfeln     jede Flaeche ist eine Wuerfelseite mit Augen; Schuetteln (oder alle ~15 s) laesst den Wuerfel rollen, die oberste Seite gilt
//   Tageshimmel  Himmel passend zur Uhrzeit: Sonne und Mond ziehen ueber den Wuerfel, Daemmerung, Sterne, Wolken; unter dem Horizont liegt dunkles Wasser
//   Wetterszene  wie Tageshimmel, aber mit dem echten Wetter: Wolken, Regen, Schnee, Gewitterblitze, Nebel
// Oben/unten kommt vom Lagesensor (Animation::set_inputs), die Uhrzeit und das Wetter aus Inputs.
#pragma once
#include <cstdint>
#include <vector>

#include "art.h"
#include "clockviz.h"
#include "skin.h"
#include "walk.h"

namespace cube {

// Richtung (Einheitsvektor vom Mittelpunkt) je Pixel: dir[(face*4096 + v*64 + u)*3], kanonische Koordinaten. Spart Wurzel und Division je Bild.
struct DirTable : std::vector<float> {
  DirTable();
  const float *face(int fc) const { return data() + (size_t)fc * 4096 * 3; }
};

// Leuchtpunkt auf der Haut: addiert einen weichen Fleck an der 3D-Position q (Wuerfelkoordinaten, Kantenlaenge 2) auf alle Flaechen,
// die ihm nahe liegen (an Kanten und Ecken sind es zwei oder drei). rgb in 0..255, gain skaliert, sigma in Pixeln.
class Splatter {
 public:
  explicit Splatter(const CubeLayout &layout);
  void add(Frame &f, const float q[3], float sigma, const float rgb[3], float gain) const;

 private:
  PanelMap pm_[6];
  FaceVec fv_[6];
};

// ------------------------------------------------------------------ Kantenlauf
class EdgeRun : public InputAnimation {
 public:
  explicit EdgeRun(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Kantenlauf"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  static constexpr int kRunners = 5, kTrail = 16;
  struct Runner {
    int a[3], b[3];            // Anfangs- und Endecke der Kante (je +-1)
    float s = 0;               // Fortschritt 0..1 auf der Kante
    float speed = 1;           // Kanten je Sekunde
    uint8_t hue = 0;
    float trail[kTrail][3];    // letzte Positionen, [0] = neueste
    float acc = 0;
  };
  Runner r_[kRunners];
  float flash_[8] = {};        // Aufblitzen der Ecken (Index aus den Vorzeichen)
  static int vertex_index(const int v[3]) { return (v[0] > 0 ? 1 : 0) | (v[1] > 0 ? 2 : 0) | (v[2] > 0 ? 4 : 0); }
  void position(const Runner &r, float q[3]) const;

 private:
  void next_edge(Runner &r);
  Splatter spl_;
  PanelMap pm_[6];
  float t_ = 0;
};

// ------------------------------------------------------------------ Wuerfeln
class DiceRoll : public InputAnimation {
 public:
  explicit DiceRoll(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Wuerfeln"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  const char *status() const override { return state_ == 1 ? "rollt" : "liegt"; }

  static constexpr float kRollS = 2.4f, kAutoS = 14.0f;
  void roll();                         // sofort neu wuerfeln
  int result() const { return result_; }     // Augenzahl der obersten Flaeche (nach dem Rollen), 0 waehrend des Rollens
  int state() const { return state_; }       // 0 liegt, 1 rollt
  int value(int face) const { return val_[face]; }
  int top_face() const;                // gewinnende (goldene) Flaeche des letzten Wurfs

 private:
  void settle();
  PanelMap pm_[6];
  TextFrame ff_;
  int val_[6] = {1, 2, 3, 6, 5, 4};
  int tumble_[6] = {1, 2, 3, 6, 5, 4};
  int state_ = 0, result_ = 0, top_ = 2;
  float state_t_ = 0, tumble_t_ = 0, auto_t_ = kAutoS, cool_ = 0, t_ = 0;
};

// ------------------------------------------------------------------ Himmel
class SkyScene : public InputAnimation {
 public:
  // use_weather = false: Tageshimmel (nur Uhrzeit, leichte Wolken); true: Wetterszene (echte Wetterlage aus Inputs::weather)
  SkyScene(const CubeLayout &layout, uint32_t seed, bool use_weather);
  const char *name() const override { return weather_ ? "Wetterszene" : "Tageshimmel"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  // Sonnenhoehe -1..1 zur Uhrzeit (Sonnenaufgang 6:00, Untergang 18:00)
  static float sun_height(float clock_s);
  // Himmelsfarben zur Sonnenhoehe: Zenit und Horizont (RGB 0..255)
  static void sky_colors(float h, float zen[3], float hor[3]);
  int scene() const { return scene_; }

  static constexpr int kDrops = 150, kFlakes = 110;
  struct Drop { float p[3], h[3]; int face; float life; float speed; };
  Drop drop_[kDrops];
  int n_drops_ = 0;
  float flash_ = 0, flash_timer_ = 5.0f;

 private:
  void respawn(Drop &d, bool anywhere);
  void basis();
  void compute_clouds();
  bool weather_;
  Splatter spl_;
  PanelMap pm_[6];
  FaceVec fv_[6];
  SkinGeo sk_;
  int scene_ = 0;
  float t_ = 0;
  float e1_[3] = {0.70710678f, -0.70710678f, 0}, e2_[3] = {0.40824829f, 0.40824829f, -0.81649658f};
  float cover_ = 0.3f;     // Wolkenanteil 0..1 (weich nachgefuehrt)
  float cover_target_ = 0.3f;
  float fog_ = 0;
  DirTable dir_;
  std::vector<float> cloud_;   // Wolkenfeld 0..1, 32 x 32 je Flaeche
  float cloud_t_ = 1.0f;
};

}  // namespace cube
