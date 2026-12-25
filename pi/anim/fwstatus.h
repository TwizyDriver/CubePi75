// Zustand des Firmware-Updates. Die Datei (Standard /run/cube/fw_status) hat eine Zeile "PHASE PROZENT Text" und wird von
// pi_web (Hochladen) und cube-update.sh (Entpacken, Bauen, Neustart) geschrieben und von pi_cube (Animation) und der Webseite gelesen.
//   Phasen: upload, check, build, swap, restart (laufen), done, error (Ende)
// Reines C++17, ohne Hardware.
#pragma once
#include <string>

namespace cube {
namespace fw {

enum class Phase { None, Upload, Check, Build, Swap, Restart, Done, Error };

struct Status {
  Phase phase = Phase::None;
  int pct = 0;         // 0..100 gesamt
  std::string text;    // kurze Meldung fuer die Anzeige
};

const char *phase_name(Phase p);                 // "upload", "check", ...
bool parse_status(const std::string &line, Status &s);   // false bei Muell
std::string format_status(const Status &s);      // Zeile ohne Zeilenende
inline bool running(Phase p) { return p >= Phase::Upload && p <= Phase::Restart; }

// Datei lesen; age_s = Alter der Datei in Sekunden. false, wenn es sie nicht gibt oder sie unlesbar ist.
bool read_status_file(const std::string &path, Status &s, double &age_s);
// Datei atomar schreiben (erst .tmp, dann umbenennen). false bei Fehler.
bool write_status_file(const std::string &path, const Status &s);

// Ein laufendes Update gilt als tot, wenn die Datei laenger nicht angefasst wurde (cube-update.sh meldet sich alle paar Sekunden).
constexpr double kStaleSeconds = 40.0;
inline bool active_now(const Status &s, double age_s) { return running(s.phase) && age_s < kStaleSeconds; }

}  // namespace fw
}  // namespace cube
