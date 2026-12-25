// Feuer und Feuerwerk fuer den Wuerfel (steht auf einer Ecke). Reines C++17, ohne Hardware.
//
// Feuer:     Flammen brennen an der untersten Ecke und steigen ueber die Kanten nach oben (Zellautomat, "Doom-Feuer" auf der Wuerfelhaut).
// Feuerwerk: Raketen steigen im Innern auf und platzen; die Funken werden vom Mittelpunkt aus auf die Wuerfelhaut projiziert,
//            ein Funkenball laeuft also ohne Naht ueber die Kanten.
#pragma once
#include <cstdint>

#include "anim.h"

namespace cube {

// Lage einer Flaeche im Bildspeicher: Byte-Index des Pixels fuer kanonische Koordinaten (u,v) = base + u*du + v*dv
struct PanelMap {
  int base = 0, du = 0, dv = 0;
};
// out[Flaechen-ID 0..5]; die Flaechen-ID gehoert zur Geometrie (0..2 oben, 3..5 unten), das Panel kommt aus layout.upper/lower
void make_panel_maps(const CubeLayout &layout, PanelMap out[6]);

class Fire : public Animation {
 public:
  explicit Fire(const CubeLayout &layout, uint32_t seed = 1);
  ~Fire();
  Fire(const Fire &) = delete;
  Fire &operator=(const Fire &) = delete;
  const char *name() const override { return "Feuer"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  static constexpr int CELLS = 6 * FACE * FACE;
  // Zuendzone: untere Flaechen (3..5), Zellen mit u+v >= kBase (die unterste Ecke ist u+v = 126)
  static constexpr int kBase = 112;
  // Mittlere Abkuehlung je Schritt (von 255): klein = hohe Flammen. Laeuft mit Boeen zwischen kCoolMin und kCoolMax.
  static constexpr float kCoolMin = 2.3f, kCoolMax = 6.6f;
  static constexpr uint32_t kStepMs = 33;  // Simulationsschritt (30 Hz)

  void step();  // ein Simulationsschritt
  uint8_t *heat_ = nullptr;  // CELLS Werte 0..255, Index face<<12 | v<<6 | u (kanonische Koordinaten, Fall nach +u/+v)
  // Quellzellen fuer Kantenzellen (u==63 oder v==63): die drei Nachbarn "darunter" (gerade, links, rechts)
  struct EdgeCell {
    uint16_t idx;
    uint16_t src[3];
  };
  static constexpr int kEdgeCells = 6 * (2 * FACE - 1);
  EdgeCell edge_[kEdgeCells];
  float cool_now() const;  // aktuelle mittlere Abkuehlung (Boeen)
  static constexpr int kIgniteCells = 3 * ((127 - kBase) * (128 - kBase) / 2);
  uint16_t ignite_[kIgniteCells];
  int n_ignite_ = 0;

 private:
  uint32_t rbits();
  PanelMap pm_[6];
  CubeGeom geom_;
  uint32_t rng_;
  uint32_t t_ms_ = 0, acc_ms_ = 0;
  uint8_t edge_new_[kEdgeCells];
};

class Fireworks : public Animation {
 public:
  explicit Fireworks(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Feuerwerk"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  // Raumpunkt q (Wuerfelkoordinaten, Kantenlaenge 2, Mittelpunkt 0) vom Mittelpunkt aus auf die Haut projizieren.
  // false, wenn q im Mittelpunkt liegt.
  bool project(const float q[3], int &face, int &u, int &v) const;

  static constexpr int kShots = 5;      // gleichzeitige Raketen/Feuerwerke
  static constexpr int kMaxSparks = 128;
  static constexpr int kTrail = 5;      // Schweifpunkte je Funke
  enum Type : uint8_t { Peony = 0, Ring = 1, Willow = 2, Double = 3 };
  enum State : uint8_t { Idle = 0, Rocket = 1, Burst = 2 };
  struct Shot {
    State state = Idle;
    Type type = Peony;
    float wait = 0, age = 0, dur = 0;
    float hx = 1, hy = 0, rho = 0.5f;  // Abstand und Richtung des Aufstiegs (horizontal, Einheitsvektor hx,hy)
    float z0 = -1.2f, z1 = 0.3f;       // Starthoehe und Hoehe des Platzens (laengs der Raumdiagonale)
    float speed = 1, drag = 2, grav = 0.4f, life = 2;
    int n = 0;
    Rgb c1 = {255, 255, 255}, c2 = {255, 255, 255};
    float dir[kMaxSparks][3];  // Richtung (x,y,z) je Funke, Einheitsvektor
    float sp[kMaxSparks];      // Geschwindigkeitsfaktor je Funke
  };
  Shot shots_[kShots];
  // Position (Wuerfelkoordinaten) eines Punktes mit Koordinaten (x,y,z) in der Welt: z = laengs der Raumdiagonale nach oben
  static void world_to_cube(float x, float y, float z, float out[3]);

 private:
  void start_rocket(Shot &s);
  void start_burst(Shot &s);
  float rnd();  // 0..1
  uint32_t rbits();
  void add_px(Frame &f, int face, int u, int v, int r, int g, int b) const;
  CubeLayout lay_;
  CubeGeom geom_;
  PanelMap pm_[6];
  uint32_t rng_;
  uint32_t t_ms_ = 0;
};

}  // namespace cube
