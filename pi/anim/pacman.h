// Pac-Man auf der Wuerfelhaut. Reines C++17, ohne Hardware.
//
// Das Spielfeld sind drei oder sechs Flaechen der Haut (je 64 x 64 Zellen, ueber die Kanten verbunden). Standard: die drei oberen Flaechen
// (face_mask 7); die Kanten zu den anderen Flaechen wirken als Wand. Pac-Man (gelb, 5 Pixel gross) frisst Punkte
// (Raster alle 5 Zellen, 169 je Flaeche) und je eine Kraftpille in der Mitte jeder Flaeche. Vier Geister jagen ihn auf dem kuerzesten
// Weg ueber die Haut (Breitensuche). Frisst Pac-Man eine Kraftpille, werden die Geister blau und fliehen, er kann sie fressen.
//
// Steuerung mit dem Controller: Steuerkreuz oder Stick, gesehen wie die Flaeche aufrecht steht (oben = oben). Die Flaechen sind Rauten, die Zellen
// liegen schraeg; "oben" ist darum eine Treppe aus Achsschritten (Fehlerverteilung), auch jede andere Richtung. Pac-Man laeuft, solange eine Richtung
// gehalten wird. Ohne Controller spielt ein Autopilot (naechste Pille, Geistern ausweichen). Der Lagesensor wirkt nicht mehr auf das Spiel.
#pragma once
#include <cstdint>
#include <vector>

#include "walk.h"

namespace cube {

struct PacmanTest;

class Pacman : public InputAnimation {
  friend struct PacmanTest;

 public:
  // face_mask: Bit f = Flaeche f gehoert zum Spielfeld (7 = obere drei, 56 = untere drei, 63 = alle sechs)
  explicit Pacman(const CubeLayout &layout, uint32_t seed = 1, int face_mask = 7);
  const char *name() const override { return "Pac-Man"; }
  const char *status() const override { return status_; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  enum State { Ready, Play, Dying, GameOver, Won };
  enum Mode { Hunt = 0, Scared = 1, Eyes = 2, House = 3 };
  struct Ent { float p[3], h[3]; int face; int cell; };
  struct Ghost { Ent e; int mode; float acc; float wait; };

  static constexpr int kGhosts = 4;
  static constexpr int kSpacing = 5;               // Punkteraster in Zellen (Zellen u, v mit u % 5 == 2)
  static constexpr int kPelletsPerFace = 13 * 13;
  static constexpr float kMinTilt = 0.25f;         // kleinste Hangneigung (Anteil der Schwerkraft), bei der Pac-Man noch laeuft
  static constexpr float kPacSpeed = 12.5f;        // Zellen je Sekunde
  static constexpr float kScaredTime = 8.0f;

  // Zustand (oeffentlich zum Testen)
  SkinGeo skin_;
  Ent pac_;
  Ghost ghost_[kGhosts];
  State state_ = Ready;
  int score_ = 0, lives_ = 3, level_ = 1;
  float scared_t_ = 0, timer_ = 0;
  bool moving_ = false;
  int pellets_total() const { return pellets_total_; }
  int power_total() const { return power_total_; }
  int face_mask() const { return mask_; }
  bool allowed(int cell) const { return allowed_[cell] != 0; }
  int pellets_left() const { return pellets_left_; }
  int power_left() const { return power_left_; }
  static int cell_index(int face, int u, int v) { return (face << 12) | (v << 6) | u; }
  uint8_t pellet_at(int cell) const { return pel_[cell]; }  // 0 nichts, 1 Punkt, 2 Kraftpille
  void new_game();
  // Naechste Zelle (und Richtung) beim Schritt in Richtung h von e aus
  Ent step_from(const Ent &e, const float h[3]) const;
  int home_cell() const { return home_; }
  int dist_to_pac(int cell) const { return pac_dist_[cell]; }

 private:
  void refill();
  void reset_positions();
  void bfs(int src, std::vector<int16_t> &d);
  void pac_tick();
  bool autopilot(float out[3]);
  void eat();
  void ghost_tick(int gi);
  void check_collisions();
  void play(float dt);
  int cell_off(int cell, int du, int dv) const;
  void sprite_dir(const Ent &e, float &hu, float &hv) const;
  PanelMap pm_[6];
  std::vector<uint8_t> pel_, allowed_;
  std::vector<uint16_t> pel_list_;
  std::vector<float> pel_pos_;  // 3 Werte je Eintrag von pel_list_
  std::vector<int16_t> pac_dist_, home_dist_, pel_dist_;
  std::vector<uint16_t> queue_;
  int pac_dist_cell_ = -1;
  int home_ = 0;
  int mask_ = 7, start_face_ = 0, house_face_ = 2;
  int pellets_total_ = 0, power_total_ = 0;
  int pellets_left_ = 0, power_left_ = 0;
  int combo_ = 0;
  float pac_acc_ = 0, t_ = 0;
  float err_[3] = {0, 0, 0};  // Fehlerverteilung der Steuerung (Summe Soll minus gelaufen)
  char status_[64] = "";
};

}  // namespace cube
