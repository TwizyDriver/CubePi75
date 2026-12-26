// Timer und Wecker: Zustand, Auslösung und Speicherung (Webseite/App schreiben, Hauptschleife und Animationen lesen).
//   Timer   Dauer, Start/Pause/Weiter/Stopp; Anzeige als Sanduhr ("sanduhr") oder Zahl ("timer")
//   Wecker  bis zu 8 Weckzeiten (Stunde, Minute, Wochentage; ohne Tage = einmalig), Schlummern
//   Alarm   wenn der Timer ablaeuft oder ein Wecker klingelt, blinkt der Wuerfel (alarmviz.h), bis er quittiert wird
// Die Zeit kommt von der Hauptschleife (tick), nicht von einer eigenen Uhr: so laesst sich alles am PC pruefen.
// Reines C++17, ohne Hardware.
#pragma once
#include <cstdint>
#include <mutex>
#include <string>

namespace cube {

struct AlarmEntry {
  bool on = false;
  int h = 7, m = 0;
  int days = 0;   // Bitmaske Mo=1 ... So=64; 0 = einmalig (danach aus)
};

// Zeitplan: ab dieser Uhrzeit (an den Tagen) gilt eine Aktion; sie wird einmal ausgefuehrt, wenn die Zeit erreicht ist
// (und nach dem Start sowie nach einem Zeitsprung die zuletzt begonnene Regel).
struct PlanEntry {
  bool on = false;
  int h = 22, m = 0;
  int days = 0;           // Bitmaske Mo=1 ... So=64; 0 = jeden Tag
  bool off = false;       // true: Wuerfel dunkel; false: Wuerfel an
  int bright = 0;         // 0 = Helligkeit unveraendert, sonst 1..100 Prozent (nur bei "an")
  std::string anim;       // leer = Animation unveraendert, sonst Name der Animation (nur bei "an")
};

struct SandCfg {
  int mode = 0;       // 0 bunt, 1 Schichten (Regenbogen von oben nach unten), 2 einfarbig (bernstein)
  int default_s = 60; // Dauer, wenn die Sanduhr ohne Timer laeuft (Vorfuehrung), 5..5940
};

struct TimerSnap {
  bool active = false;     // ein Timer ist gestellt (laeuft oder pausiert)
  bool running = false;
  double total_s = 0;
  double left_s = 0;
  int view = 0;            // 0 Sanduhr, 1 Zahl
  uint32_t id = 0;         // zaehlt bei jedem Start hoch
};

struct RingSnap {
  bool on = false;
  int kind = 0;            // 1 Timer, 2 Wecker
  int idx = -1;            // Nummer des Weckers
  int h = 0, m = 0;        // Weckzeit
  double since_s = 0;      // Sekunden seit dem Klingeln
};

// Ereignisse fuer die Hauptschleife (werden mit poll_events abgeholt)
struct AlarmEvents {
  bool plan = false;       // eine Zeitplan-Regel ist eingetreten
  PlanEntry rule;
  bool started = false;    // Timer wurde gestartet -> passende Anzeige waehlen
  int view = 0;
  bool ended = false;      // Timer gestoppt oder quittiert -> frueherige Anzeige wiederherstellen
};

class AlarmHub {
 public:
  static constexpr int kMax = 8;
  static constexpr int kMaxPlan = 8;
  static constexpr double kMaxTimer = 99 * 3600.0 + 59 * 60.0 + 59.0;
  static constexpr double kRingMax_s = 300.0;   // nach 5 Minuten hoert das Klingeln von selbst auf

  // Datei oeffnen (vor dem Start der Matrix) und einlesen
  bool open(const std::string &path, const std::string &owner_like = "");

  // --- Timer
  bool timer_start(double seconds, int view);   // false bei ungueltiger Dauer (< 1 s oder > 99:59:59)
  void timer_pause();
  void timer_resume();
  void timer_stop();
  void timer_add(double seconds);               // Zeit zum laufenden Timer addieren/abziehen (min. 1 s uebrig)
  TimerSnap timer() const;

  // --- Wecker
  AlarmEntry alarm(int i) const;
  bool set_alarm(int i, const AlarmEntry &a);   // false bei falscher Nummer/Uhrzeit
  void clear_alarm(int i);

  // --- Zeitplan
  PlanEntry plan(int i) const;
  bool set_plan(int i, const PlanEntry &p);     // false bei falscher Nummer/Uhrzeit
  void clear_plan(int i);
  void set_blank(bool b);                       // Hauptschleife meldet: Wuerfel ist durch den Zeitplan dunkel
  bool blank() const;

  // --- Sanduhr-Einstellungen
  SandCfg sand() const;
  void set_sand(const SandCfg &s);

  // --- Klingeln
  RingSnap ring() const;
  void dismiss();                               // Alarm beenden (bei Timer: Timer ist dann ganz vorbei)
  void snooze(int minutes);                     // Wecker/Timer in minutes Minuten erneut klingeln lassen (1..60)
  double snooze_left_s() const;                 // > 0: Schlummern laeuft

  // --- Hauptschleife
  // dt: Sekunden seit dem letzten Aufruf; clock_s: Ortszeit in Sekunden seit Mitternacht; wd: Wochentag Mo=0..So=6
  void tick(double dt, double clock_s, int wd);
  AlarmEvents poll_events();
  uint32_t gen() const;                         // zaehlt bei jeder Aenderung hoch (fuer die Statusabfrage)

  // Zum Pruefen
  std::string serialize() const;
  void parse(const std::string &text);

 private:
  std::string text_locked() const;
  void save_locked();
  mutable std::mutex mu_;
  AlarmEntry al_[kMax];
  PlanEntry pl_[kMaxPlan];
  bool blank_ = false;
  int active_plan_locked(double clock_s, int wd) const;
  void plan_eval_locked(double clock_s, int wd);
  SandCfg sand_;
  // Timer
  bool t_active_ = false, t_running_ = false;
  double t_total_ = 0, t_left_ = 0;
  int t_view_ = 0;
  uint32_t t_id_ = 0;
  // Klingeln
  bool r_on_ = false;
  int r_kind_ = 0, r_idx_ = -1, r_h_ = 0, r_m_ = 0;
  double r_since_ = 0;
  double snooze_left_ = 0;
  int snooze_kind_ = 0, snooze_idx_ = -1, snooze_h_ = 0, snooze_m_ = 0;
  long last_minute_ = -1;
  AlarmEvents ev_;
  uint32_t gen_ = 1;
  int fd_ = -1;
};

AlarmHub &alarm_hub();   // die gemeinsame Instanz

}  // namespace cube
