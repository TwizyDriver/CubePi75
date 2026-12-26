// Kleiner Webserver fuer die Handy-Bedienung des Wuerfels auf dem Pi. Gleiche Schnittstelle wie beim ESP
// (/, /api/list, /api/state, POST /api/set?anim=..&next=1&prev=1&bright=0..255&auto=Sekunden), damit dieselbe Webseite laeuft.
// Ein Thread nimmt Verbindungen an, je Verbindung ein kurzer Thread. Die Hauptschleife holt Auftraege mit poll() ab und
// meldet ihren Zustand mit publish(). Nur POSIX-Sockets, ohne weitere Bibliotheken.
#pragma once
#include <atomic>
#include <chrono>
#include <cerrno>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "webctl.h"

namespace piweb {

struct Request {
  std::string method, path, query;
};
// Liest die erste Zeile einer HTTP-Anfrage ("GET /api/state?x=1 HTTP/1.1"). false bei Muell.
bool parse_request_line(const std::string &head, Request &r);

// Formulardaten (application/x-www-form-urlencoded): %XX und + dekodieren, Feld holen
std::string url_decode(const std::string &s);
bool form_get(const std::string &body, const char *key, std::string &out);

// Erste IPv4-Adresse einer Schnittstelle ausser lo (fuer die Anzeige auf der Webseite), "" wenn keine.
std::string local_ip();

class Server {
 public:
  ~Server() { stop(); }
  // Port binden und Thread starten. Binden passiert hier, also VOR dem Start der Matrix-Bibliothek aufrufen: sie gibt danach
  // die Root-Rechte ab, Port 80 bliebe sonst verwehrt (ein bereits offener Port bleibt dabei erhalten).
  bool start(int port, const std::vector<std::string> &names, std::string &err);
  void stop();
  bool running() const { return fd_ >= 0; }
  // Offene Auftraege der Webseite holen (true, wenn welche da waren).
  bool poll(cube::WebCmd &out);
  // Auftrag von aussen (z. B. Home-Assistant-Schnittstelle) wie einen Auftrag der Webseite einreihen; Zustand der letzten publish() lesen.
  void inject(const cube::WebCmd &c) { std::lock_guard<std::mutex> g(mu_); pending_.merge(c); }
  void snapshot(int &anim, int &bright) { std::lock_guard<std::mutex> g(mu_); anim = anim_; bright = bright_; }
  void publish(int anim, int bright, int auto_s, float fps, const char *status);
  // Ordner der Dateien von cube-net.sh (net_status, net_result, wifi_list, wifi_saved, net_request), z. B. /run/cube. Leer = keine WLAN-Seite.
  void set_net_dir(const std::string &d) { net_dir_ = d; }
  // Zustand des Lagesensor-Schalters fuer die Webseite: -1 = ohne --imu gestartet (Karte wird nicht gezeigt), 0 = aus, 1 = an, 2 = Sensor beim Start nicht gefunden, 3 = an, aber der Sensor liefert gerade keine Werte
  void set_imu(int m) { imu_.store(m); }
  // Firmware-Update: Statusdatei (von cube-update.sh und pi_web geschrieben), das Skript cube-update.sh und der Ordner fuer die hochgeladene Zip-Datei.
  // Leer = ohne Update-Funktion. Das Skript wird als eigener systemd-Dienst gestartet (systemd-run), damit es den Neustart von pi_cube ueberlebt.
  void set_fw(const std::string &status_file, const std::string &script, const std::string &work_dir) {
    fw_status_ = status_file; fw_script_ = script; fw_work_ = work_dir;
  }
  // Herunterfahren/Neustart des Pi ueber die Webseite: Programm plus je ein Argument, z. B. "/bin/systemctl", "poweroff", "reboot".
  // Leer = ohne diese Funktion. Der Befehl laeuft erst 2 s nach der Antwort, damit die Webseite sie noch bekommt.
  void set_power(const std::string &prog, const std::string &shutdown_arg, const std::string &reboot_arg) {
    power_prog_ = prog; power_off_ = shutdown_arg; power_reboot_ = reboot_arg;
  }
  // Tonempfang: -1 nicht eingerichtet (Karte versteckt), 0 aus, 1 wartet auf Ton, 2 empfaengt
  void set_audio(int m) { audio_.store(m); }

 private:
  void accept_loop();
  void handle(int cfd);
  std::string state_body();
  std::string wlan_json() const;
  std::string wlan_post(const std::string &body);
  std::string fw_json() const;
  std::string power_post(const std::string &body);   // POST /api/power: Koerper "shutdown" oder "reboot"
  std::string fw_upload(int cfd, std::string &have, size_t need);   // POST /api/fw/up: Zip-Datei empfangen und das Update starten

  int fd_ = -1;
  std::thread th_;
  std::atomic<bool> stop_{false};
  std::atomic<int> active_{0};
  std::atomic<int> imu_{-1};
  std::atomic<int> audio_{-1};
  std::mutex mu_;
  cube::WebCmd pending_;
  int anim_ = 0, bright_ = 0, auto_s_ = 0;
  float fps_ = 0;
  std::string status_;
  std::string list_json_;
  int count_ = 0;
  int bild_idx_ = -1;   // Index der Animation "bild" in der Liste (-1: gibt es nicht)
  unsigned list_id_ = 0;  // Kennung der Animationsliste (Hash), die Webseite laedt die Liste neu, wenn sie sich aendert
  std::string ip_;
  std::string net_dir_;
  std::string fw_status_, fw_script_, fw_work_;
  std::string power_prog_, power_off_, power_reboot_;
  std::chrono::steady_clock::time_point ip_time_{};
};

}  // namespace piweb
