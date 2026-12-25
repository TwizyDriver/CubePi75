// Fallender Sand ueber alle sechs Flaechen. Das Verhalten ist nach Adafruit_PixelDust (Phil Burgess, Adafruit Industries, BSD-Lizenz,
// Branch pb-multiplane) nachgebaut: 3600 Koerner in 6 Farben, Position im Pixel in 1/256-Schritten, Geschwindigkeit je Korn (max. 1 Pixel
// je Schritt), starker Abprall (Elastizitaet 180/256), an der Kante zwischen Flaechen wird die Geschwindigkeit mitgedreht.
// Eigene Umsetzung fuer diese Zellstruktur, kein kopierter Code. Schwerkraft: set_gravity (Sensor), sonst langsam "kippend".
#pragma once
#include <cstdint>
#include <vector>

#include "anim.h"

namespace cube {

class Sand : public Animation {
 public:
  // with_emblem = false: ohne das CubePi75-Logo (Hindernis, anim/emblem.h) in der Mitte der Flaechen; der Sand fuellt dann die Ecke bis zu einer waagerechten Hoehe wie Wasser.
  explicit Sand(const CubeLayout &layout, uint32_t seed = 1, int grains_per_color = 600, bool with_emblem = true);
  ~Sand();
  Sand(const Sand &) = delete;
  Sand &operator=(const Sand &) = delete;
  const char *name() const override { return "Sand"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  // Schwerkraft und Schuetteln vom IMU (oder der simulierten Bewegung): ab dem ersten Aufruf kippt der Sand nicht mehr von selbst.
  void set_inputs(const Inputs &in) override;

  // Externe Schwerkraft (Richtung "nach unten" in Wuerfelkoordinaten, beliebige Laenge > 0). Danach kippt der Sand
  // nicht mehr von selbst.
  void set_gravity(const float down[3]);
  // Wie set_gravity, aber die Laenge zaehlt (in g): 1 = normale Schwerkraft, > 1 = der Wuerfel wird beschleunigt / geschuettelt,
  // nahe 0 = freier Fall (Sand schwebt mit seiner Geschwindigkeit weiter). Richtung = "nach unten" im Wuerfelsystem.
  void set_acceleration(const float down_g[3]);
  // Mit Sensor laeuft die Endlosschleife (Koerner unten raus, oben rein) nur, wenn der Wuerfel einige Sekunden ruhig steht.
  bool recycle_active() const { return recycle_hz_ > 0 && (!external_ || still_ms_ > 3000); }
  bool external_gravity() const { return external_; }
  // Endlosschleife: Koerner ganz unten werden mit dieser Rate (Koerner/s) herausgenommen und oben wieder fallen gelassen.
  // 0 = aus (dann sammelt sich der Sand unten).
  void set_recycle(float per_second) { recycle_hz_ = per_second; }

  static constexpr int CELLS = 6 * FACE * FACE;
  static constexpr uint8_t kWall = 255;  // Zelle gehoert zum Emblem (Logo, Hindernis)
  static constexpr int kColors = 6;      // Farben der Koerner: rot, gelb, gruen, cyan, blau, magenta
  uint8_t cell_[CELLS];  // 0 = leer, 1..kColors = Korn (Farbe), kWall = Emblem
  uint8_t prev_[CELLS];  // Zustand vor dem letzten Schritt (fuer den schwachen Schweif)
  // Emblem-Koordinaten (rechts, unten; Pixel des 32x32-Bitmaps) einer Zelle: aufrecht in Weltrichtung, von aussen gesehen
  static void emblem_coords(int u, int v, float *ex, float *ey);
  bool has_grain(int i) const { return cell_[i] != 0 && cell_[i] != kWall; }
  float g_[3];           // aktuelle Schwerkraft (Einheitsvektor, "nach unten")
  void step();           // ein Simulationsschritt (16 ms)
  // Tiefe einer Zelle in Richtung der Schwerkraft (groesser = tiefer), Wuerfel mit Kantenlaenge 2
  float depth(int idx) const;
  int neighbor(int idx, int du, int dv) const;  // Nachbarzelle (auch ueber Kanten) oder -1
  int grains() const;
  float kinetic() const;  // mittlere Geschwindigkeit (Zellen/Schritt) aller Koerner, zum Testen

 private:
  void prepare();
  uint32_t rbits();  // naechste 32 Zufallsbits
  float rnd();
  void place(int idx, uint8_t col, float fu, float fv, float vu, float vv);
  void move_grain(int from, int to, float fu, float fv, float vu, float vv);
  CubeGeom geom_;
  CubeLayout lay_;
  uint32_t rng_;
  uint32_t t_ms_ = 0, acc_ = 0, step_no_ = 0;
  bool external_ = false;
  float recycle_hz_ = 60.0f, recycle_acc_ = 0.0f;
  void recycle();
  std::vector<uint16_t> mis_, hol_;  // Koerner oberhalb / freie Felder unterhalb der Fuellhoehe (alle 8 Schritte neu)
  int level_cd_ = 0;
  void settle();                // ruhende Koerner rutschen in das tiefste freie Nachbarfeld (waagerechte Fuellhoehe statt Streifen an den Kanten)
  void release_from_ceiling();  // Koerner an "Decken"-Flaechen fallen durch das Innere auf den Boden
  float gmag_ = 1.0f;           // Staerke der Beschleunigung in g
  float shake_ = 0.0f;          // Schuettelstaerke 0..1 (aus set_inputs)
  float g_prev_[3] = {0, 0, 0};
  float g_prev_mag_ = 1.0f;
  uint32_t still_ms_ = 0;
  bool moved_now_ = false;
  float gn_[6], gr_[6], gd_[6];     // Schwerkraft in Flaechenkoordinaten
  uint16_t edge_[6][4][FACE];       // Zelle jenseits jeder Kante (Zellindex), je Flaeche/Kante/Position
  uint32_t moved_[CELLS / 32];
  // Zustand je Zelle (nur fuer Koerner relevant): Lage im Pixel (0..255/256) und Geschwindigkeit (Pixel je Schritt, +-1 als +-127)
  uint8_t *fu_ = nullptr, *fv_ = nullptr;
  int8_t *vu_ = nullptr, *vv_ = nullptr;
  uint8_t *block_ = nullptr;
};

}  // namespace cube
