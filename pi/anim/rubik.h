// Neon-Zauberwuerfel fuer den Wuerfel (6 Flaechen a 64x64, steht auf einer Ecke). Reines C++17, ohne Hardware.
//
// Jede Flaeche zeigt 3 x 3 Steine als leuchtende Umrisse (Neonroehren) auf schwarzem Grund. Der Wuerfel wird mit Schichtdrehungen
// gemischt und danach durch Zurueckdrehen derselben Zuege wieder geloest (kein Loeser, nur die umgekehrte Zugfolge).
// Bei einer Drehung gleitet der Guertel der Schicht ueber die Kanten auf die Nachbarflaechen, die Deckflaeche dreht sich in der Ebene.
// Der Zustand ist ein echter 3x3x3-Wuerfel (27 Teilwuerfel mit Farben je Richtung), die Anzeige rechnet je Pixel nach.
#pragma once
#include <cstdint>

#include "anim.h"
#include "effects.h"
#include "skin.h"
#include "walk.h"

namespace cube {

class Rubik : public InputAnimation {
 public:
  explicit Rubik(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Zauberwuerfel"; }
  const char *status() const override;
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  void reshuffle(uint32_t seed) override;

  enum Phase { Hold = 0, Scramble, Pause, Solve };
  struct Move { int8_t axis, layer, dir; };  // axis 0..2 (x,y,z), layer -1/0/+1, dir +1 = Viertelumdrehung von Achse b nach c (b = axis+1, c = axis+2)
  static constexpr int kMaxMoves = 24;

  // Fuer Tests
  Phase phase() const { return phase_; }
  bool solved() const;
  int count_colour(int c) const;  // Zahl der Steine mit Farbe c (1..6), muss immer 9 sein
  bool centres_ok() const;        // die sechs Mittelsteine behalten ihre Farbe
  int moves_done() const { return moves_done_; }
  int scramble_len() const { return n_; }

 private:
  static int cidx(const int pos[3]) { return pos[0] + 3 * pos[1] + 9 * pos[2]; }
  void reset_solved();
  void apply(const Move &m);
  void begin_move(const Move &m);
  void finish_move();
  void start_scramble();
  void build_tables();
  void put(uint8_t *p, int colour, int line) const;

  struct FaceTab {
    int8_t n, sg, ka, kb;  // Normalenachse und Vorzeichen, Achsen von u und v
    float p0a, rua, p0b, rvb;  // Koordinate entlang ka bzw. kb: p0a + u*rua, p0b + v*rvb
    uint8_t iu[FACE], iv[FACE];  // Steinindex 0..2 je Spalte/Zeile
    uint8_t lu[FACE], lv[FACE];  // Umrissintensitaet (Tabelle line_) je Spalte/Zeile, Index = Abstand zum Steinrand in 1/8 Pixel
  };
  PanelMap pm_[6];
  FaceTab ft_[6];
  uint8_t line_[96];       // Linienprofil 0..255 ueber den Abstand zum Rand (1/8 Pixel)
  uint8_t pal_[7][3];      // 0 = schwarz, 1..6 = Neonfarben
  uint8_t perm_[6];        // Farbe je Flaechenrichtung im geloesten Zustand (1..6)
  uint8_t col_[27][6];     // Farbe je Teilwuerfel und Richtung (+x,-x,+y,-y,+z,-z), 0 = innen
  uint8_t ring_[12];       // Farben des Guertels der laufenden Drehung (vor dem Zug)
  Move seq_[kMaxMoves];
  Move cur_ = {0, 0, 1};
  Phase phase_ = Hold;
  int n_ = 0, i_ = 0, moves_done_ = 0;
  bool active_ = false;
  float prog_ = 0, timer_ = 0, hold_s_ = 3.0f, flash_ = 0;
};

}  // namespace cube
