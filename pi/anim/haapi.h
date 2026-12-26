// Home-Assistant-Anbindung: spricht die "native API" von ESPHome (unverschluesselt, TCP Port 6053), damit der Wuerfel in Home Assistant
// als ESPHome-Geraet erscheint (Integration "ESPHome", Adresse eintragen oder automatisch gefunden ueber mDNS _esphomelib._tcp).
// Entitaeten: Licht (an/aus + Helligkeit), Auswahl Animation, Schalter Nachtruhe, Zahl Timer (Minuten, 0 = stoppen),
// Tasten Weiter/Zurueck/Alarm quittieren, Binaersensor Alarm.
// Reines POSIX und C++17; der Wuerfel wird ueber die Funktionen der Bruecke (Bridge) bedient, so laesst sich alles am PC pruefen.
#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <thread>
#include <vector>

#include "webctl.h"

namespace cube {
namespace ha {

// --- Protokoll-Bausteine (einzeln testbar)
void put_varint(std::string &o, uint64_t v);
bool get_varint(const std::string &s, size_t &pos, uint64_t &v);
// Rahmen: 0x00, Laenge (varint), Typ (varint), Daten
std::string frame(uint32_t type, const std::string &payload);
// Ein Feld schreiben
void put_str(std::string &o, int field, const std::string &v);
void put_u32(std::string &o, int field, uint32_t v);      // varint
void put_bool(std::string &o, int field, bool v);
void put_fixed32(std::string &o, int field, uint32_t v);   // z. B. "key"
void put_float(std::string &o, int field, float v);

struct Field {
  int num = 0;
  int wire = 0;
  uint64_t v = 0;      // varint oder fixed32/64
  std::string bytes;   // Laengenfeld
};
bool parse_fields(const std::string &payload, std::vector<Field> &out);

struct State {
  bool on = true;
  int bright = 255;      // 0..255
  int anim = 0;
  bool night = false;
  int timer_min = 0;     // Restzeit des Timers in vollen Minuten (aufgerundet), 0 = kein Timer
  bool ring = false;
};

struct Bridge {
  std::function<State()> state;
  std::function<void(const WebCmd &)> inject;   // Auftrag wie von der Webseite
};

class Server {
 public:
  ~Server() { stop(); }
  // names: Namen der Animationen (Auswahlliste). Bindet den Port; false mit Fehlertext, wenn das nicht geht.
  bool start(int port, const std::vector<std::string> &names, const Bridge &b, std::string &err);
  void stop();
  bool running() const { return fd_ >= 0; }
  int port() const { return port_; }
  std::string mac() const { return mac_; }
  // Eintrag fuer avahi (mDNS _esphomelib._tcp), damit Home Assistant den Wuerfel von selbst findet. Schreibt /etc/avahi/services/cube75-esphome.service,
  // wenn der Ordner da und beschreibbar ist (Dienst laeuft als root). true, wenn die Datei danach aktuell ist.
  bool write_avahi_service(const std::string &dir = "/etc/avahi/services") const;

 private:
  void accept_loop();
  void serve(int cfd);

  int fd_ = -1, port_ = 0;
  std::thread th_;
  std::atomic<bool> stop_{false};
  std::atomic<int> active_{0};
  std::vector<std::string> names_;
  Bridge br_;
  std::string mac_, name_ = "cube75";
};

}  // namespace ha
}  // namespace cube
