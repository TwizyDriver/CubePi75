// Pac-Man wie im Original, auf EINER Flaeche des Wuerfels. Reines C++17, ohne Hardware.
//
// Spielfeld: ein verkleinertes Labyrinth im Stil des Originals (19 x 21 Kacheln, links/rechts gespiegelt) mit Waenden, Geisterhaus mit Tuer,
// Tunnel an den Seiten, Punkten, vier Kraftpillen, Fruechten und vier Geistern mit ihrer eigenen Jagdweise (Blinky jagt, Pinky lauert
// vier Kacheln voraus, Inky zielt ueber Blinky, Clyde zieht sich in Naehe zurueck), dazu Verfolgen/Zerstreuen im Wechsel, Fluchtmodus nach
// der Kraftpille, Augen auf dem Heimweg, drei Leben und steigende Level. Eine Kachel ist 3 Pixel gross, das Feld 57 x 63 Pixel: es liegt an den Panelachsen
// ausgerichtet (von aussen um 45 Grad gedreht) und fuellt das ganze 64 x 64 Panel. Punkte, Leben und Stufe stehen gross auf der Nachbarflaeche (Spiel auf 0, 2 oder 4, Anzeige
// auf 1, 3 oder 5). Die uebrigen Flaechen bleiben dunkel.
//
// Steuerung mit dem Controller: Steuerkreuz oder Stick (vier Richtungen). Eine Abbiegewunsch wird kurz gemerkt und an der naechsten Kreuzung
// ausgefuehrt, Umkehren geht jederzeit. L/R verlegen das Spiel auf die naechste/vorige Spielflaeche (0, 2, 4). Ohne Controller spielt ein Autopilot.
#pragma once
#include <cstdint>

#include "clockviz.h"
#include "walk.h"

namespace cube {

class Pacman : public InputAnimation {
 public:
  explicit Pacman(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Pac-Man"; }
  const char *status() const override { return status_; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  static constexpr int kW = 19, kH = 21;
  static constexpr float kTile = 3.0f;             // Kachelgroesse in Pixeln (Feld 57 x 63: fuellt das 64 x 64 Panel, Spiel um 45 Grad gedreht)
  static constexpr int kGhosts = 4;
  enum State { Ready, Play, Dying, GameOver, Won };
  enum Mode { House, Leaving, Roam, Eyes };
  // Lage in Kacheleinheiten (Mitte der Kachel (i, j) ist i + 0.5, j + 0.5); dir 0 rechts, 1 unten, 2 links, 3 oben, -1 steht
  struct Ent { float x = 0, y = 0; int dir = -1; int dtx = -1, dty = -1; };   // dtx/dty: Kachel der letzten Entscheidung
  struct Ghost { Ent e; int mode = House; bool scared = false; float wait = 0; float eaten_t = 0; int eaten_pts = 0; };

  // Das Labyrinth (Zeichen: # Wand, . Punkt, o Kraftpille, - Tuer, Leerzeichen leer, P Start von Pac-Man)
  static const char *const kMaze[kH];
  static bool wall(int x, int y);                  // Wand (auch die Tuer ist keine Wand, siehe door)
  static bool door(int x, int y) { return y >= 0 && y < kH && x >= 0 && x < kW && kMaze[y][x] == '-'; }

  int face() const { return face_; }
  int level() const { return level_; }
  int score() const { return score_; }
  int lives() const { return lives_; }
  int dots_left() const { return dots_left_; }
  State state() const { return state_; }

  // Zustand (oeffentlich, damit Tests ihn lesen und setzen koennen)
  uint8_t dot_[kH][kW];                            // 0 nichts, 1 Punkt, 2 Kraftpille
  Ent pac_;
  Ghost ghost_[kGhosts];
  State state_ = Ready;
  int dots_left_ = 0, dots_total_ = 0, dots_eaten_ = 0;
  int score_ = 0, lives_ = 3, level_ = 1, face_ = 0, games_ = 0, ghosts_eaten_ = 0, deaths_ = 0;
  float fright_t_ = 0, state_t_ = 0, freeze_t_ = 0, t_ = 0;
  bool fruit_on_ = false;

  void reset_positions();                          // Pac-Man und Geister auf die Startplaetze
  void new_level();                                // alle Punkte neu, naechstes Level
  void new_game();
  void eat_power();                                // Kraftpille: Geister fliehen (auch fuer Tests)

 private:
  struct Dist { int16_t d[kH][kW]; };
  static void bfs(int sx, int sy, bool door_ok, Dist &out);
  static bool open_tile(int x, int y, bool door_ok);
  static void step_dir(int dir, int &x, int &y);
  template <class F> void move_ent(Ent &e, float dist, F decide);
  void tick(float dt);
  void pac_decide(Ent &e);
  int autopilot();
  void ghost_decide(int gi, Ent &e);
  void ghost_target(int gi, float &tx, float &ty) const;
  void ghost_move(int gi, float dt);
  void collisions();
  void eat_here();
  static void reverse(Ent &e);
  uint32_t rnd() { rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5; return rng_; }
  float speed_scale() const;
  float fright_len() const;

  PanelMap pm_[6];
  TextFrame ff_;
  Dist home_;                                      // Weg der Augen nach Hause (Mitte des Geisterhauses)
  int want_ = -1;                                  // gemerkter Richtungswunsch
  float want_t_ = 0;
  float mode_t_ = 0;                               // Zeit in der aktuellen Phase Zerstreuen/Verfolgen
  int phase_ = 0;
  bool chase_ = false;
  float release_t_ = 0;
  float fruit_t_ = 0;
  int ghost_combo_ = 0;
  bool extra_life_ = false;
  float mouth_ = 0;
  uint32_t rng_ = 1;
  float acc_ = 0;
  float idle_t_ = 0;
  char status_[48] = "";
};

}  // namespace cube
