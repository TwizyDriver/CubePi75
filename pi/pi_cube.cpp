// Raspberry-Pi-Test fuer den Wuerfel: spielt die Animationen aus anim/ (derselbe Code wie auf dem ESP) auf HUB75-Panels ab,
// angesteuert mit der Bibliothek hzeller/rpi-rgb-led-matrix.
//
//   sudo ./pi_cube                         Tesserakt auf Panel A (Block 0), 60 Bilder pro Sekunde
//   sudo ./pi_cube --anim all --seconds 20 alle Animationen nacheinander
//   sudo ./pi_cube --anim zauberwuerfel --panel 2
//   sudo ./pi_cube --six                   6 Panels als 3 parallele Ketten zu je 2 (Triple Bonnet, Leinwand 128x192)
//   sudo ./pi_cube --six-2x3               6 Panels als 2 parallele Ketten zu je 3 (Leinwand 192x128)
//   sudo ./pi_cube --six-1x6               6 Panels in einer Kette an einem Port (Leinwand 384x64), nur zum Aufbauen und Ausrichten
//   sudo ./pi_cube --anim kalibrierbild --six   Buchstaben A..F = Blocknummer 0..5, zeigt welches Panel welcher Block ist
//   sudo ./pi_cube --gl --shader plasma     OpenGL-Shader statt CPU-Animation (nur mit GL=1 gebaut; --shader all = alle nacheinander)
//   sudo ./pi_cube --six --web              dazu Handy-Bedienung im WLAN (Webseite, Port 80; --web-port N, --seconds N = Auto-Wechsel)
//   sudo ./pi_cube --test                   Inbetriebnahme: Testmuster (Farbbalken, Verlauf, Rahmen, Zeilen ...) nacheinander; einzeln: --anim test-rahmen
//   ./pi_cube --dry --web --web-port 8080   Webseite und Ablauf ohne Panels ausprobieren
//   ./pi_cube --bench                      Rechenzeit der Animationen messen, ohne Panel (auch ohne root)
//   ./pi_cube --list
//   sudo ./pi_cube --six --web --net-status /run/cube/net_status   beim Start das WLAN-Symbol zeigen (Datei schreibt cube-net.sh), danach die letzte Animation
// Ohne --anim startet das Programm mit der Animation, die zuletzt lief (Datei letzte_animation.txt neben dem Programm; loeschen = Standard).
// Alle Optionen --led-* der Bibliothek gehen durch (z. B. --led-slowdown-gpio=2 --led-brightness=40 --led-show-refresh).
#include <algorithm>
#include <chrono>
#include <ctime>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "alarm.h"
#include "anim.h"
#include "clockviz.h"
#include "copy_pool.h"
#include "imu.h"
#include "led-matrix.h"
#include "life.h"
#include "motion_sim.h"
#include "pi_layout.h"
#include "pi_map.h"
#include "pi_test.h"
#include "pi_audio.h"
#include "pi_web.h"
#include "pi_pad.h"
#include "haapi.h"
#include "registry.h"
#include "startlogo.h"
#include "timerviz.h"
#include "fwprogress.h"
#include "fwstatus.h"
#include "version.h"
#include "bild.h"
#include "livecfg.h"
#include "netweather.h"
#ifdef PI_GL
#include "gl_cube.h"
#endif

using Clock = std::chrono::steady_clock;

static volatile sig_atomic_t g_stop = 0;
static void on_signal(int) { g_stop = 1; }

// Alle Namen, die make_by_name kennt. "zufall" fehlt absichtlich (braucht alle anderen), die Daten-Animationen brauchen Eingaben.
static const char *const kAll[] = {"zufallsfarben", "regen", "sand", "sandflach", "feuer", "feuerwerk", "muster", "physarum", "lenia", "kuramoto", "korallen", "blitze", "wasser",
                                   "murmeln", "schlange", "schwarm", "tesserakt", "zauberwuerfel", "schaltkreis", "spirograph", "attraktor", "rauch", "seifenblase", "marmor", "kaleidoskop",
                                   "moire", "chladni", "zyklisch", "gehirn", "hodgepodge", "sandhaufen", "buntglas", "stroemung",
                                   "gluehwuermchen", "galaxie", "wellen", "tron", "ameise", "flummis", "leben", "schnee", "lichterkette",
                                   "sterne", "zuckerstange", "kantenlauf", "wuerfeln", "tageshimmel", "wetterszene", "kamin", "unterwasser", "fraktal", "tetris", "pong", "pacman", "pacmanunten", "pacman6", "hologramm", "holoformen", "holoraster", "plasmakugel", "schwarzesloch", "auge", "aurora", "supernova", "planet", "sternschnuppen", "reaktion", "lorenz", "voronoi", "glasfaser", "reaktorkern", "sternenstaub", "musik", "musikkreis", "musikschock", "musikfall", "musikfluessig", "musikwarp", "musikmandala", "musikfeuerwerk", "musikbass", "musikplasma", "musikleben", "musikwelle", "startlogo", "bild"};
// Favoriten (--favoriten): nur diese wechseln automatisch durch (Reihenfolge wie in der Liste aller Animationen, dann die Shader), alles andere bleibt von Hand waehlbar. {Name, ist OpenGL-Shader}
struct Fav { const char *name; bool gl; };
static const Fav kFav[] = {{"physarum", false}, {"schaltkreis", false}, {"spirograph", false}, {"attraktor", false}, {"stroemung", false}, {"galaxie", false},
                           {"sterne", false}, {"regen", false}, {"schwarzesloch", false}, {"aurora", false},
                           {"plasma", true}, {"feuer", true}, {"matrix", true}, {"galaxie", true}, {"sterne", true}, {"kern", true}};
static const char *const kNeedInput[] = {"messwerte", "stadion", "zufall"};
// Uhren: brauchen nur die Systemzeit des Pi (Ortszeit nach timedatectl), stehen deshalb in der Auswahl der Webseite und der App
static const char *const kClocks[] = {"digitaluhr", "ringuhr", "wetter", "sanduhr", "timer"};   // sanduhr/timer: Timer und Wecker (anim/alarm.h); wetter: Daten aus dem Internet (Open-Meteo), Ort in der Webseite/App
// Datum (Ortszeit) fuer die Datumsseite der Uhr; Wochentag 0 = Montag
static void fill_date(cube::Inputs &in) {
  time_t t = time(nullptr); tm lt; localtime_r(&t, &lt);
  in.date_y = lt.tm_year + 1900; in.date_m = lt.tm_mon + 1; in.date_d = lt.tm_mday; in.date_wd = (lt.tm_wday + 6) % 7;
}
// Sekunden seit Mitternacht (Ortszeit) mit Bruchteil, fuer die Uhr-Animationen
static float local_clock_s() {
  timespec ts; clock_gettime(CLOCK_REALTIME, &ts);
  tm lt; time_t t = ts.tv_sec; localtime_r(&t, &lt);
  return (float)(lt.tm_hour * 3600 + lt.tm_min * 60 + lt.tm_sec) + (float)(ts.tv_nsec * 1e-9);
}


// ---- Letzte Animation merken (Datei neben dem Programm). Die Matrix-Bibliothek gibt nach dem Start die Root-Rechte ab, deshalb wird die Datei
// schon vorher geoeffnet; spaeter wird nur noch ueber diese Kennung geschrieben. Gemerkt wird bei jedem Wechsel, nicht erst beim Beenden:
// so klappt es auch, wenn der Strom einfach weg ist.
static std::string exe_dir() {
  char buf[4096];
  const ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
  if (n <= 0) return ".";
  std::string p(buf, (size_t)n);
  const size_t k = p.rfind('/');
  return k == std::string::npos ? "." : p.substr(0, k);
}
static const char *const kLastFile = "letzte_animation.txt";
static int g_last_fd = -1;
static std::string last_path() { return exe_dir() + "/" + kLastFile; }
static bool read_last(std::string &name, bool &gl) {  // Datei: eine Zeile, "gl:" davor bei OpenGL-Shadern
  FILE *f = fopen(last_path().c_str(), "r");
  if (!f) return false;
  char line[128] = "";
  const bool ok = fgets(line, sizeof line, f) != nullptr;
  fclose(f);
  if (!ok) return false;
  std::string t(line);
  while (!t.empty() && (t.back() == '\n' || t.back() == '\r' || t.back() == ' ')) t.pop_back();
  gl = t.rfind("gl:", 0) == 0;
  name = gl ? t.substr(3) : t;
  return !name.empty();
}
static void open_last_for_write() {
  const std::string path = last_path();
  g_last_fd = open(path.c_str(), O_WRONLY | O_CREAT, 0644);
  if (g_last_fd < 0) return;
  struct stat ds;  // gehoert dem Besitzer des Ordners, nicht root (das Programm laeuft mit sudo)
  if (stat(exe_dir().c_str(), &ds) == 0) (void)!fchown(g_last_fd, ds.st_uid, ds.st_gid);
}
static void save_last(const std::string &name, bool gl) {
  if (g_last_fd < 0 || name.rfind("test-", 0) == 0) return;  // Testmuster (Vollweiss ...) werden nie automatisch wieder gestartet
  const std::string t = (gl ? "gl:" : "") + name + "\n";
  if (pwrite(g_last_fd, t.data(), t.size(), 0) == (ssize_t)t.size()) (void)!ftruncate(g_last_fd, (off_t)t.size());
}

