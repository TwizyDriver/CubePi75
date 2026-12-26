// Bewegungseffekte fuer eigene Bilder und Logos (Animation "bild"). Reines C++17, ohne Hardware.
// Die Bildanzeige (bild.cpp) zeichnet das Bild wie bisher in einen Zellspeicher (24576 Zellen a 3 Bytes, Index face<<12 | v<<6 | u);
// BildMotion verwandelt diesen Speicher Bild fuer Bild in das bewegte Bild. Das geht fuer alle Anzeige-Modi und Farbeffekte gleich.
//   Dauerhaft:  Drehen    das ganze Bild kreist um die senkrechte Raumdiagonale
//               Wippen    pendelt hin und her
//               Wellen    Wasserwellen laufen von unten nach oben durchs Bild
//               Pulsieren Herzschlag (hell/dunkel)
//               Glanz     ein heller Lichtstreifen wandert ueber das Bild
//   Ablauf:     Staub     steht, zerfaellt zu Staub, der aufsteigt, setzt sich wieder zusammen
//               Explosion zerplatzt von einem Punkt aus, die Teile fliegen zurueck
//               Wirbel    verdrillt sich und verschwindet im Strudel, kommt zurueck
//               Glitch    digitale Stoerungen (Zeilenversatz, Farbsaeume), loest sich auf und kommt zurueck
//   Zufall:     wechselt zwischen allen neun
// Jede Szene beginnt und endet mit dem unveraenderten Bild, ein Wechsel ist also ohne Sprung.
#pragma once
#include <cstdint>

namespace cube {
namespace bild {

enum Mv { kMvNone = 0, kMvSpin, kMvSway, kMvDust, kMvExplode, kMvSwirl, kMvGlitch, kMvWave, kMvPulse, kMvShine, kMvRandom, kMvCount };

// Deutscher Name des Effekts ("Drehen", "Staub", ...)
const char *mv_name(int mv);

class BildMotion {
 public:
  static constexpr int kCells = 6 * 64 * 64;
  BildMotion();
  // Effekt waehlen (Mv) und die Zeit neu starten; seed bestimmt die Reihenfolge bei "Zufall"
  void set(int mv, uint32_t seed = 1);
  int selected() const { return mv_; }
  int scene() const { return scene_; }          // gerade laufender Effekt (bei Zufall der gewuerfelte), 0 = keiner
  void step(float dt);                           // Zeit weiterschalten (Sekunden)
  // Quelle (kCells * 3 Bytes) in Ziel verwandeln; ohne Effekt wird nur kopiert. src und dst duerfen sich nicht ueberlappen.
  void apply(const uint8_t *src, uint8_t *dst);
  // Fortschritt des Ablaufs: 0 = Bild unveraendert, 1 = ganz aufgeloest (nur Staub, Explosion, Wirbel, Glitch; sonst 0)
  float progress() const;
  float scene_time() const { return t_; }
  // Uebergang fuer fremde Anzeigen (Uhr): Effekt mv (Staub, Explosion, Wirbel, Glitch) bei Fortschritt p (0 = Bild unveraendert, 1 = ganz aufgeloest);
  // t = Zeit (Sekunden, fuer die Streuung des Glitch), cyc = Durchlaufnummer (bestimmt z. B. den Mittelpunkt der Explosion). Ruehrt den laufenden Effekt nicht an.
  void transition(int mv, float p, float t, uint32_t cyc, const uint8_t *src, uint8_t *dst);
  float scene_length() const;                    // Dauer der Szene in Sekunden (bei einem festen Effekt die eines Durchlaufs)

 private:
  void next_scene();
  void warp(const uint8_t *src, uint8_t *dst, const float *cs, const float *sn, const float *gain, int chmask, bool clear);
  void shade(const uint8_t *src, uint8_t *dst, float gain, float shine);
  void particles(const uint8_t *src, uint8_t *dst, bool explode, float p);
  float envelope() const;
  int mv_ = 0, scene_ = 0, last_scene_ = 0;
  float t_ = 0, forced_p_ = -1.0f;
  uint32_t rng_ = 1, cycle_ = 0;
};

}  // namespace bild
}  // namespace cube
