// Hologramm-Animationen: leuchtende Linien in Cyan, die ueber die Haut des Wuerfels laufen und wie Objekte im Innern wirken. Reines C++17, ohne Hardware.
//
// Der Wuerfel ist ein Oberflaechendisplay, deshalb ist das keine echte Tiefe: Ein Punkt im Raum wird vom Wuerfelmittelpunkt aus auf die Haut projiziert
// (wie beim Tesserakt), von aussen sieht man ein Linienbild, das ueber die Flaechen und Kanten wandert. Gemeinsam sind Scanlines, ein heller Balken,
// der durchlaeuft, gelegentliches Flackern, kurze Stoerungen (ein Streifen verrutscht) und ein leichter Farbsaum (rot/blau gegeneinander versetzt).
// Die "Hoehe" im Raum folgt der Schwerkraft (Lagesensor): Die Erde dreht sich um die Hoehenachse, der Boden liegt unten.
//   Hologramm Erde   (hologramm)   Erdkugel mit Laengen-/Breitenkreisen und Kontinenten, dreht sich
//   Holoformen       (holoformen)  Pyramide, Ikosaeder und DNA-Doppelhelix schweben, drehen sich und wechseln alle 10 s (zwei Kopien auf gegenueberliegenden Seiten)
//   Gitterboden      (holoraster)  perspektivischer Boden mit Gitter und laufenden Datenpaketen, darueber fallende Datenstroeme
#pragma once
#include <cstdint>
#include <vector>

#include "draw.h"
#include "walk.h"

namespace cube {

// Einheitsrichtung (vom Wuerfelmittelpunkt) jeder Hautzelle, einmal berechnet
struct HoloDirs {
  std::vector<float> d;  // 3 Werte je Zelle
  HoloDirs();
};
const HoloDirs &holo_dirs();

// Waagerechte Achsen e1, e2 zu einer Richtung "oben" (up, Laenge 1), mit Hysterese: Die Hilfsachse wird nur gewechselt, wenn sie fast parallel
// zu up liegt. Sonst springt die Achsenwahl in der Ruhelage (alle drei Komponenten fast gleich) bei Sensorrauschen hin und her.
void stable_basis(const float up[3], int &helper, float e1[3], float e2[3]);

class HoloBase : public InputAnimation {
 public:
  explicit HoloBase(const CubeLayout &layout, uint32_t seed);
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  std::vector<uint8_t> inten_;  // Helligkeit je Zelle (Ergebnis von draw())
  int lit() const;              // Zellen mit Helligkeit > 0
  float flicker() const { return flick_; }
  bool glitching() const { return glitch_t_ > 0; }

 protected:
  virtual void tick(float dt) { (void)dt; }
  virtual void draw() = 0;  // fuellt inten_ (vorher auf 0 gesetzt)
  void basis();             // e1_, e2_: Achsen waagerecht zur Schwerkraft (up_ zeigt nach oben)
  // Richtung d (vom Mittelpunkt, beliebige Laenge) auf der Haut zeichnen; spread: Nachbarzellen schwach mitzeichnen (dickerer Strich)
  void plot(const float d[3], int v, bool spread = true);
  // Strecke zwischen zwei Raumpunkten (relativ zum Mittelpunkt), Helligkeit v0 -> v1, Schrittweite step (Raumeinheiten)
  void line3(const float a[3], const float b[3], int v0, int v1, float step = 0.03f);
  SkinGeo skin_;
  PanelMap pm_[6];
  float e1_[3] = {1, 0, 0}, e2_[3] = {0, 0, 1};
  float t_ = 0;

 private:
  int helper_ = 0;
  void fx(float dt);
  float flick_ = 1.0f, flick_t_ = 0, flick_wait_ = 2.0f;
  float glitch_t_ = 0, glitch_wait_ = 4.0f, glitch_h0_ = 0, glitch_w_ = 0.1f;
  int glitch_shift_ = 3;
};

class HoloEarth : public HoloBase {
 public:
  explicit HoloEarth(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Hologramm Erde"; }
  bool land_at(float lat_deg, float lon_deg) const;  // Land/Meer der Texturtabelle (Test)
  bool land_dir(const float d[3]) const;             // Land an dieser Richtung (Erdkoordinaten, Pol = +z) laut Wuerfelkarte (Test)
  float land_fraction() const;                       // Anteil Landzellen der Haut
  int edge_cells() const;                            // Zellen der Kuestenlinie
  float spin_ = 0;

 protected:
  void tick(float dt) override { spin_ += 0.30f * dt; }
  void draw() override;

 private:
  std::vector<uint8_t> land_, edge_;  // Wuerfelkarte der Erde (Pol = +z), je Zelle Landanteil / Kuestenzelle
};

class HoloShapes : public HoloBase {
 public:
  explicit HoloShapes(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Holoformen"; }
  const char *status() const override;
  static constexpr int kShapes = 3;
  static constexpr float kShapeTime = 10.0f;
  int shape() const { return shape_; }
  struct Seg { float a[3], b[3]; float w; };
  std::vector<Seg> segs_[kShapes];
  std::vector<float> dots_[kShapes];  // Eckpunkte (3 Werte), werden hell markiert

 protected:
  void tick(float dt) override;
  void draw() override;

 private:
  void add(int s, const float a[3], const float b[3], float w = 1.0f);
  void draw_copy(float phi, float spin, float fade);
  int shape_ = 0;
  float shape_t_ = 0;
};

class HoloGrid : public HoloBase {
 public:
  explicit HoloGrid(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Gitterboden"; }

 protected:
  void draw() override;
};

}  // namespace cube