// make_by_name plus das Kalibrierbild (Buchstabe = Blocknummer, auf dem Pi gibt es keine Kettenumkehr)
static std::unique_ptr<cube::Animation> make_anim(const std::string &n) {
  cube::life_pool_reset();  // gemeinsamer Arbeitsspeicher: neue Animation faengt neu an, auch wenn sie an der Adresse der alten liegt
  if (n == "kalibrierbild") return std::make_unique<cube::Calibration>(pi_layout::blocks, 0);
  if (n.rfind("test-", 0) == 0) return pitest::make(n.substr(5));  // Testmuster fuer die Inbetriebnahme (--list zeigt sie)
  return cube::make_by_name(n.c_str(), pi_layout::blocks);
}

// ---- IMU-Schalter der Webseite: Zustand ueberlebt den Neustart (Datei imu_schalter.txt: 0 = aus, fehlt = an)
static const char *const kImuSwitchFile = "imu_schalter.txt";
static int g_imu_sw_fd = -1;
static std::string imu_switch_path() { return exe_dir() + "/" + kImuSwitchFile; }
static bool imu_switch_read() {
  FILE *f = fopen(imu_switch_path().c_str(), "r");
  if (!f) return true;
  int c = fgetc(f);
  fclose(f);
  return c != '0';
}
static void imu_switch_open() {  // vor der Matrix oeffnen (siehe open_last_for_write)
  g_imu_sw_fd = open(imu_switch_path().c_str(), O_WRONLY | O_CREAT, 0644);
  if (g_imu_sw_fd < 0) return;
  struct stat ds;
  if (stat(exe_dir().c_str(), &ds) == 0) (void)!fchown(g_imu_sw_fd, ds.st_uid, ds.st_gid);
}
static void imu_switch_save(bool on) {
  if (g_imu_sw_fd < 0) return;
  const char t[2] = {on ? '1' : '0', '\n'};
  if (pwrite(g_imu_sw_fd, t, 2, 0) == 2) (void)!ftruncate(g_imu_sw_fd, 2);
}

// ---- IMU (MPU6050): Kalibrierdatei neben dem Programm, Kalibrierung und Livetest
static const char *const kImuCalFile = "imu_kalibrierung.txt";
static std::string imu_cal_path() { return exe_dir() + "/" + kImuCalFile; }
static bool imu_load_cal(imu::Calibration &cal) {
  FILE *f = fopen(imu_cal_path().c_str(), "r");
  if (!f) return false;
  std::string t;
  char buf[256];
  while (fgets(buf, sizeof buf, f)) t += buf;
  fclose(f);
  return imu::calibration_from_text(t, cal);
}
// Mittelwert von `seconds` Sekunden Messung (100 Hz). false, wenn der Sensor nicht antwortet oder nicht ruhig liegt.
static bool imu_collect(imu::Mpu6050 &dev, double seconds, float mean[3], float &spread) {
  double sum[3] = {0, 0, 0}, sq[3] = {0, 0, 0};
  int n = 0;
  const auto t_end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
  while (std::chrono::steady_clock::now() < t_end) {
    float a[3];
    if (!dev.read_accel(a)) return false;
    for (int i = 0; i < 3; i++) { sum[i] += a[i]; sq[i] += (double)a[i] * a[i]; }
    n++;
    usleep(10000);
  }
  if (n < 20) return false;
  spread = 0;
  for (int i = 0; i < 3; i++) {
    mean[i] = (float)(sum[i] / n);
    spread = std::max(spread, (float)std::sqrt(std::max(0.0, sq[i] / n - (sum[i] / n) * (sum[i] / n))));
  }
  return true;
}
static void imu_wait_enter(const char *text) {
  printf("\n%s\nDann Enter druecken ...", text);
  fflush(stdout);
  char buf[64];
  if (!fgets(buf, sizeof buf, stdin)) exit(1);
}
static int run_imu_calibrate(int bus, int addr) {
  imu::Mpu6050 dev;
  std::string err;
  if (!dev.open(bus, addr, err)) { fprintf(stderr, "IMU: %s\n", err.c_str()); return 1; }
  printf("MPU6050 gefunden (Kennung 0x%02X%s).\n", dev.who_am_i(), dev.known_id() ? "" : ", unbekannt, versuche es trotzdem");
  const char up_letter = (char)('A' + pi_layout::chain.upper[0]), low_letter = (char)('A' + pi_layout::chain.lower[0]);
  float m[2][3];
  for (int pose = 0; pose < 2; pose++) {
    for (;;) {
      char text[400];
      if (pose == 0) snprintf(text, sizeof text, "Lage 1: Wuerfel auf die Ecke stellen wie im Betrieb (die Raumdiagonale zeigt nach oben) und ruhig halten.");
      else snprintf(text, sizeof text, "Lage 2: Wuerfel auf den Tisch legen, sodass das Panel %c nach OBEN zeigt (er liegt dann auf Panel %c) und ruhig halten.", up_letter, low_letter);
      imu_wait_enter(text);
      float spread = 0;
      if (!imu_collect(dev, 2.0, m[pose], spread)) { printf("Sensor antwortet nicht mehr, Abbruch.\n"); return 1; }
      const float g = imu::len3(m[pose]);
      printf("Messung: (%.3f, %.3f, %.3f) g, Betrag %.3f, Schwankung %.3f g\n", m[pose][0], m[pose][1], m[pose][2], g, spread);
      if (spread > 0.05f) { printf("Zu unruhig, bitte ruhig halten und wiederholen.\n"); continue; }
      if (g < 0.85f || g > 1.15f) { printf("Der Betrag sollte etwa 1 g sein (jetzt %.3f). Sensor defekt oder anderer Bereich? Wiederholen.\n", g); continue; }
      break;
    }
  }
  imu::Calibration cal;
  float angle_err = 0;
  if (!imu::solve_calibration(m[0], m[1], cal, err, &angle_err)) { fprintf(stderr, "Kalibrierung fehlgeschlagen: %s\n", err.c_str()); return 1; }
  const std::string path = imu_cal_path();
  FILE *f = fopen(path.c_str(), "w");
  if (!f) { fprintf(stderr, "Kann %s nicht schreiben\n", path.c_str()); return 1; }
  fputs(imu::calibration_to_text(cal).c_str(), f);
  fclose(f);
  printf("\nKalibrierung gespeichert (%s). Winkelabweichung der Lagen: %.1f Grad (klein ist gut).\n", path.c_str(), angle_err);
  printf("Pruefen: ./pi_cube --imu-test (Wuerfel auf der Ecke: down ist etwa -0.58 -0.58 -0.58)\n");
  return 0;
}
static int run_imu_test(int bus, int addr, int seconds) {
  imu::Calibration cal;
  const bool have = imu_load_cal(cal);
  printf(have ? "Kalibrierung geladen.\n" : "Keine Kalibrierung gefunden (%s): Sensorachsen = Wuerfelachsen. ./pi_cube --imu-calibrate\n", imu_cal_path().c_str());
  imu::Reader rd(cal);
  std::string err;
  if (!rd.start(bus, addr, false, err)) { fprintf(stderr, "IMU: %s\n", err.c_str()); return 1; }
  printf("Kennung 0x%02X. %d Sekunden, 5 Zeilen pro Sekunde. In Ruhe auf der Ecke: down = (-0.58, -0.58, -0.58), Betrag 1.0.\n", rd.device().who_am_i(), seconds);
  printf("%8s %8s %8s | %8s %8s %8s | %6s %6s\n", "Sensor x", "y", "z (g)", "down x", "y", "z", "Betrag", "shake");
  for (int i = 0; i < seconds * 5; i++) {
    usleep(200000);
    if (!rd.healthy()) { printf("Sensor liefert keine Werte mehr.\n"); return 1; }
    const imu::Reading r = rd.get();
    printf("%8.3f %8.3f %8.3f | %8.3f %8.3f %8.3f | %6.3f %6.2f\n", r.raw[0], r.raw[1], r.raw[2], r.down[0], r.down[1], r.down[2], imu::len3(r.down), r.shake);
  }
  return 0;
}


