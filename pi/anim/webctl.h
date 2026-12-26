// Logik der WLAN-Bedienung ohne ESP-Abhaengigkeit (am PC testbar): Auftraege der Webseite, Query-Parser, JSON, Auto-Wechsel.
#pragma once
#include <cstdint>
#include <string>

namespace cube {

// Auftraege der Webseite. Der Webserver-Task fuellt sie, die Hauptschleife arbeitet sie ab.
struct WebCmd {
  int anim = -1;         // >= 0: diese Animation waehlen
  int next = 0, prev = 0;  // Anzahl "weiter" / "zurueck"
  int step = 0;          // Anzahl "Schritt" (Unterschritte, z. B. Farbe im Panel-Test)
  int bright = -1;       // 0..255: Helligkeit direkt setzen
  int auto_s = -1;       // >= 0: Auto-Wechsel in Sekunden, 0 = aus
  int imu = -1;          // 0 = Lagesensor ausschalten (simulierte Bewegung), 1 = einschalten, -1 = nichts aendern
  int audio = -1;        // 0 = Tonempfang ausschalten, 1 = einschalten, -1 = nichts aendern
  int power = -1;        // 0 = Wuerfel dunkel (wie Zeitplan "aus"), 1 = wieder an, -1 = nichts aendern

  bool any() const { return anim >= 0 || next || prev || step || bright >= 0 || auto_s >= 0 || imu >= 0 || audio >= 0 || power >= 0; }
  // Zwei Auftraege zusammenfassen: Direktwerte (anim, bright, auto_s) gewinnt der spaetere, Zaehler addieren sich (max. 50).
  // Eine direkt gewaehlte Animation macht fruehere weiter/zurueck-Zaehler hinfaellig.
  void merge(const WebCmd &o);
};

// Liest einen ganzen Wert aus "a=1&b=2". false, wenn der Schluessel fehlt (ganzer Name, kein Teilstueck), der Wert keine Zahl
// ist oder ausserhalb lo..hi liegt.
bool query_int(const char *query, const char *key, int lo, int hi, int &out);

// Liest alle bekannten Schluessel (anim, next, prev, step, bright, auto) aus der Query. anim muss < n_anims sein.
// true, wenn mindestens ein gueltiger Auftrag enthalten ist.
bool parse_cmd(const char *query, int n_anims, WebCmd &out);

std::string json_escape(const char *s);  // ohne umgebende Anfuehrungszeichen; Steuerzeichen als \u00XX, UTF-8 bleibt

// {"anim":3,"count":50,"bright":255,"auto":0,"fps":59.8,"status":"..."|null,"ap":false,"ip":"192.168.178.40"}
std::string state_json(int anim, int count, int bright, int auto_s, float fps, const char *status, bool ap, const char *ip);
// ["Name 1","Name 2",...]
std::string list_json(const char *const *names, int n);

// Auto-Wechsel: tick() liefert true, wenn die eingestellte Zeit abgelaufen ist (danach laeuft sie von vorn).
class AutoCycle {
 public:
  void set(int seconds) { sec_ = seconds < 0 ? 0 : seconds; acc_ms_ = 0; }
  int seconds() const { return sec_; }
  void reset() { acc_ms_ = 0; }
  bool tick(uint32_t dt_ms) {
    if (sec_ <= 0) return false;
    acc_ms_ += dt_ms;
    if (acc_ms_ < (uint64_t)sec_ * 1000u) return false;
    acc_ms_ = 0;
    return true;
  }

 private:
  int sec_ = 0;
  uint64_t acc_ms_ = 0;
};

}  // namespace cube
