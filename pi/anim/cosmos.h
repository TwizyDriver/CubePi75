// Weltraum-Animationen fuer den Wuerfel (jede Zelle der Haut wird berechnet; Basisklasse SkinShow aus eyecatch.h). Reines C++17, ohne Hardware.
//   Supernova       (supernova)       ein Stern pulsiert immer schneller, kollabiert, blitzt weiss auf; eine Druckwelle laeuft ueber alle Flaechen, dahinter bleibt
//                                      ein bunter Nebel und ein Pulsar; Schuetteln zuendet den Stern vorzeitig
//   Planet          (planet)          Gasriese mit Baendern und Ringen, Eisriese, Jupiter mit rotem Fleck; wandert langsam um den Wuerfel, ein Mond kreist
//   Sternschnuppen  (sternschnuppen)  Sternschnuppen und gelegentlich ein grosser Komet mit zwei Schweifen ziehen ueber die Haut; Schuetteln = Meteorschauer
#pragma once
#include <cstdint>
#include <vector>

#include "eyecatch.h"

namespace cube {

class Supernova : public SkinShow {
 public:
  explicit Supernova(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Supernova"; }
  static constexpr float kStar = 7.0f;      // Dauer der Sternphase (s)
  static constexpr float kBoom = 7.4f;      // Zeitpunkt der Explosion im Zyklus
  static constexpr float kCycle = 36.0f;    // Dauer eines Zyklus
  float cyc_ = 0;                           // Zeit im Zyklus
  float S_[3] = {1, 0, 0};                  // Richtung des Sterns
  float shock_radius() const;               // Winkelradius der Druckwelle (0 vor der Explosion)
  bool exploded() const { return cyc_ >= kBoom; }
  int cycles_ = 0;

 protected:
  void tick(float dt) override;
  void draw() override;

 private:
  void new_star();
  std::vector<uint8_t> star_;
  std::vector<float> neb_, hue_;
};

class Planet : public SkinShow {
 public:
  explicit Planet(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Planet"; }
  static constexpr float kRadius = 0.62f;  // Winkelradius der Planetenscheibe
  float center_[3] = {1, 0, 0};
  int variant_ = 0;  // 0 Gasriese mit Ringen, 1 Jupiter (roter Fleck), 2 Eisriese mit duennen Ringen
  float grow_ = 1.0f;

 protected:
  void tick(float dt) override;
  void draw() override;

 private:
  std::vector<uint8_t> star_;
  float azim_ = 0, spin_ = 0, moon_ = 0;
};

class Meteors : public SkinShow {
 public:
  explicit Meteors(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Sternschnuppen"; }
  struct Comet {
    float p[3], v[3];       // Kopf und Bewegungsrichtung (Einheitsvektoren, senkrecht)
    float speed, tail, age, life, travelled, maxdist;
    bool big;
    float hue;  // 0 weiss/gelb, 1 blau-gruen
    std::vector<float> hist;  // letzte Kopfpositionen (3 Werte je Stueck), neueste zuletzt
  };
  std::vector<Comet> comets_;
  int spawned_ = 0, spawned_big_ = 0;
  int count() const { return (int)comets_.size(); }

 protected:
  void tick(float dt) override;
  void draw() override;

 private:
  void spawn(bool big);
  void plotc(const float d[3], float r, float g, float b);
  std::vector<uint8_t> star_;
  std::vector<uint8_t> trail_;
  float spawn_acc_ = 0, big_wait_ = 12.0f;
  uint32_t last_beat_ = 0;
  bool beat_init_ = false;
};

}  // namespace cube