static void usage() {
  printf(
      "Aufruf: sudo ./pi_cube [--anim NAME|all] [--seconds N] [--panel N] [--six|--six-2x3|--six-1x6] [--gl [--shader NAME|all]] [--web [--web-port N]] [--pace] [--fps N] [--bench] [--list] [--led-...]\n"
      "  --copy-threads N  Kopieren ins Panelbild auf N Threads verteilen (1..4, Standard 1; mehr Threads sparen Rechenzeit, lassen aber die Panels unregelmaessig flimmern)\n"
      "  --pace         Zeilentakt (hzeller-Patch): gleichmaessige Helligkeit, setzt --led-limit-refresh=80, falls nicht angegeben\n"
      "  --anim NAME    Animation (Standard: die zuletzt gelaufene, sonst tesserakt), all = alle nacheinander\n"
      "  --favoriten    der automatische Wechsel (--seconds N, bei --web auch am Handy einstellbar) laeuft nur durch die Favoriten (Liste kFav im Quelltext)\n"
      "  --seconds N    bei --anim all: Sekunden je Animation (Standard 20)\n"
      "  --panel N      Ein-Panel-Betrieb: welchen Block 0..5 des Bildes zeigen (Standard 0 = Panel A)\n"
      "  --six          6 Panels als 3 parallele Ketten zu je 2 Panels (Triple Bonnet)\n"
      "  --six-2x3      6 Panels als 2 parallele Ketten zu je 3 Panels\n"
      "  --six-1x6      6 Panels in einer Kette an einem Port (nur zum Aufbauen/Ausrichten, ca. 30 Hz)\n"
      "  --gl           statt der CPU-Animationen einen OpenGL-Shader rendern (EGL ohne Fenster; Build mit GL=1)\n"
      "  --shader NAME  Shader fuer --gl (Standard plasma, all = alle nacheinander, --list zeigt die Namen)\n"
      "  --test         Testmuster fuer die Inbetriebnahme der Panels (alle nacheinander, --seconds N je Muster; --list zeigt die Namen)\n"
      "  --dry          Trockenlauf: alles wie sonst, aber ohne Matrix/GPIO (auch ohne root, zum Testen der Webseite)\n"
      "  --web          Handy-Bedienung: Webseite im WLAN (Standard Port 80), Animationen und Shader auswaehlbar\n"
      "  --web-port N   anderer Port fuer --web (z. B. 8080 ohne root)\n"
      "  --ha-port N    Port der Home-Assistant-Schnittstelle (ESPHome-API, Standard 6053 mit --web); --no-ha schaltet sie ab\n"
      "  --net-status DATEI  beim Start das WLAN-Symbol zeigen, solange DATEI (schreibt cube-net.sh) \"suche\" sagt; verbunden = gruen, hotspot = durchgestrichen;\n"
      "                 danach laeuft die letzte Animation. Fehlt die Datei, startet sofort die Animation.\n"
      "  --fw-status F  Statusdatei des Firmware-Updates (Standard /run/cube/fw_status, leer = ohne): zeigt Prozent und Balken auf dem Wuerfel\n"
      "  --no-startlogo  keine Start-Animation (Logo-Wuerfel und Schriftzug vor dem WLAN-Symbol)\n"
      "  --fps N        Ziel-Bildrate der Berechnung. Standard: im Takt der Panels (jedes Bild genau eine Auffrischung, gleichmaessigster Lauf);\n"
      "                 im Trockenlauf 60. Ein fester Wert wie 60 kann bei ~100 Hz Auffrischung ruckeln, weil Bilder nur zwischen Auffrischungen wechseln.\n"
      "  --audio-udp PORT  Ton per UDP empfangen (Windows-Skript tools/cube_audio.py, 16 kHz mono): Lautstaerke, Baender und Beat fuer die Animationen; Webseite: Karte \"Musik-Eingang\".\n"
      "  --audio-delay MS  Ton so lange zurueckhalten (0..1000), damit das Bild zum Ton passt, wenn der Ton ueber andere Lautsprecher spaeter ankommt\n"
      "  --no-sim       ohne simulierte Bewegung (Schwerkraft fest, kein Schuetteln); Standard: wie beim ESP ohne IMU simuliert, damit\n"
      "                 Wasser, Murmeln, Blitze, Schwarm und Co. leben (die OpenGL-Shader bekommen immer die feste Lage)\n"
      "  --imu          echten Lagesensor MPU6050 (GY-521) benutzen statt der simulierten Bewegung: Kippen und Schuetteln. Bus 0 (GPIO 0/1),\n"
      "                 Adresse 0x68; --imu-bus N, --imu-addr 0x69 aendern das. Vorher einmal: --imu-calibrate (zwei Lagen, speichert\n"
      "                 imu_kalibrierung.txt neben dem Programm). --imu-test zeigt Messwerte live. --imu-gl gibt die Lage auch an die Shader (ausser logo und matrix: feste Lage), --imu-gl-smooth S glaettet sie (Standard 0.8 s).\n"
      "  --imu-debug    alle 2 s Messstatistik des Sensors ausgeben (Ausreisser, Fehler, Zeitaussetzer, Lage der Shader)\n"
      "  --bench        nur Rechenzeit messen, keine Panels\n"
      "  --list         Animationsnamen ausgeben\n"
      "Alle --led-* Optionen der Bibliothek werden durchgereicht.\n");
}

struct Stats {
  double upd = 0, ren = 0, out = 0, blit = 0, worst = 0;  // out = Kopieren + Warten auf den Panel-Takt, blit = nur das Kopieren
  int n = 0;
  void add(double u, double r, double o, double b, double tot) { upd += u; ren += r; out += o; blit += b; worst = std::max(worst, tot); n++; }
  void reset() { *this = Stats(); }
};

static double ms_since(Clock::time_point t0) { return std::chrono::duration<double, std::milli>(Clock::now() - t0).count(); }

// Zeit fuer update() in ganzen Millisekunden, der Rest bleibt im Zaehler (wie ein ganzzahliger Zeitgeber auf dem ESP, nur ohne Drift)
struct Ticker {
  Clock::time_point last = Clock::now();
  double rest_us = 0;
  uint32_t next_ms() {
    auto now = Clock::now();
    rest_us += std::chrono::duration<double, std::micro>(now - last).count();
    last = now;
    uint32_t ms = (uint32_t)(rest_us / 1000.0);
    rest_us -= ms * 1000.0;
    return ms;
  }
};

#ifdef PI_GL
// GL-Zeiten ohne Panels: zeichnen, zuruecklesen, in die Leinwand kopieren (wie spaeter im Betrieb)
static int run_gl_bench(pimap::Mode mode, int panel) {
  glcube::Renderer gl;
  std::string err;
  if (!gl.init(pi_layout::blocks, err)) { fprintf(stderr, "GL-Start fehlgeschlagen: %s\n", err.c_str()); return 1; }
  printf("%s\n", gl.info().c_str());
  static cube::Frame frame;
  static std::vector<uint8_t> canvas(192 * 192 * 3);
  pimap::Place pl[6];
  const int np = pimap::make_places(mode, panel, pl);
  const int cw = pimap::geometry(mode).w;
  cube::Inputs in{};
  // 200 Zeitpunkte ueber 0..40 s (so laufen auch lange Phasen durch), Mittel und Maximum je Shader
  const int kSamples = 200;
  const float kStep = 0.2f;
  printf("%-15s %9s %9s %9s %9s %9s %9s %8s   (%d Zeitpunkte von 0 bis %.0f s, ms)\n", "Shader", "zeichn.", "zeichn.", "lesen", "kopieren", "gesamt", "gesamt", "Maximum", kSamples,
         kSamples * kStep);
  printf("%-15s %9s %9s %9s %9s %9s %9s %8s\n", "", "Mittel", "Maximum", "", "", "Mittel", "Maximum", "bei s");
  for (const auto &nm : glcube::shader_names()) {
    if (!gl.use_shader(nm, err)) { printf("%-15s %s\n", nm.c_str(), err.c_str()); continue; }
    gl.render(0, in, frame);
    double d = 0, r = 0, c = 0, dmax = 0, tmax = 0, tot_max = 0;
    for (int i = 0; i < kSamples; i++) {
      glcube::Timing tm;
      gl.render(i * kStep, in, frame, &tm);
      auto t0 = Clock::now();
      pimap::blit(frame, pl, np, [&](int x, int y, uint8_t R, uint8_t G, uint8_t B) {
        uint8_t *p = &canvas[((size_t)y * cw + x) * 3];
        p[0] = R; p[1] = G; p[2] = B;
      });
      const double cc = ms_since(t0);
      d += tm.draw_ms; r += tm.read_ms; c += cc;
      dmax = std::max(dmax, tm.draw_ms);
      if (tm.draw_ms + tm.read_ms + cc > tot_max) { tot_max = tm.draw_ms + tm.read_ms + cc; tmax = i * kStep; }
    }
    printf("%-15s %9.2f %9.2f %9.2f %9.2f %9.2f %9.2f %8.1f\n", nm.c_str(), d / kSamples, dmax, r / kSamples, c / kSamples, (d + r + c) / kSamples, tot_max, tmax);
  }
  printf("Hinweis: \"kopieren\" ist hier nur ein Trockenkopieren; im Betrieb kommen rund 3 ms fuer das Schreiben in den Panel-Puffer dazu (Lesen im Betrieb ca. 2,3 ms).\n");
  return 0;
}
#endif

static int run_bench(const std::vector<std::string> &names, pimap::Mode mode, int panel) {
  static cube::Frame frame;
  static std::vector<uint8_t> canvas(192 * 192 * 3);
  pimap::Place pl[6];
  const int np = pimap::make_places(mode, panel, pl);
  const int cw = pimap::geometry(mode).w;
  printf("%-16s %10s %10s %10s   (Mittel ueber 300 Bilder, bild: 800; update/render/Kopieren in ms)\n", "Animation", "update", "render", "kopieren");
  for (const auto &nm0 : names) {
   const bool is_bild = nm0 == "bild";
   if (is_bild && cube::bild::store().count() == 0) printf("bild: keine eigenen Bilder im Ordner, Messung zeigt nur ein leeres Bild\n");
   for (int mv = 0; mv < (is_bild ? cube::bild::kMvCount : 1); mv++) {
    const std::string nm = is_bild ? std::string("bild/") + cube::bild::mv_name(mv) : nm0;
    auto a = make_anim(nm0);
    if (!a) continue;
    if (is_bild) a->update(16);   // erstes Update laedt das Bild und setzt dessen Effekt zurueck, erst danach erzwingen
    if (is_bild) { if (auto *ba = dynamic_cast<cube::bild::BildAnim *>(a.get())) ba->force_motion(mv); }
    double u = 0, r = 0, o = 0;
    cube::Inputs in{};
    cube::MotionSim msim(3);
    const int N = is_bild ? 800 : 300;   // bild: ein ganzer Ablauf (Staub 11 s) soll in die Messung fallen
    double rmax = 0;
    for (int i = 0; i < N; i++) {
      msim.step(0.016f);
      for (int k = 0; k < 3; k++) in.down[k] = msim.down()[k];
      in.shake = msim.shake();
      auto t0 = Clock::now();
      a->set_inputs(in);
      a->update(16);
      auto t1 = Clock::now();
      a->render(frame);
      auto t2 = Clock::now();
      pimap::blit(frame, pl, np, [&](int x, int y, uint8_t R, uint8_t G, uint8_t B) {
        uint8_t *p = &canvas[((size_t)y * cw + x) * 3];
        p[0] = R; p[1] = G; p[2] = B;
      });
      auto t3 = Clock::now();
      u += std::chrono::duration<double, std::milli>(t1 - t0).count();
      r += std::chrono::duration<double, std::milli>(t2 - t1).count();
      rmax = std::max(rmax, std::chrono::duration<double, std::milli>(t2 - t1).count());
      o += std::chrono::duration<double, std::milli>(t3 - t2).count();
    }
    printf("%-16s %10.3f %10.3f %10.3f", nm.c_str(), u / N, r / N, o / N);
    if (is_bild) printf("   (render max %.2f)", rmax);
    printf("\n");
   }
  }
  return 0;
}

