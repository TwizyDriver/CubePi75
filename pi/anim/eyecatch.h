// Eyecatcher fuer den Wuerfel (alle drei zeichnen jede Zelle der Haut selbst). Reines C++17, ohne Hardware.
//   Plasmakugel    (plasmakugel)    Blitze zucken von der obersten Ecke ueber die Haut nach unten, verzweigen sich und leuchten violett/weiss nach;
//                                    Schuetteln und Ton (Beat, Lautstaerke) loesen mehr und staerkere Blitze aus
//   Schwarzes Loch (schwarzesloch)  Schwarzes Loch mit leuchtender Akkretionsscheibe, Photonenring, Lichtkruemmung (Sterne werden verzerrt) und Sternenhimmel;
//                                    wandert langsam um den Wuerfel, die Scheibe folgt der Schwerkraft ("waagerecht")
//   Polarlicht     (aurora)         wellige gruene Lichtvorhaenge mit senkrechten Strahlen schweben um den Wuerfel (oben = Schwerkraft), Sterne dahinter;
//                                    Schuetteln = Sonnensturm (heller, schneller, rot/violette Ausbrueche)
//   Auge           (auge)           ein riesiges Auge auf der obersten Ecke (ueber den drei oberen Flaechen): blinzelt, schaut sich um, folgt dem Kippen,
//                                    die Pupille weitet sich beim Schuetteln
#pragma once
#include <cstdint>
#include <vector>

#include "holo.h"

namespace cube {

class SkinShow : public InputAnimation {
 public:
  explicit SkinShow(const CubeLayout &layout, uint32_t seed);
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  std::vector<uint8_t> rgb_;  // Farbe je Zelle (3 Byte), Ergebnis von draw()
  int lit() const;            // Zellen, die nicht schwarz sind

 protected:
  virtual void tick(float dt) { (void)dt; }
  virtual void draw() = 0;
  SkinGeo skin_;
  PanelMap pm_[6];
  float e1_[3] = {1, 0, 0}, e2_[3] = {0, 0, 1};
  float t_ = 0;

 private:
  int helper_ = 0;
};

class PlasmaBall : public SkinShow {
 public:
  explicit PlasmaBall(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Plasmakugel"; }
  struct Bolt { float a[3], b[3]; float age, life, strength; uint32_t seed; };
  std::vector<Bolt> bolts_;
  int bolt_count() const { return (int)bolts_.size(); }
  // Dauerhafte Entladungsfaeden wie bei der Retro-Plasmakugel: wandern langsam, wabern, enden an einem leuchtenden Punkt
  // Entladungen wie bei der Retro-Plasmakugel: Ausgangspunkt ist die Wuerfelmitte. Von innen gesehen kommt je ein Stamm an einer Stelle der Haut an (Wurzel)
  // und teilt sich dort in Aeste, die sich langsam tanzend zur Flaeche verteilen und in einem leuchtenden Fleck enden.
  struct Fil { float base[3], dir[3]; float az0, vaz, amp; float lph[5], lf[5]; float ph[5][3]; float fr[3]; };
  std::vector<Fil> fil_;
  int fil_count() const { return (int)fil_.size(); }
  int glow_cells() const;  // Zellen mit Nachleuchten

 protected:
  void tick(float dt) override;
  void draw() override;

 private:
  void spawn(float strength);
  void draw_bolt(const Bolt &b);
  void draw_fil(const Fil &f);
  float flash_ = 0, rot_ = 0;
  void plot(const float d[3], int v);
  std::vector<uint8_t> glow_;
  uint8_t pal_[256][3];
  float spawn_acc_ = 0;
  uint32_t last_beat_ = 0;
  bool beat_init_ = false;
};

class BlackHole : public SkinShow {
 public:
  explicit BlackHole(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Schwarzes Loch"; }
  float center_[3] = {1, 0, 0};  // Richtung des Schwarzen Lochs (aktuell)
  static constexpr float kShadow = 0.30f;  // Radius des Schattens (Bogenmass)

 protected:
  void tick(float dt) override;
  void draw() override;

 private:
  std::vector<uint8_t> star_;  // Sternenhimmel: Farbe je Zelle (3 Byte), 0 = kein Stern
  float azim_ = 0;
};

class Aurora : public SkinShow {
 public:
  explicit Aurora(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Polarlicht"; }
  float storm_ = 0;  // 0 ruhig .. 1 Sonnensturm (folgt dem Schuetteln traege)

 protected:
  void tick(float dt) override;
  void draw() override;

 private:
  std::vector<uint8_t> star_;
  float ph_ = 0;  // Animationsphase (laeuft bei Sturm schneller)
  float pulse_ = 0;
  float bass_ = 0, mid_ = 0, treb_ = 0, flash_ = 0;  // Musik: geglaettete Baender, Schlag-Aufblitzen
  uint32_t last_beat_ = 0;
  bool beat_init_ = false;
};

class Eye : public SkinShow {
 public:
  explicit Eye(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Auge"; }
  void reshuffle(uint32_t seed) override { iris_ = (int)(seed % 4); }
  float gaze_[2] = {0, 0};  // Blickrichtung (Bogenmass, Achsen e1/e2 am Auge)
  float lid_ = 1.0f;        // Lidoeffnung 0..1
  float pupil_ = 0.2f;      // Pupillenradius (Bogenmass)
  int iris_ = 0;            // Irisfarbe: 0 blau, 1 gruen, 2 braun, 3 grau-gruen

 protected:
  void tick(float dt) override;
  void draw() override;

 private:
  float target_[2] = {0, 0};
  float sacc_wait_ = 1.0f, blink_wait_ = 3.0f, blink_phase_ = -1.0f;
  float up_slow_[3] = {0.57735027f, 0.57735027f, 0.57735027f};
  bool slow_init_ = false;
};

}  // namespace cube
