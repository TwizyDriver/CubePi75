// Sportanzeige "Stadion": Heim-Wappen, Spielstand mit Minute, Auswaerts-Wappen auf den drei oberen Flaechen, Spielfeld auf den unteren.
// Bei einem Tor: "TOR!", Feuerwerk in den Farben der Mannschaft, Blitzlicht auf dem Spielfeld, danach springt der Spielstand.
// Reines C++17, ohne Hardware. Eingaben: Inputs::sport_* (SportSim simuliert ein Spiel, spaeter koennen Home-Assistant-Daten einspringen).
//
// Wappen: ohne eigene Dateien zeichnet die Animation zwei erfundene Wappen (Rot/Weiss und Blau/Gold). Eigene Logos kommen aus
// main/logos_user.h (erzeugt mit tools/logo2h.py), siehe README.
#pragma once
#include <cstdint>

#include "clockviz.h"
#include "effects.h"
#include "walk.h"

namespace cube {

// Simuliertes Spiel: Anpfiff-Countdown, 1. Halbzeit, Pause, 2. Halbzeit, Ende, dann ein neues Spiel mit neuen Toren.
// Eine Spielminute dauert 1/minutes_per_s Sekunden; Tore liegen mindestens 6 Spielminuten auseinander.
class SportSim {
 public:
  explicit SportSim(uint32_t seed = 1, float minutes_per_s = 1.3f);
  void step(float dt_s);
  void fill(Inputs &in) const;

  int state = 0;  // 0 vor dem Spiel, 1 laeuft, 2 Halbzeitpause, 3 Ende
  int home = 0, away = 0;
  float minute = 0, countdown = 8.0f;
  uint32_t goal_id = 0;  // zaehlt bei jedem Tor hoch
  int goal_side = 0;     // 0 Heim, 1 Gast (letztes Tor)
  int matches = 0;       // abgeschlossene Spiele
  int planned_goals() const { return ngoals_; }

  static constexpr int kMaxGoals = 8;

 private:
  void new_match();
  uint32_t rbits() { rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5; return rng_; }
  float rnd() { return (rbits() & 0xFFFFFF) / 16777216.0f; }
  uint32_t rng_;
  float mps_, timer_ = 0;
  int half_ = 0;
  struct Goal { float min; int side; } goals_[kMaxGoals];
  int ngoals_ = 0, next_ = 0;
};

// Text oder Rechteck in Flaechenkoordinaten (X nach rechts, Y nach unten, Mitte der Flaeche = 0, Einheit = Pixel;
// die Flaeche ist ein Rhombus: |X| + |Y| <= 44). Schrift 3x5 (A-Z, 0-9, : ' ! -), sc = Pixel je Schriftpunkt.
struct SportLabel {
  uint8_t col[48] = {};
  int w = 0;
  int kind = 0;  // 0 Text, 1 Rechteck
  float x0 = 0, y0 = 0, sc = 1, rw = 0, rh = 0;
  int r = 255, g = 255, b = 255;
  float a = 1;
  float x1() const { return x0 + (kind == 0 ? w * sc : rw); }
  float y1() const { return y0 + (kind == 0 ? 5 * sc : rh); }
};

class SportShow : public InputAnimation {
 public:
  explicit SportShow(const CubeLayout &layout, uint32_t seed = 1);
  ~SportShow();
  SportShow(const SportShow &) = delete;
  SportShow &operator=(const SportShow &) = delete;
  const char *name() const override { return "Stadion"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  const char *status() const override { return status_; }

  // fuer Tests
  int label_count(int face) const { return nlab_[face]; }
  const SportLabel &label(int face, int i) const { return lab_[face][i]; }
  bool celebrating() const { return celeb_t_ >= 0; }
  int shown_home() const { return disp_h_; }
  int shown_away() const { return disp_a_; }
  bool user_logos() const;
  float max_corner() const;  // groesstes |X|+|Y| aller Label-Ecken; muss <= 44 bleiben (Rhombus der Flaeche)

  static constexpr int kLabels = 8;
  static constexpr int kBursts = 8;
  static constexpr int kSparks = 28;
  static constexpr float kCelebrate = 3.2f;   // Dauer der Torfeier in s
  static constexpr float kScoreDelay = 1.9f;  // so lange bleibt "TOR!" stehen, danach springt der Spielstand

 private:
  struct Burst {
    bool on = false;
    int face = 0;
    float x = 0, y = 0, age = 0;
    uint8_t col[3][3] = {};
    float vx[kSparks], vy[kSparks];
  };
  void build_labels();
  void spawn_burst(int face, float x, float y, int side);
  void add(int face, const SportLabel &l);

  PanelMap pm_[6];
  TextFrame ff_;
  float off_[6][4][2];  // Abtastpunkte (+-0.25 Pixel in u/v) in Flaechenkoordinaten
  float inv_[6][5];     // Umkehrung (X,Y) -> (u,v): ia, ib, ic, id, det
  const uint8_t *home_ = nullptr, *away_ = nullptr;  // 64x64 RGB (schwarz = durchsichtig)
  uint8_t *own_ = nullptr;
  int hc_[3], ac_[3];
  SportLabel lab_[3][kLabels];
  int nlab_[3] = {};
  Burst bursts_[kBursts];
  float t_ = 0, celeb_t_ = -1, pop_t_ = 9;
  int celeb_side_ = 0, celeb_min_ = 0, next_burst_ = 0, pop_side_ = 0;
  int disp_h_ = 0, disp_a_ = 0;
  uint32_t goal_seen_ = 0;
  bool first_ = true;
  char status_[40] = "";
};

}  // namespace cube