int main(int argc, char **argv) {
  setvbuf(stdout, nullptr, _IOLBF, 0);
  printf("pi_cube Build 24.12. IMU-Diagnose (%s %s)\n", __DATE__, __TIME__);  // Meldungen sofort ins Journal (sonst erscheinen sie erst nach Minuten)
  std::string anim = "tesserakt";
  bool anim_given = false, shader_given = false, pace = false;
  int copy_threads = 1;   // mehrere Threads lassen die Panels unregelmaessig flimmern (gemessen 22.12.), daher Standard 1
  int seconds = 20, panel = 0, fps = 0;  // fps 0 = im Takt der Panels (SwapOnVSync bremst), im Trockenlauf 60
  pimap::Mode mode = pimap::Mode::Single;
  bool fav_on = false;
  bool no_startlogo = false, no_sim = false, bench = false, list = false, use_gl = false, dry = false, test_on = false, web_on = false, seconds_given = false;
  int web_port = 80;
  int ha_port = 6053;   // Home-Assistant-Schnittstelle (ESPHome native API), mit --web; 0 = aus
  int audio_port = 0, audio_delay_ms = 0;  // --audio-udp, --audio-delay
  std::string fw_file = "/run/cube/fw_status";  // --fw-status: Zustand des Firmware-Updates (leer = ohne)
  std::string net_file;  // --net-status
  bool no_pad = false, imu_on = false, imu_cal_mode = false, imu_test_mode = false, imu_gl = false;
  bool imu_debug = false;
  float imu_gl_tau = 0.8f;  // Glaettung der Lage fuer die Shader (Zeitkonstante in s)
  int imu_bus = 0, imu_addr = 0x68;
  std::string shader = "plasma";
  std::vector<char *> rest;  // alles, was die Matrix-Bibliothek bekommt
  rest.push_back(argv[0]);
  for (int i = 1; i < argc; i++) {
    const char *a = argv[i];
    auto need = [&](const char *name) -> const char * {
      if (i + 1 >= argc) { fprintf(stderr, "%s braucht einen Wert\n", name); exit(2); }
      return argv[++i];
    };
    if (!strcmp(a, "--anim")) { anim = need(a); anim_given = true; }
    else if (!strcmp(a, "--favoriten")) fav_on = true;
    else if (!strcmp(a, "--seconds")) { seconds = std::max(1, atoi(need(a))); seconds_given = true; }
    else if (!strcmp(a, "--dry")) dry = true;
    else if (!strcmp(a, "--test")) test_on = true;
    else if (!strcmp(a, "--web")) web_on = true;
    else if (!strcmp(a, "--ha-port")) ha_port = atoi(need(a));
    else if (!strcmp(a, "--no-ha")) ha_port = 0;
    else if (!strcmp(a, "--web-port")) { web_on = true; web_port = atoi(need(a)); }
    else if (!strcmp(a, "--net-status")) net_file = need(a);
    else if (!strcmp(a, "--fw-status")) fw_file = need(a);
    else if (!strcmp(a, "--no-startlogo")) no_startlogo = true;
    else if (!strcmp(a, "--audio-udp")) audio_port = atoi(need(a));
    else if (!strcmp(a, "--audio-delay")) audio_delay_ms = atoi(need(a));
    else if (!strcmp(a, "--panel")) panel = atoi(need(a));
    else if (!strcmp(a, "--fps")) fps = std::max(1, atoi(need(a)));
    else if (!strcmp(a, "--six")) mode = pimap::Mode::Six3x2;
    else if (!strcmp(a, "--six-2x3")) mode = pimap::Mode::Six2x3;
    else if (!strcmp(a, "--six-1x6")) mode = pimap::Mode::Six1x6;
    else if (!strcmp(a, "--gl")) use_gl = true;
    else if (!strcmp(a, "--shader")) { shader = need(a); shader_given = true; }
    else if (!strcmp(a, "--pace")) pace = true;
    else if (!strcmp(a, "--copy-threads")) copy_threads = std::min(4, std::max(1, atoi(need(a))));
    else if (!strcmp(a, "--no-sim")) no_sim = true;
    else if (!strcmp(a, "--no-pad")) no_pad = true;
    else if (!strcmp(a, "--imu")) imu_on = true;
    else if (!strcmp(a, "--imu-calibrate")) imu_cal_mode = true;
    else if (!strcmp(a, "--imu-test")) imu_test_mode = true;
    else if (!strcmp(a, "--imu-gl")) imu_gl = true;
    else if (!strcmp(a, "--imu-debug")) imu_debug = true;
    else if (!strcmp(a, "--imu-gl-smooth")) imu_gl_tau = std::max(0.02f, (float)atof(need(a)));
    else if (!strcmp(a, "--imu-bus")) imu_bus = atoi(need(a));
    else if (!strcmp(a, "--imu-addr")) imu_addr = (int)strtol(need(a), nullptr, 0);
    else if (!strcmp(a, "--bench")) bench = true;
    else if (!strcmp(a, "--list")) list = true;
    else if (!strcmp(a, "-h") || !strcmp(a, "--help")) { usage(); return 0; }
    else rest.push_back(argv[i]);
  }
  if (pace) {
    // Zeilentakt (--led-limit-refresh-per-row, patches/hzeller-row-pacing.patch in der hzeller-Bibliothek): jede Zeile bekommt einen festen
    // Zeitslot, die Wartezeit des Refresh-Limits wird auf alle Zeilen verteilt statt als eine Dunkelpause am Bildende.
    bool has_limit = false;
    for (char *r : rest) if (!strncmp(r, "--led-limit-refresh", 19)) has_limit = true;
    static char per_row_arg[] = "--led-limit-refresh-per-row";
    static char limit_arg[] = "--led-limit-refresh=80";  // muss ueber der langsamsten Bilddauer liegen (hier ca. 11,7 ms = 85 Hz)
    rest.push_back(per_row_arg);
    if (!has_limit) rest.push_back(limit_arg);
    printf("Zeilentakt an (%s). Braucht die gepatchte Bibliothek, siehe README.\n", has_limit ? "eigenes --led-limit-refresh" : "--led-limit-refresh=80");
  }
  if (imu_cal_mode) return run_imu_calibrate(imu_bus, imu_addr);
  if (imu_test_mode) return run_imu_test(imu_bus, imu_addr, seconds_given ? seconds : 15);
  if (fps == 0 && dry) fps = 60;
  if (panel < 0 || panel >= cube::FACES) { fprintf(stderr, "--panel muss 0..5 sein\n"); return 2; }

  // ohne --anim: die zuletzt gelaufene Animation (CPU-Animation hier, OpenGL-Shader unten beim Suchen des Startpunkts)
  std::string last_name;
  bool last_gl = false, resume = false;
  if (!anim_given && !test_on && !bench && !list && read_last(last_name, last_gl)) {
    if (!last_gl && (!use_gl || web_on || fav_on) && make_anim(last_name)) { anim = last_name; resume = true; }  // mit --web --gl stehen CPU-Animationen und Shader in der Liste
    else if (last_gl && use_gl) resume = true;
  }
  std::vector<std::string> names;
  if (test_on) for (const auto &t : pitest::names()) names.push_back("test-" + t);
  else if (anim == "all") for (const char *n : kAll) names.push_back(n);
  else names.push_back(anim);
  if (list) {
    for (const char *n : kAll) printf("%s\n", n);
    for (const char *n : kClocks) printf("%s\n", n);
    printf("kalibrierbild   (nur einzeln: --anim kalibrierbild)\n");
    printf("# Testmuster zur Inbetriebnahme (--test alle, einzeln --anim test-NAME):\n");
    for (const auto &t : pitest::names()) printf("test-%-10s %s\n", t.c_str(), pitest::about(t));
#ifdef PI_GL
    printf("# OpenGL-Shader (--gl --shader NAME):\n");
    for (const auto &n : glcube::shader_names()) printf("# %s\n", n.c_str());
#endif
    printf("# brauchen Eingaben (Uhr, Wetter, Sport ...), hier ohne Daten:\n");
    for (const char *n : kNeedInput) printf("# %s\n", n);
    return 0;
  }
  for (const auto &n : names)
    if (!make_anim(n)) { fprintf(stderr, "Unbekannte Animation '%s' (--list zeigt die Namen)\n", n.c_str()); return 2; }
#ifdef PI_GL
  if (use_gl && bench) return run_gl_bench(mode, panel);
#else
  if (use_gl) { fprintf(stderr, "Dieses Programm wurde ohne OpenGL gebaut (make GL=1 und Pakete libegl-dev libgles-dev).\n"); return 2; }
#endif
  if (bench) {
    cube::bild::store().set_dir(exe_dir() + "/bilder", exe_dir());   // fuer die Messung von "bild" (Bench lief bisher mit leerem Bildspeicher)
    return run_bench(names, mode, panel);
  }

  // Eintraege, die ausgewaehlt werden koennen: CPU-Animationen (Name) und OpenGL-Shader
  struct Entry { std::string label, name; bool gl; };
  std::vector<Entry> entries;
  bool gl_ok = false;
#ifdef PI_GL
  // OpenGL vor der Matrix starten: die Matrix-Bibliothek gibt nach dem Start die Root-Rechte ab, der Zugriff auf /dev/dri braucht sie
  glcube::Renderer gl;
  if (use_gl || web_on || fav_on) {
    std::string err;
    if (gl.init(pi_layout::blocks, err)) {
      gl_ok = true;
      printf("%s\n", gl.info().c_str());
    } else if (use_gl && !web_on && !fav_on) {
      fprintf(stderr, "GL-Start fehlgeschlagen: %s\n", err.c_str());
      return 1;
    } else {
      fprintf(stderr, "Hinweis: OpenGL nicht verfuegbar (%s), nur CPU-Animationen.\n", err.c_str());
    }
  }
#endif
  if (web_on || fav_on) {  // --favoriten ohne --web: dieselbe gemischte Liste (CPU + Shader), nur eben ohne Webseite
    for (const char *n : kAll) entries.push_back({n, n, false});
    for (const char *n : kClocks) entries.push_back({n, n, false});
    entries.push_back({"kalibrierbild", "kalibrierbild", false});
    for (const auto &t : pitest::names()) entries.push_back({"test: " + t, "test-" + t, false});
#ifdef PI_GL
    if (gl_ok)
      for (const auto &n : glcube::shader_names()) entries.push_back({"gl: " + n, n, true});
#endif
  } else if (use_gl) {
#ifdef PI_GL
    if (shader == "all") {
      for (const auto &n : glcube::shader_names())
        if (n.size() < 9 || n.compare(n.size() - 9, 9, "-original") != 0) entries.push_back({n, n, true});  // die -original-Shader nur zum Vergleichen
    }
    else entries.push_back({shader, shader, true});
#endif
  } else {
    for (const auto &n : names) entries.push_back({n, n, false});
  }
  size_t start_idx = 0;
  {
    bool want_gl = use_gl && shader != "all";
    if ((web_on || fav_on) && anim_given && !shader_given) want_gl = false;  // --web --gl --anim NAME: die genannte CPU-Animation starten, nicht den Standard-Shader
    if (resume && !last_gl) want_gl = false;  // zuletzt lief eine CPU-Animation (anim steht schon auf ihrem Namen)
    const std::string want = want_gl ? shader : anim;
    for (size_t k = 0; k < entries.size(); k++)
      if (entries[k].name == want && entries[k].gl == want_gl) start_idx = k;
    if (resume && last_gl)  // zuletzt lief ein Shader: nur wenn die Liste ihn enthaelt (--web mit OpenGL)
      for (size_t k = 0; k < entries.size(); k++)
        if (entries[k].gl && entries[k].name == last_name) start_idx = k;
    if (resume) printf("Letzte Animation wieder aufgenommen: %s%s\n", last_gl ? "Shader " : "", last_name.c_str());
  }

  // Favoriten: Indizes in `entries` (nur was es gibt: Shader nur mit OpenGL)
  std::vector<size_t> fav_idx;
  if (fav_on) {
    for (const Fav &f : kFav)
      for (size_t k = 0; k < entries.size(); k++)
        if (entries[k].name == f.name && entries[k].gl == f.gl) { fav_idx.push_back(k); break; }
    if (fav_idx.empty()) { fprintf(stderr, "--favoriten: keine Favoriten verfuegbar, ignoriert\n"); fav_on = false; }
    else {
      printf("Favoriten: %zu Eintraege\n", fav_idx.size());
      if (!anim_given && !resume) start_idx = fav_idx[0];
    }
  }
  auto next_entry0 = [&](size_t c) -> size_t {
    if (!fav_on) return c + 1;
    for (size_t k : fav_idx) if (k > c) return k;
    return fav_idx[0];
  };
  // der automatische Wechsel ueberspringt "bild", solange keine eigenen Bilder gespeichert sind
  auto next_entry = [&](size_t c) -> size_t {
    size_t n = next_entry0(c);
    // ebenso "timer", solange kein Timer laeuft (die Anzeige ist dann leer)
    auto skip = [&](size_t k) {
      if (entries.empty()) return false;
      const std::string &nm = entries[k % entries.size()].name;
      return (nm == "bild" && cube::bild::store().count() == 0) || (nm == "timer" && !cube::alarm_hub().timer().active);
    };
    for (int g = 0; g < 4 && skip(n); g++) n = next_entry0(n);
    return n;
  };

  // Webserver auch vor der Matrix binden (Port 80 braucht root, das die Bibliothek gleich abgibt)
  piweb::Server web;
  cube::ha::Server ha_server;
  if (web_on) {
    std::vector<std::string> labels;
    for (const auto &e : entries) labels.push_back(e.label);
    std::string err;
    if (!net_file.empty()) web.set_net_dir(net_file.find('/') == std::string::npos ? "." : net_file.substr(0, net_file.rfind('/')));  // WLAN-Seite (/wlan) liest dort die Dateien von cube-net.sh
    if (!fw_file.empty()) {  // Firmware-Seite (/firmware): cube-update.sh liegt im Arbeitsordner (Dienst: WorkingDirectory)
      char cwd[1024];
      if (getcwd(cwd, sizeof cwd)) web.set_fw(fw_file, std::string(cwd) + "/cube-update.sh", "/var/tmp/cube-fw");
    }
    {
      char cwd2[1024];
      if (getcwd(cwd2, sizeof cwd2)) web.set_pad(std::string(cwd2) + "/cube-pad.sh", net_file.empty() ? "" : (net_file.find('/') == std::string::npos ? "." : net_file.substr(0, net_file.rfind('/'))));  // Seite /controller
    }
    web.set_power("/bin/systemctl", "poweroff", "reboot");   // Knoepfe "Herunterfahren"/"Neustart" auf /firmware (der Dienst laeuft als root)
    if (!web.start(web_port, labels, err)) { fprintf(stderr, "Webserver: %s\n", err.c_str()); return 1; }
    const std::string ip = piweb::local_ip();
    printf("Handy-Bedienung: http://%s%s\n", ip.empty() ? "<Adresse des Pi>" : ip.c_str(), web_port == 80 ? "" : (":" + std::to_string(web_port)).c_str());
    if (ha_port > 0) {   // Home Assistant: Wuerfel als ESPHome-Geraet (Licht, Animation, Nachtruhe, Timer ...)
      cube::ha::Bridge hb;
      hb.state = [&web]() {
        cube::ha::State st;
        int a = 0, b = 0;
        web.snapshot(a, b);
        cube::AlarmHub &hub = cube::alarm_hub();
        st.anim = a;
        st.bright = b;
        st.on = !hub.blank();
        const cube::PlanEntry p6 = hub.plan(6), p7 = hub.plan(7);
        st.night = p6.on && p7.on;
        const cube::TimerSnap ts = hub.timer();
        st.timer_min = ts.active ? (int)std::ceil(ts.left_s / 60.0) : 0;
        st.ring = hub.ring().on;
        return st;
      };
      hb.inject = [&web](const cube::WebCmd &c) { web.inject(c); };
      std::string herr;
      if (!ha_server.start(ha_port, labels, hb, herr)) fprintf(stderr, "Home-Assistant-Schnittstelle: %s (Rest laeuft weiter)\n", herr.c_str());
      else {
        printf("Home Assistant: ESPHome-Geraet auf Port %d (Integration ESPHome, Adresse %s)%s\n", ha_port, ip.empty() ? "<Adresse des Pi>" : ip.c_str(),
               ha_server.write_avahi_service() ? ", mDNS-Eintrag da" : "");
      }
    }
  }

  // Controller (Bluetooth/USB-Gamepad): Leser-Thread, findet auch spaeter verbundene Geraete (Spiele und Navigation mit Start/Select)
  std::unique_ptr<pad::Reader> pad_reader;
  if (!no_pad && !test_on) {
    pad_reader.reset(new pad::Reader);
    pad_reader->start();
  }
  int pad_frame = 0;

  // IMU vor der Matrix oeffnen (die Bibliothek gibt gleich die Root-Rechte ab, das offene Geraet bleibt benutzbar)
  std::unique_ptr<imu::Reader> imu_reader;
  if (imu_on) {
    imu::Calibration cal;
    const bool have_cal = imu_load_cal(cal);
    imu_reader.reset(new imu::Reader(cal));
    std::string err;
    if (imu_reader->start(imu_bus, imu_addr, std::thread::hardware_concurrency() >= 4, err)) {
      printf("IMU: MPU6050 an Bus %d, Adresse 0x%02X (Kennung 0x%02X%s)%s.\n", imu_bus, imu_addr, imu_reader->device().who_am_i(),
             imu_reader->device().known_id() ? "" : ", unbekannt", imu_gl ? ", Lage auch fuer die Shader" : "");
      if (have_cal) printf("IMU-Kalibrierung geladen.\n");
      else printf("IMU: keine Kalibrierung (%s), Sensorachsen = Wuerfelachsen. Einmal ./pi_cube --imu-calibrate.\n", imu_cal_path().c_str());
    } else {
      fprintf(stderr, "IMU: %s. Weiter mit simulierter Bewegung.\n", err.c_str());
      imu_reader.reset();
    }
  }

  bool imu_enabled = imu_switch_read();  // Schalter auf der Webseite (bleibt nach Neustart erhalten)
  if (imu_reader && !imu_enabled) printf("IMU: per Webseite ausgeschaltet (simulierte Bewegung).\n");
  std::unique_ptr<piaudio::UdpAudio> audio;
  if (audio_port > 0) {
    audio.reset(new piaudio::UdpAudio());
    std::string aerr;
    if (audio->start(audio_port, audio_delay_ms, aerr)) printf("Ton: warte auf UDP-Pakete an Port %d (Verzoegerung %d ms).\n", audio_port, audio_delay_ms);
    else { fprintf(stderr, "Ton: %s. Weiter ohne Tonempfang.\n", aerr.c_str()); audio.reset(); }
  }
  imu_switch_open();
  cube::bild::store().set_dir(exe_dir() + "/bilder", exe_dir());  // eigene Bilder (vor der Matrix: Dateien gehoeren dem Besitzer des Programmordners)
  cube::live_cfg().open(exe_dir() + "/uhrwetter.cfg", exe_dir());   // Einstellungen von Uhr und Wetter (Datei vor der Matrix oeffnen, siehe open_last_for_write)
  cube::alarm_hub().open(exe_dir() + "/wecker.cfg", exe_dir());       // Wecker und Sanduhr-Einstellungen (ebenfalls vor der Matrix oeffnen)
  cube::weather_feed().start();                                      // holt das Wetter nur, wenn ein Ort eingestellt ist
  open_last_for_write();  // vor der Matrix: die Bibliothek gibt gleich die Root-Rechte ab, eine offene Datei bleibt beschreibbar

  // ---- Matrix einrichten: 64x64-Panels mit E-Leitung (1/32), FM6126A, Pinbelegung "regular" (siehe PINS.md)
  rgb_matrix::RGBMatrix::Options mo;
  rgb_matrix::RuntimeOptions ro;
  mo.hardware_mapping = "regular";
  mo.rows = 64;
  mo.cols = 64;
  const pimap::Geometry geo = pimap::geometry(mode);
  mo.chain_length = geo.chain;
  mo.parallel = geo.parallel;
  mo.panel_type = "FM6126A";
  mo.brightness = 50;  // vorsichtiger Start, mit --led-brightness=100 hoch
  ro.drop_privileges = 1;
  int rargc = (int)rest.size();
  char **rargv = rest.data();
  if (!rgb_matrix::ParseOptionsFromFlags(&rargc, &rargv, &mo, &ro)) { usage(); return 2; }
  if (rargc > 1) { fprintf(stderr, "Unbekannte Option: %s\n", rargv[1]); usage(); return 2; }
  std::unique_ptr<rgb_matrix::RGBMatrix> matrix;
  rgb_matrix::FrameCanvas *canvas = nullptr;
  const int cw = geo.w, ch = geo.h;
  std::vector<uint8_t> dummy_canvas;  // Trockenlauf: Pixel landen hier statt auf den Panels
  if (dry) {
    dummy_canvas.assign((size_t)cw * ch * 3, 0);
    printf("Trockenlauf: keine Panels, keine GPIO-Zugriffe.\n");
  } else {
    matrix.reset(rgb_matrix::RGBMatrix::CreateFromOptions(mo, ro));
    if (!matrix) { fprintf(stderr, "Matrix konnte nicht gestartet werden (root? Pi? Sound abgeschaltet?)\n"); return 1; }
    canvas = matrix->CreateFrameCanvas();
    if (canvas->width() != cw || canvas->height() != ch) {
      fprintf(stderr, "Leinwand ist %dx%d, erwartet %dx%d (--led-chain/--led-parallel veraendert?)\n", canvas->width(), canvas->height(), cw, ch);
      return 1;
    }
  }
  signal(SIGINT, on_signal);
  signal(SIGTERM, on_signal);
  pimap::Place pl[6];
  const int np = pimap::make_places(mode, panel, pl);
  const char *mname = mode == pimap::Mode::Six3x2 ? "6 Panels (3 Ketten zu 2)" : (mode == pimap::Mode::Six2x3 ? "6 Panels (2 Ketten zu 3)" : (mode == pimap::Mode::Six1x6 ? "6 Panels (1 Kette zu 6)" : ""));
  printf("Leinwand %dx%d, %s, Ziel %s. Strg+C beendet.\n", cw, ch, mode == pimap::Mode::Single ? ("Panel-Block " + std::to_string(panel)).c_str() : mname,
         fps > 0 ? (std::to_string(fps) + " Bilder/s").c_str() : "im Takt der Panels");

  // Kopieren in mehreren Threads (jeder eigene Spalten der Leinwand); Kern 3 bleibt dem Refresh-Thread der Bibliothek
  CopyPool copier(cw, copy_threads, std::thread::hardware_concurrency() >= 4);
  printf("Kopieren in %d Thread%s.\n", copier.parts(), copier.parts() == 1 ? "" : "s");

  static cube::Frame frame;
  cube::Inputs in{};          // fuer die CPU-Animationen (simulierte Bewegung, solange kein IMU da ist)
  const float kRestDown[3] = {-0.57735027f, -0.57735027f, -0.57735027f};  // Ruhelage: Wuerfel steht auf der Ecke
  double imu_dbg_t = 0;
  float gl_shake_sm = 0.0f;  // geglaettete, abgeschwaechte Schuettelstaerke fuer die Shader
  float gl_sm[3] = {-0.57735027f, -0.57735027f, -0.57735027f};  // geglaettete Lage fuer die Shader (--imu-gl)
  cube::Inputs in_gl{};        // fuer die Shader: feste Lage (Wuerfel steht auf der Ecke), mit --imu-gl die echte Lage
  cube::MotionSim motion((uint32_t)Clock::now().time_since_epoch().count());
  bool imu_was_ok = false;
  size_t cur = 0;
  int timer_prev = -1;  // Anzeige vor dem Timer-Start (wird nach dem Quittieren wieder gewaehlt)
  cube::AlarmOverlay alarm_overlay(pi_layout::blocks);
  std::unique_ptr<cube::Animation> a;
  bool cur_gl = false;
  cube::AutoCycle autocycle;
  autocycle.set(web_on ? (seconds_given ? seconds : (fav_on ? 30 : 0)) : (entries.size() > 1 ? seconds : 0));  // --favoriten mit --web ohne --seconds: 30 s
  auto select = [&](size_t idx) {
    cur = idx % entries.size();
    const Entry &e = entries[cur];
    if (e.gl) {
#ifdef PI_GL
      std::string err;
      if (gl.use_shader(e.name, err)) cur_gl = true;
      else fprintf(stderr, "%s\n", err.c_str());
#endif
    } else {
      cur_gl = false;
      a = make_anim(e.name);
    }
    printf("%s: %s\n", e.gl ? "Shader" : "Animation", e.name.c_str());
    save_last(e.name, e.gl);
    autocycle.reset();
  };
  // Netzstatus-Vorspann: WLAN-Symbol, bis cube-net.sh Verbunden oder Hotspot meldet; danach die gewaehlte Animation
  struct NetFile { const char *word; int state; };
  static const NetFile kNetWords[] = {{"suche", cube::NetStatus::Searching}, {"verbunden", cube::NetStatus::Connected}, {"hotspot", cube::NetStatus::Hotspot}};
  auto read_net = [&](int &state, std::string &info) -> bool {
    FILE *nf = fopen(net_file.c_str(), "r");
    if (!nf) return false;
    char line[256] = "";
    const bool ok = fgets(line, sizeof line, nf) != nullptr;
    fclose(nf);
    if (!ok) return false;
    std::string t(line);
    while (!t.empty() && (t.back() == '\n' || t.back() == '\r' || t.back() == ' ')) t.pop_back();
    for (const auto &w : kNetWords)
      if (t.rfind(w.word, 0) == 0) { state = w.state; info = t; return true; }
    return false;
  };
  bool intro = false;
  cube::NetStatus *netanim = nullptr;
  double intro_t = 0, net_poll_t = 1e9;
  size_t intro_resume = start_idx;  // danach diese Animation (beim Start die gewaehlte, spaeter die gerade laufende)
  float intro_hot_s = 15.0f;         // so lange bleibt das durchgestrichene Symbol stehen (beim Start 15 s, spaeter 8 s)
  bool net_seen = false;
  int net_last = -1;
  // WLAN-Vorspann starten (beim Start nach der Start-Animation, falls --net-status gesetzt ist)
  auto begin_net_intro = [&]() {
    auto ns = std::make_unique<cube::NetStatus>(pi_layout::blocks);
    netanim = ns.get();
    a = std::move(ns);
    cur_gl = false;
    cur = start_idx;
    intro = true;
    intro_t = 0;
    net_poll_t = 1e9;
    printf("Netzstatus-Vorspann (Datei %s).\n", net_file.c_str());
  };
  // Start-Animation: Logo-Wuerfel und Schriftzug, danach WLAN-Symbol (oder gleich die Animation)
  bool logo_phase = false;
  cube::StartLogo *startlogo = nullptr;
  if (!test_on && !no_startlogo) {
    auto lg = std::make_unique<cube::StartLogo>(pi_layout::blocks);
    startlogo = lg.get();
    a = std::move(lg);
    cur_gl = false;
    cur = start_idx;
    logo_phase = true;
    printf("Start-Animation (Logo).\n");
  } else if (!net_file.empty() && !test_on) {
    begin_net_intro();
  } else {
    select(start_idx);
  }
  // Firmware-Update: solange cube-update.sh laeuft (Statusdatei frisch), zeigt der Wuerfel Prozent und Balken
  bool fw_mode = false;
  cube::FwProgress *fwanim = nullptr;
  size_t fw_resume = 0;
  double fw_poll_t = 1e9, fw_end_t = 0;
  int bright = (int)std::lround(mo.brightness * 255.0 / 100.0);  // 0..255 wie auf dem ESP
  bool plan_blank = false;  // Zeitplan: Wuerfel dunkel (jede Bedienung ueber Webseite/App schaltet wieder ein)
  float fps_now = 0;
  int fps_frames = 0;
  auto t_fps = Clock::now();
  const auto t_start = Clock::now();
  auto t_prev = t_start;
  Ticker tick;
  Stats st;
  auto t_stat = Clock::now();
  const double frame_ms = fps > 0 ? 1000.0 / fps : 0.0;
  while (!g_stop) {
    auto t0 = Clock::now();
    const uint32_t dt_ms = (uint32_t)std::chrono::duration_cast<std::chrono::milliseconds>(t0 - t_prev).count();
    t_prev = t0;

    // Auftraege der Webseite
    cube::WebCmd wc;
    const bool got_cmd = web.running() && web.poll(wc);
    if (!fw_file.empty() && !logo_phase && !test_on) {
      fw_poll_t += dt_ms * 0.001;
      if (fw_poll_t >= 0.3) {
        fw_poll_t = 0;
        cube::fw::Status fst;
        double fage = 0;
        const bool have = cube::fw::read_status_file(fw_file, fst, fage);
        if (have && cube::fw::active_now(fst, fage)) {
          if (!fw_mode) {
            fw_mode = true;
            fw_end_t = 0;
            fw_resume = intro ? intro_resume : cur;
            intro = false;
            netanim = nullptr;
            auto fa = std::make_unique<cube::FwProgress>(pi_layout::blocks);
            fwanim = fa.get();
            a = std::move(fa);
            cur_gl = false;
            printf("Firmware-Update: Anzeige an.\n");
            fflush(stdout);
          }
          fwanim->set_status(fst);
        } else if (fw_mode) {
          // Ende: Fehler 10 s, "OK" 4 s zeigen, sonst (abgebrochen/Datei weg) gleich zurueck
          const bool fin = have && (fst.phase == cube::fw::Phase::Error || fst.phase == cube::fw::Phase::Done) && fage < 60;
          if (fin) { fwanim->set_status(fst); fw_end_t += 0.3; }
          if (!fin || fw_end_t >= (fst.phase == cube::fw::Phase::Error ? 10.0 : 4.0)) {
            fw_mode = false;
            fwanim = nullptr;
            select(fw_resume);
            printf("Firmware-Update: Anzeige aus.\n");
            fflush(stdout);
          }
        }
      }
    }
    if (logo_phase) {
      if (got_cmd || startlogo->finished()) {  // Webbefehl oder Ende: weiter mit dem WLAN-Symbol, sonst direkt mit der Animation
        logo_phase = false;
        startlogo = nullptr;
        if (!got_cmd && !net_file.empty()) begin_net_intro();
        else select(intro_resume);
      }
    } else if (fw_mode) {
      // Update laeuft: keine Vorspaenne
    } else if (intro) {
      intro_t += dt_ms * 0.001;
      net_poll_t += dt_ms * 0.001;
      if (net_poll_t >= 0.4) {  // Statusdatei alle 0,4 s lesen
        net_poll_t = 0;
        int ns = 0;
        std::string info;
        if (read_net(ns, info)) {
          net_seen = true;
          netanim->set_state(ns);
          if (ns != net_last) { printf("Netzstatus: %s\n", info.c_str()); net_last = ns; }
        }
      }
      // Ende: Verbunden 4 s, Hotspot 15 s gezeigt; Suche hoechstens 90 s; Datei fehlt nach 8 s = kein cube-net, sofort weiter; Webbefehl beendet den Vorspann
      bool end = got_cmd;
      if (netanim->state() == cube::NetStatus::Connected && netanim->state_seconds() >= 4.0f) end = true;
      if (netanim->state() == cube::NetStatus::Hotspot && netanim->state_seconds() >= intro_hot_s) end = true;
      if (intro_t >= 90.0) end = true;
      if (!net_seen && intro_t >= 8.0) end = true;
      if (end) {
        intro = false;
        netanim = nullptr;
        select(intro_resume);
      }
    } else if (!net_file.empty() && !logo_phase) {
      // nach dem Vorspann: Zustandswechsel (z. B. WLAN ueber die Webseite verbunden) kurz anzeigen, dann zurueck zur Animation
      net_poll_t += dt_ms * 0.001;
      if (net_poll_t >= 2.0) {
        net_poll_t = 0;
        int ns = 0;
        std::string info;
        if (read_net(ns, info) && ns != net_last) {
          net_last = ns;
          printf("Netzstatus: %s\n", info.c_str());
          if (ns != cube::NetStatus::Searching) {
            auto na = std::make_unique<cube::NetStatus>(pi_layout::blocks);
            netanim = na.get();
            netanim->set_state(ns);
            a = std::move(na);
            cur_gl = false;
            intro = true;
            intro_t = 0;
            net_seen = true;
            intro_resume = cur;
            intro_hot_s = 8.0f;
          }
        }
      }
    }
    if (got_cmd && !fw_mode) {
      const size_t n = entries.size();
      if (plan_blank && (wc.anim >= 0 || wc.next || wc.prev || wc.step || wc.bright >= 0)) { plan_blank = false; cube::alarm_hub().set_blank(false); }
      if (wc.anim >= 0) select((size_t)wc.anim);
      if (wc.next) select(cur + (size_t)wc.next);
      if (wc.prev) select(cur + n - ((size_t)wc.prev % n));
      if (wc.step) select(cur);  // "Schritt": die Animation neu starten
      if (wc.bright >= 0) {
        bright = wc.bright;
        int pct = (int)std::lround(bright * 100.0 / 255.0);
        if (bright > 0 && pct < 1) pct = 1;
        if (matrix) matrix->SetBrightness((uint8_t)pct);
      }
      if (wc.auto_s >= 0) autocycle.set(wc.auto_s);
      if (wc.power >= 0) { plan_blank = (wc.power == 0); cube::alarm_hub().set_blank(plan_blank); }   // Licht aus/an (Home Assistant, /api/set?power=)
      if (wc.audio >= 0 && audio) { audio->set_enabled(wc.audio != 0); printf("Ton: per Webseite %s.\n", wc.audio ? "eingeschaltet" : "ausgeschaltet"); fflush(stdout); }
      if (wc.imu >= 0 && imu_reader) {
        imu_enabled = wc.imu != 0;
        imu_switch_save(imu_enabled);
        imu_was_ok = false;
        printf("IMU: per Webseite %s.\n", imu_enabled ? "eingeschaltet" : "ausgeschaltet (simulierte Bewegung)");
        fflush(stdout);
      }
    }
    const bool timer_hold = cur < entries.size() && (entries[cur].name == "sanduhr" || entries[cur].name == "timer") && cube::alarm_hub().timer().active;   // laufender Timer: nicht wegschalten
    if (!intro && !logo_phase && !fw_mode && !timer_hold && entries.size() > 1 && autocycle.tick(dt_ms)) select(next_entry(cur));
    if (imu_reader && imu_debug) {  // Diagnose: alle 2 s Messstatistik (Ausreisser, Fehler, Zeitaussetzer, Lage fuer die Shader)
      imu_dbg_t += dt_ms * 0.001;
      if (imu_dbg_t >= 2.0) {
        imu_dbg_t = 0;
        const imu::Stats s = imu_reader->take_stats();
        printf("IMU: n=%ld fehler=%ld spitzen=%ld |a| %.3f..%.3f shake max %.2f dt %.1f..%.1f ms | Shader-Lage %.3f %.3f %.3f\n", s.n, s.fails, s.spikes, s.mag_min, s.mag_max, s.shake_max,
               s.dt_min * 1000.0f, s.dt_max * 1000.0f, in_gl.down[0], in_gl.down[1], in_gl.down[2]);
        fflush(stdout);
      }
    }
    if (imu_reader && imu_enabled && imu_reader->healthy()) {
      const imu::Reading r = imu_reader->get();
      for (int k = 0; k < 3; k++) in.down[k] = r.down[k];
      in.shake = r.shake;
      for (int k = 0; k < 3; k++) in.acc[k] = r.acc[k];
      in.has_acc = true;
      if (imu_gl) {
        // matrix behaelt die feste Lage: sie wuerde beim Kippen und Schuetteln mitwackeln (fallende Spalten)
        const bool fixed_pose = cur_gl && cur < entries.size() && (entries[cur].name == "matrix");
        // Shader sind in ihrer Lage empfindlich (Flammen, Nebel): langsamer glaetten als fuer die Animationen.
        // (Die Richtung beim Schuetteln einzufrieren geht nicht: schon Bewegen von Hand setzt shake hoch, dann reagierte die Lage gar nicht mehr.)
        imu::smooth_dir(gl_sm, r.down, (float)dt_ms * 0.001f, imu_gl_tau);
        for (int k = 0; k < 3; k++) in_gl.down[k] = fixed_pose ? kRestDown[k] : gl_sm[k];
        // shake wirkt in den Shadern direkt (Nebel verschiebt sich um shake, Feuer wird heisser): weich einblenden (ca. 0,6 s) und auf die Haelfte abschwaechen,
        // sonst ruckt jede Lageaenderung von Hand.
        { const float dts = (float)dt_ms * 0.001f, target = 0.5f * r.shake; gl_shake_sm += (target - gl_shake_sm) * (1.0f - std::exp(-dts / (target > gl_shake_sm ? 0.6f : 1.0f))); }
        in_gl.shake = fixed_pose ? 0.0f : gl_shake_sm;
      }
      imu_was_ok = true;
    } else {
      if (imu_reader && imu_enabled && imu_was_ok) { printf("IMU liefert keine Werte mehr, weiter mit simulierter Bewegung.\n"); imu_was_ok = false; }
      in.has_acc = false;
      if (imu_gl) { for (int k = 0; k < 3; k++) in_gl.down[k] = kRestDown[k]; in_gl.shake = 0.0f; }  // Sensor weg: Shader zurueck in die Ruhelage
      if (imu_reader && !imu_enabled) {  // per Webseite ausgeschaltet: Ruhelage, kein Kippen und Schuetteln (die Simulation ist nur fuer "kein Sensor da")
        for (int k = 0; k < 3; k++) in.down[k] = kRestDown[k];
        in.shake = 0.0f;
      } else if (!no_sim) {
        motion.step(dt_ms * 0.001f);
        for (int k = 0; k < 3; k++) in.down[k] = motion.down()[k];
        in.shake = motion.shake();
      }
    }

    // Controller: Tasten und Richtung in die Eingaben; Start = naechste, Select = vorige Animation
    in.pad_on = false; in.pad_dx = in.pad_dy = 0; in.pad_held = in.pad_press = 0;
    if (pad_reader) {
      const pad::Snapshot ps = pad_reader->snapshot();
      in.pad_on = ps.on;
      in.pad_dx = ps.dx; in.pad_dy = ps.dy;
      in.pad_held = ps.held; in.pad_press = ps.press;
      if (web.running() && (++pad_frame & 3) == 0) web.set_pad_live(ps.on, ps.name, ps.held, ps.last_code);
      if (ps.press & (cube::kPadStart | cube::kPadSelect) && !logo_phase && !intro && !fw_mode && !entries.empty()) {
        if (plan_blank) { plan_blank = false; cube::alarm_hub().set_blank(false); }
        if (ps.press & cube::kPadStart) select(next_entry(cur)); else select(cur + entries.size() - 1);
        in.pad_press &= ~(uint32_t)(cube::kPadStart | cube::kPadSelect);
      }
    }
    // Spiele reagieren nur auf den Controller, nicht auf Kippen und Schuetteln (der Lagesensor gehoert den uebrigen Animationen)
    if (!cur_gl && !logo_phase && !intro && !fw_mode && cur < entries.size() && cube::is_game_name(entries[cur].name)) {
      for (int k = 0; k < 3; k++) in.down[k] = kRestDown[k];
      in.shake = 0.0f;
      in.has_acc = false;
    }

    in.clock_s = local_clock_s();  // Systemzeit fuer die Uhr-Animationen
    fill_date(in);
    // Timer und Wecker: Zeit weiterzaehlen, Anzeige beim Start des Timers umschalten und danach wiederherstellen
    cube::alarm_hub().tick(dt_ms * 0.001, in.clock_s, in.date_wd);
    if (!logo_phase && !intro && !fw_mode) {
      const cube::AlarmEvents ae = cube::alarm_hub().poll_events();
      auto find_entry = [&](const char *n) -> int { for (size_t i = 0; i < entries.size(); i++) if (entries[i].name == n) return (int)i; return -1; };
      if (ae.started) {
        const int ti = find_entry(ae.view == 1 ? "timer" : "sanduhr");
        if (ti >= 0) {
          const bool on_timer = cur < entries.size() && (entries[cur].name == "sanduhr" || entries[cur].name == "timer");
          if (!on_timer) timer_prev = (int)cur;
          if ((int)cur != ti) select((size_t)ti);
        }
      }
      if (ae.plan) {   // Zeitplan: dunkel oder an (mit Helligkeit und Animation)
        const cube::PlanEntry &pr = ae.rule;
        plan_blank = pr.off;
        cube::alarm_hub().set_blank(plan_blank);
        if (!pr.off) {
          if (pr.bright > 0) {
            bright = (int)std::lround(pr.bright * 255.0 / 100.0);
            if (matrix) matrix->SetBrightness((uint8_t)pr.bright);
          }
          const bool on_timer = cur < entries.size() && (entries[cur].name == "sanduhr" || entries[cur].name == "timer") && cube::alarm_hub().timer().active;
          const int pi = pr.anim.empty() ? -1 : find_entry(pr.anim.c_str());
          if (pi >= 0 && !on_timer && (int)cur != pi) select((size_t)pi);
        }
        printf("Zeitplan: %s%s%s\n", pr.off ? "Wuerfel aus" : "Wuerfel an", pr.bright > 0 ? (" , Helligkeit " + std::to_string(pr.bright) + " %").c_str() : "", pr.anim.empty() ? "" : (" , Animation " + pr.anim).c_str());
        fflush(stdout);
      }
      if (ae.ended && timer_prev >= 0) {
        const bool on_timer = cur < entries.size() && (entries[cur].name == "sanduhr" || entries[cur].name == "timer");
        if (on_timer) select((size_t)timer_prev);
        timer_prev = -1;
      }
    }
    cube::weather_feed().fill(in);  // Wetter aus dem Internet (nur wenn Daten da sind)
    if (audio) audio->fill(in);  // Lautstaerke, Baender, Beat (0, solange kein Ton ankommt)
    in_gl.level = in.level; in_gl.beat_id = in.beat_id; for (int k = 0; k < 16; k++) in_gl.bands[k] = in.bands[k];  // auch die Shader hoeren mit (uAud, uBeat, uAT)

    auto t1 = t0, t2 = t0;
#ifdef PI_GL
    if (cur_gl) {
      glcube::Timing tm;
      gl.render((float)std::chrono::duration<double>(t0 - t_start).count(), in_gl, frame, &tm);
      t1 = t0 + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double, std::milli>(tm.draw_ms));  // update-Spalte = Zeichnen
      t2 = t1 + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double, std::milli>(tm.read_ms));  // render-Spalte = Lesen
    } else
