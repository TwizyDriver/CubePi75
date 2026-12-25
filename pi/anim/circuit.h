// Leiterplatten-Animation fuer den Wuerfel (6 Flaechen a 64x64, steht auf einer Ecke). Reines C++17, ohne Hardware.
//
// Vorbild: leuchtende Leiterbahnen wie auf einer Platine. Jede Flaeche bekommt Pads und Chips (Keime). Um jeden Keim laufen
// Bahnen im Abstand von 4-6 Pixeln als Ringe mit 45-Grad-Ecken (Abstand in einer Achtecknorm), die in Buendeln von 2-4 Bahnen
// laufen und stueckweise fehlen. Wo zwei Gebiete aufeinandertreffen, entstehen die typischen Nahtlinien. Die Farbe kommt vom
// Winkel um die Diagonale (Regenbogen ueber den Wuerfel), Datenpulse laufen mit weissem Kopf an den Bahnen entlang.
//
// Ablauf: Aufbau (Bahnen wachsen von den Keimen nach aussen) -> Betrieb (Pulse, Farbdrift) -> Abbau (Bahnen ziehen sich zurueck)
// -> neue Platine. Das Muster einer Platine wird einmal berechnet (je Pixel 6 Byte im PSRAM), danach kostet ein Bild nur
// Tabellenzugriffe.
#pragma once
#include <cstdint>

#include "anim.h"
#include "effects.h"
#include "geom.h"
#include "skin.h"
#include "walk.h"

namespace cube {

class Circuit : public InputAnimation {
 public:
  explicit Circuit(const CubeLayout &layout, uint32_t seed = 1);
  ~Circuit();
  Circuit(const Circuit &) = delete;
  Circuit &operator=(const Circuit &) = delete;
  const char *name() const override { return "Schaltkreis"; }
  const char *status() const override;
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  void reshuffle(uint32_t seed) override;

  enum Phase { Gen = 0, Build, Run, Erase };

  // Fuer Tests
  Phase phase() const { return phase_; }
  int scenes() const { return scenes_; }
  int lit_pixels() const;      // Pixel mit Bahn, Pad oder Chip in der aktuellen Platine
  bool ok() const { return px_ != nullptr && az_.ok(); }

 private:
  static constexpr int kMaxSeeds = 9;
  static constexpr int kPulse = 512;  // Pulsprofil: eine Periode = 128 Pixel, 1 Eintrag = 1/4 Pixel

  struct Seed {
    float x, y;       // Lage in Pixeln (darf ausserhalb der Flaeche liegen)
    float hx, hy;     // halbe Kantenlaenge des Kerns (0 = Pad)
    float k, c;       // Fasenmass: k = 1 Quadrat, 0 Raute; c = 1 / (1 + k)
    float off;        // Vorsprung beim Gebietswettbewerb
    float ph, pitch, w, r0;  // Phase, Bahnabstand, Bahnbreite, Radius der ersten Bahn
    float thr, chunk;        // Anteil vorhandener Bahnstuecke, Stuecklaenge
    int gs;                  // Bahnen je Buendel
    uint32_t salt;
    uint8_t body;     // Helligkeit des Kerns
    int8_t hue;       // Farbtonversatz
    uint8_t delay2;   // Aufbauverzoegerung in halben Pixeln
  };
  struct Px {
    uint8_t lvl;   // Helligkeit der Bahn 0..255 (0 = dunkel)
    uint8_t rr;    // Abstand zum Keim in halben Pixeln (fuer das Wachstum)
    uint8_t reg;   // Keim (Gebiet)
    uint8_t amp;   // Bits 0-3 Pulsstaerke, Bit 4 schnell, Bits 5-7 Farbton je Buendel
    uint16_t arc;  // Pulsphase (1/65536 Periode), Vorzeichen der Richtung schon eingerechnet
  };

  void restart();
  void new_scene();
  void gen_face(int f);
  void finish_scene();

  // Bahnen laufen ueber die Kanten: Jede Flaeche wertet neben den eigenen Keimen auch die der vier Nachbarflaechen aus
  // (die Nachbarflaeche wird dazu in die Ebene der Flaeche aufgeklappt, Entfernungen und Bahnmuster bleiben im Bezugssystem
  // des Keims). Ein Pixel verweist (reg) auf einen Eintrag dieser Liste.
  static constexpr int kMaxExt = 5 * kMaxSeeds;
  struct Ref {
    uint8_t face, seed;
  };
  const Seed &ext_seed(int f, int reg) const { return seeds_[ext_[f][reg].face][ext_[f][reg].seed]; }
  Ref ext_[6][kMaxExt];
  int next_[6] = {};
  CubeGeom geom_;
  PanelMap pm_[6];
  HuePalette hp_;
  AzimuthMap az_;
  Px *px_ = nullptr;  // 6 * 4096
  Seed seeds_[6][kMaxSeeds];
  int ns_[6] = {};
  uint8_t pulse_[kPulse];
  Phase phase_ = Gen;
  int gen_face_ = 0, scenes_ = 0;
  float reveal2_ = 0, rt_end_ = 0, vgrow_ = 30.0f;  // Aufbauradius in halben Pixeln
  float run_t_ = 0, run_len_ = 14.0f;
  float pulse_t_ = 0, hue_t_ = 0, hue_rate_ = 3.0f;
  bool erase_fast_ = false;
};

}  // namespace cube
