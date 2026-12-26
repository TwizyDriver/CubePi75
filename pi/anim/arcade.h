// Spiele auf der Wuerfelhaut, ohne Controller selbstspielend. Reines C++17, ohne Hardware. Tetris: drei Spiele auf den Flaechen 0, 2 und 4 (jedes fuellt
// seine Flaeche), Level und Punkte stehen gross auf der Nachbarflaeche (1, 3, 5). Pong: jede der sechs Flaechen spielt ein eigenes Spiel,
// aufrecht von aussen lesbar (wie die Uhr, siehe TextFrame). Mit Controller (in_.pad_on) gehoert dem Spieler EINE Flaeche (L/R wechseln sie,
// sie ist gold markiert), die anderen fuenf spielen weiter selbst.
//   Tetris  10 x 16 Felder je Flaeche, ein Computerspieler waehlt Drehung und Spalte (mit gelegentlichen Fehlern, damit auch mal ein Spiel endet).
//           Spieler: links/rechts schieben, unten schneller fallen, Haupttaste (A/B) oder oben drehen, Zweittaste (X/Y) faellt sofort.
//   Pong    zwei Computerschlaeger, Ball wird bei jedem Treffer schneller, Stand bis 9. Spieler: rechter Schlaeger mit oben/unten.
#pragma once
#include <cstdint>

#include "clockviz.h"
#include "walk.h"

namespace cube {

class Tetris : public InputAnimation {
 public:
  explicit Tetris(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Tetris"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  static constexpr int kCols = 10, kRows = 20;   // klassisches Feld, Zelle 3,1 Pixel: 31 x 62 Pixel fuellen das 64 x 64 Panel (Spiel um 45 Grad gedreht)
  static constexpr float kCell = 3.1f;   // Zellgroesse in Pixeln; Level und Punkte stehen gross auf der Nachbarflaeche (Spiel auf 0/2/4, Anzeige auf 1/3/5)
  static constexpr float kTick = 0.06f, kFlashS = 0.35f, kOverS = 1.2f;
  struct Game {
    uint8_t b[kRows][kCols] = {};   // 0 leer, 1..7 Steinart + 1
    int type = 0, rot = 0, px = 0, py = 0;
    int tgt_rot = 0, tgt_px = 0;
    bool active = false;
    int bag[7] = {}, bag_i = 7;
    float tick = 0, state_t = 0;
    int state = 0;                  // 0 Spiel, 1 Zeilen blinken, 2 Spielende
    uint32_t full = 0;              // blinkende Zeilen (Bit je Zeile)
    int lines = 0, games = 0, pieces = 0;   // lines/games zaehlen ueber alle Spiele (Tests)
    int score = 0, game_lines = 0;          // Punkte und Zeilen des laufenden Spiels (beides bei neuem Spiel auf 0)
    uint32_t rng = 1;
  };
  Game g_[6];
  static int level(const Game &g) { return g.game_lines / 10 + 1; }   // alle 10 Zeilen ein Level, ab 1
  static int points_for(int lines, int level) { static const int t[5] = {0, 40, 100, 300, 1200}; return t[lines < 0 ? 0 : (lines > 4 ? 4 : lines)] * level; }
  int total_score() const { int n = 0; for (const Game &g : g_) n += g.score; return n; }
  int total_lines() const { int n = 0; for (const Game &g : g_) n += g.lines; return n; }
  int total_games() const { int n = 0; for (const Game &g : g_) n += g.games; return n; }

  int human_face() const { return human_; }   // die Flaeche des Spielers (nur mit Controller)

  static bool fits(const uint8_t b[kRows][kCols], int type, int rot, int px, int py);
  // Zellen der Steinart type in Drehung rot (x, y in 0..3)
  static const int8_t (*shape(int type, int rot))[2];

 private:
  void step(Game &g);
  void spawn(Game &g);
  void choose(Game &g);
  void lock(Game &g);
  void human_step(Game &g, float dt);   // Spielerflaeche: Eingaben und Schwerkraft statt Computerspieler
  uint32_t rb(Game &g) { g.rng ^= g.rng << 13; g.rng ^= g.rng >> 17; g.rng ^= g.rng << 5; return g.rng; }
  PanelMap pm_[6];
  TextFrame ff_;
  float t_ = 0, grav_ = 0, das_ = 0;
  int human_ = 0, das_dir_ = 0;
  bool hum_prev_ = false;
};

class Pong : public InputAnimation {
 public:
  explicit Pong(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Pong"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  static constexpr float kHalfW = 28.0f, kHalfH = 14.5f, kPadX = 25.0f, kPadHalf = 5.2f;
  struct Game {
    float bx = 0, by = 0, vx = 0, vy = 0;
    float pl = 0, pr = 0;           // Mitte der Schlaeger (Y)
    float skill_l = 0.7f, skill_r = 0.7f, off_l = 0, off_r = 0;
    int sl = 0, sr = 0;
    float serve_t = 0.8f;
    int serve_dir = 1;
    int hits = 0, points = 0;       // Zaehler fuer Tests
    uint32_t rng = 1;
  };
  Game g_[6];
  int total_points() const { int n = 0; for (const Game &g : g_) n += g.points; return n; }
  int total_hits() const { int n = 0; for (const Game &g : g_) n += g.hits; return n; }
  int human_face() const { return human_; }

 private:
  int human_ = 0;
  void step(Game &g, float dt, bool human);
  void serve(Game &g);
  uint32_t rb(Game &g) { g.rng ^= g.rng << 13; g.rng ^= g.rng >> 17; g.rng ^= g.rng << 5; return g.rng; }
  float rf(Game &g) { return (rb(g) & 0xFFFFFF) / 16777216.0f; }
  PanelMap pm_[6];
  TextFrame ff_;
};

}  // namespace cube
