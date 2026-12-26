// Anzeigen fuer Timer und Wecker (Zustand: alarm.h). Reines C++17, ohne Hardware.
//   Sanduhr   klassische Sanduhr mit bunten Sandkoernern (Zellautomat), auf allen sechs Flaechen aufrecht; laeuft mit dem Timer
//             oder, ohne Timer, als Vorfuehrung mit der eingestellten Dauer
//   Timer     grosse Restzeit mm:ss (ab einer Stunde h:mm:ss) mit Fortschrittsbalken
//   Alarm     blinkende Anzeige ueber dem fertigen Bild, wenn ein Timer ablaeuft oder ein Wecker klingelt
#pragma once
#include <cstdint>
#include <vector>

#include "alarm.h"
#include "clockviz.h"
#include "effects.h"
#include "skin.h"
#include "walk.h"

namespace cube {

class SandGlass : public InputAnimation {
 public:
  static constexpr int kW = 96, kC = 48;      // Raster: 96 x 96 Zellen, Mitte (X,Y) = (0,0) liegt bei Zelle 48
  static constexpr int kHalf = 34;            // Glas reicht von Y = -34 bis +34 (die Raute einer Flaeche ist +-44 gross)
  explicit SandGlass(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Sanduhr"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  // zum Pruefen und zur Anzeige
  int grains() const { return n_; }
  int top() const { return top_; }          // Koerner in der oberen Haelfte
  int bottom() const { return n_ - top_; }
  int passed() const { return passed_; }    // durch den Hals gefallen
  bool bound() const { return bound_; }     // laeuft mit dem Timer
  // Der Timer-Zustand kommt normalerweise aus alarm_hub(); zum Testen kann er hier vorgegeben werden
  void use_timer(const TimerSnap *t) { override_ = t; }
  void use_sand(const SandCfg *s) { sand_override_ = s; }
  static bool inside(int gx, int gy);        // Zelle liegt im Glas
  static float half_width(float cy);         // halbe Breite des Glasraums bei Hoehe cy
  static int capacity();                     // Zellen in einer Glashaelfte
  uint8_t cell(int gx, int gy) const { return g_[(size_t)gy * kW + gx]; }

 private:
  void restart(double total_s, int mode);
  void step();
  PanelMap pm_[6];
  TextFrame ff_;
  HuePalette pal_;
  std::vector<uint8_t> g_;
  int n_ = 0, top_ = 0, passed_ = 0, mode_ = 0;
  double total_ = 60, elapsed_ = 0, acc_ = 0, credit_ = 0, hold_ = 0;
  bool bound_ = false;
  uint32_t last_id_ = 0;
  bool tick_odd_ = false;
  const TimerSnap *override_ = nullptr;
  const SandCfg *sand_override_ = nullptr;
};

class TimerViz : public InputAnimation {
 public:
  explicit TimerViz(const CubeLayout &layout);
  const char *name() const override { return "Timer"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  const Sign &sign() const { return sign_; }
  void use_timer(const TimerSnap *t) { override_ = t; }
  float fraction() const { return frac_; }   // Rest 1..0

 private:
  PanelMap pm_[6];
  TextFrame ff_;
  Sign sign_;
  float t_ = 0, frac_ = 1.0f;
  bool running_ = false, active_ = false;
  uint8_t bar_[3] = {40, 200, 90};
  const TimerSnap *override_ = nullptr;
};

// Blinkende Alarmanzeige: ersetzt das ganze Bild, solange es klingelt
class AlarmOverlay {
 public:
  explicit AlarmOverlay(const CubeLayout &layout);
  void apply(Frame &f, const RingSnap &r);
  const Sign &sign() const { return sign_; }
  bool phase() const { return phase_; }   // true = helle Phase (Hintergrund orange, Schrift dunkel)

 private:
  PanelMap pm_[6];
  TextFrame ff_;
  Sign sign_;
  bool phase_ = false;
};

}  // namespace cube