#endif
    {
      a->set_inputs(in);
      a->update(tick.next_ms());
      t1 = Clock::now();
      a->render(frame);
      t2 = Clock::now();
    }
    if (plan_blank) std::memset(frame.raw(), 0, 384 * 64 * 3);   // Zeitplan: dunkel (der Alarm blinkt trotzdem)
    alarm_overlay.apply(frame, cube::alarm_hub().ring());   // blinkt ueber jeder Animation, solange ein Timer oder Wecker klingelt
    auto t_blit = Clock::now();
    if (matrix) {
      rgb_matrix::FrameCanvas *cv = canvas;
      copier.run([&](int lo, int hi) {
        pimap::blit_columns(frame, pl, np, lo, hi, [&](int x, int y, uint8_t r, uint8_t g, uint8_t b) { cv->SetPixel(x, y, r, g, b); });
      });
      t_blit = Clock::now();
      canvas = matrix->SwapOnVSync(canvas);
    } else {
      copier.run([&](int lo, int hi) {
        pimap::blit_columns(frame, pl, np, lo, hi, [&](int x, int y, uint8_t r, uint8_t g, uint8_t b) {
          uint8_t *p = &dummy_canvas[((size_t)y * cw + x) * 3];
          p[0] = r; p[1] = g; p[2] = b;
        });
      });
      t_blit = Clock::now();
    }
    auto t3 = Clock::now();
    st.add(std::chrono::duration<double, std::milli>(t1 - t0).count(), std::chrono::duration<double, std::milli>(t2 - t1).count(),
           std::chrono::duration<double, std::milli>(t3 - t2).count(), std::chrono::duration<double, std::milli>(t_blit - t2).count(), ms_since(t0));
    fps_frames++;
    if (const double fs = std::chrono::duration<double>(Clock::now() - t_fps).count(); fs >= 1.0) {  // Anzeige auf der Webseite jede Sekunde
      fps_now = (float)(fps_frames / fs);
      fps_frames = 0;
      t_fps = Clock::now();
    }
    if (web.running()) web.set_audio(audio ? audio->state() : -1);
    if (web.running()) web.set_imu(imu_reader ? (imu_enabled ? (imu_reader->healthy() ? 1 : 3) : 0) : (imu_on ? 2 : -1));
    if (web.running()) web.publish((int)cur, bright, autocycle.seconds(), fps_now, entries[cur].gl ? "OpenGL-Shader" : "");
    if (std::chrono::duration<double>(Clock::now() - t_stat).count() >= 5.0) {
      const double secs = std::chrono::duration<double>(Clock::now() - t_stat).count();
      if (cur_gl)
        printf("%.1f Bilder/s   GL zeichnen %.2f ms  GL lesen %.2f ms  Kopieren %.2f ms  Warten auf Panel-Takt %.2f ms  laengstes Bild %.1f ms\n", st.n / secs, st.upd / st.n,
               st.ren / st.n, st.blit / st.n, (st.out - st.blit) / st.n, st.worst);
      else
        printf("%.1f Bilder/s   update %.2f ms  render %.2f ms  Kopieren %.2f ms  Warten auf Panel-Takt %.2f ms  laengstes Bild %.1f ms\n", st.n / secs, st.upd / st.n,
               st.ren / st.n, st.blit / st.n, (st.out - st.blit) / st.n, st.worst);
      st.reset();
      t_stat = Clock::now();
    }
    const double used = ms_since(t0);
    if (used < frame_ms) std::this_thread::sleep_for(std::chrono::microseconds((long)((frame_ms - used) * 1000.0)));
  }
  ha_server.stop();
  web.stop();
  if (matrix) matrix->Clear();
  printf("Beendet.\n");
  return 0;
}
