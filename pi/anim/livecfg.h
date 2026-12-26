// Einstellungen fuer Uhr und Wetter (Webseite/App), in einer kleinen Textdatei neben dem Programm gespeichert.
//   Wetter: Ort (Name, Koordinaten), welche Angaben angezeigt werden, Seitenwechsel, Abruf-Abstand
//   Uhr:    welche Seiten (Uhrzeit, Datum, Temperatur), Anzeigedauer, Uebergangseffekt
// Thread-sicher: Webserver schreibt, die Animationen und der Wetterabruf lesen. gen() zaehlt bei jeder Aenderung hoch.
// Reines C++17, ohne Hardware.
#pragma once
#include <cstdint>
#include <mutex>
#include <string>

namespace cube {

struct WeatherCfg {
  bool has_place = false;
  std::string place;            // Anzeigename, z. B. "Brueggen, Nordrhein-Westfalen, Deutschland"
  double lat = 0, lon = 0;
  bool minmax = true, rain = true, wind = true, tomorrow = true;   // zusaetzliche Seiten (die Temperatur ist immer dabei)
  int page_s = 5;               // Sekunden je Seite (3..30)
  int refresh_min = 15;         // Abruf-Abstand in Minuten (5..120)
};

struct ClockCfg {
  static constexpr int kTime = 1, kDate = 2, kTemp = 4;
  int pages = kTime | kDate;    // Bitmaske der gezeigten Seiten (mindestens eine, sonst Uhrzeit)
  int page_s = 8;               // Sekunden je Seite (3..60)
  int fx = 3;                   // Uebergang: 0 Ueberblenden, 3 Staub, 4 Explosion, 5 Wirbel, 6 Glitch, 10 Zufall (Zahlen wie bild::Mv)
};

class LiveCfg {
 public:
  // Datei oeffnen (vor dem Start der Matrix, solange noch Root-Rechte da sind) und einlesen; owner_like = Ordner, dessen Besitzer die Datei bekommt
  bool open(const std::string &path, const std::string &owner_like = "");
  WeatherCfg weather() const;
  ClockCfg clock() const;
  // Werte pruefen und uebernehmen (ungueltige werden auf den erlaubten Bereich begrenzt), dann speichern
  void set_weather(const WeatherCfg &w);
  void set_clock(const ClockCfg &c);
  uint32_t gen() const;
  // Zum Pruefen: Text der Datei, und Einlesen aus Text (ohne Datei)
  std::string serialize() const;
  void parse(const std::string &text);
  static ClockCfg sanitize(ClockCfg c);
  static WeatherCfg sanitize(WeatherCfg w);

 private:
  std::string text_locked() const;
  void save_locked();
  mutable std::mutex mu_;
  WeatherCfg w_;
  ClockCfg c_;
  uint32_t gen_ = 1;
  int fd_ = -1;
};

LiveCfg &live_cfg();   // die gemeinsame Instanz

}  // namespace cube
