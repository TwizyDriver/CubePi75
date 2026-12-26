// Animationen fuer den Wuerfel (6 Flaechen a 64x64, steht auf einer Ecke). Reines C++17, ohne Hardware.
#pragma once
#include <cstdint>

#include "frame.h"
#include "geom.h"

namespace cube {

// Eingaben von aussen: Lagesensor, Mikrofon, Home Assistant. Fehlt ein Geraet, setzt main simulierte Werte ein
// (MotionSim, AudioSim, EnergySim), die Animationen merken davon nichts.
struct Inputs {
  // Beschleunigung in g im Wuerfelsystem, Richtung = "Schwerkraft zeigt nach unten". In Ruhe Laenge 1, beim Schuetteln mehr oder weniger.
  // Wuerfel steht auf der Ecke: Ruhelage ist (-1,-1,-1)/sqrt(3).
  float down[3] = {-0.57735027f, -0.57735027f, -0.57735027f};
  float shake = 0;       // 0..1 Schuettelstaerke
  // Echte Beschleunigung (g, Wuerfelsystem, Richtung "nach unten", mit Betrag), nur wenn has_acc: Stoesse beim Schuetteln fuer Animationen, die Teilchen fliegen lassen
  float acc[3] = {0, 0, 0};
  bool has_acc = false;
  float bands[16] = {};  // Spektrum 0..1, tief nach hoch
  float level = 0;       // Gesamtlautstaerke 0..1
  uint32_t beat_id = 0;  // zaehlt bei jedem erkannten Schlag um 1 hoch
  float soc = 0.5f;      // Batterieladung 0..1
  float pv_w = 0;        // Solarleistung in W
  float batt_w = 0;      // Batterie: > 0 laedt, < 0 entlaedt, in W
  float grid_w = 0;      // Netz: > 0 Bezug, < 0 Einspeisung, in W
  float clock_s = 12 * 3600.0f;  // Uhrzeit: Sekunden seit Mitternacht (Ortszeit), mit Bruchteil
  float temp_out = 5.0f;         // Aussentemperatur in Grad C
  int weather = 0;               // 0 sonnig, 1 wolkig, 2 Regen, 3 Schnee, 4 Gewitter, 5 Nebel
  // Echte Wetterdaten aus dem Internet (Open-Meteo, anim/netweather.h); weather_ok = Daten vorhanden und nicht veraltet
  bool weather_ok = false;
  bool weather_place = false;    // ein Ort ist eingestellt (sonst zeigt die Anzeige "ORT")
  float temp_min = 0, temp_max = 0;   // Tiefst- und Hoechstwert des Tages in Grad C
  int rain_pct = -1;             // Regenwahrscheinlichkeit des Tages in %, -1 = unbekannt
  float wind_kmh = 0;            // Windgeschwindigkeit in km/h
  int wind_deg = 0;              // Windrichtung in Grad (woher der Wind kommt, 0 = Nord)
  // Vorhersage fuer morgen (nur mit weather_ok): Wetterlage wie weather, Tief/Hoch in Grad C, Regenwahrscheinlichkeit in % (-1 = unbekannt)
  bool tom_ok = false;
  int tom_scene = 0;
  float tom_min = 0, tom_max = 0;
  int tom_rain = -1;
  // Datum (Ortszeit); Wochentag 0 = Montag .. 6 = Sonntag
  int date_y = 2026, date_m = 12, date_d = 26, date_wd = 5;
  // Controller (anim/pad.h), nur mit pad_on. Richtung: pad_dx -1 links / +1 rechts, pad_dy -1 oben / +1 unten, auch schraeg (beide ungleich 0).
  // pad_held = gehaltene Tasten und EINE Richtung (PadBtn), pad_press = seit dem letzten Bild neu gedrueckte Tasten und Richtungen.
  bool pad_on = false;
  int pad_dx = 0, pad_dy = 0;
  uint32_t pad_held = 0, pad_press = 0;
  float gauge[4] = {0.5f, 0.5f, 0.5f, 0.5f};  // vier frei belegbare Messwerte, auf 0..1 normiert (Messwerte-Anzeige)
  // Sportanzeige (SportSim, spaeter evtl. Home Assistant): state 0 vor dem Spiel, 1 laeuft, 2 Pause, 3 Ende
  int sport_state = 1;
  int sport_home = 0, sport_away = 0;
  float sport_minute = 0;        // Spielminute 0..90
  float sport_countdown_s = 0;   // Sekunden bis zum Anpfiff (state 0)
  uint32_t sport_goal_id = 0;    // zaehlt bei jedem Tor um 1 hoch
  int sport_goal_side = 0;       // 0 Heim, 1 Gast: wer das letzte Tor geschossen hat
};

class Animation {
 public:
  virtual ~Animation() {}
  virtual const char *name() const = 0;
  virtual void update(uint32_t dt_ms) = 0;
  virtual void render(Frame &f) = 0;
  // Kurzer Tastendruck: Hat die Animation Unterschritte (z. B. der Panel-Test), schaltet sie hier weiter und gibt true zurueck.
  // false = kein weiterer Schritt, die Steuerung wechselt zur naechsten Animation.
  virtual bool next_step() { return false; }
  // Wird vor jedem update() aufgerufen (im Rechen-Task). Animationen, die Sensor, Mikrofon oder Energiedaten brauchen, merken sich die Werte.
  virtual void set_inputs(const Inputs &) {}
  // Kurzer Text zum aktuellen Unterschritt (fuer das Log), sonst nullptr
  virtual const char *status() const { return nullptr; }
  // Zufallsmodus: neue Palette/Parameter/Anfangslage wuerfeln (seed = Zufallszahl). Standard: nichts.
  virtual void reshuffle(uint32_t) {}
};

// Jeder der 24576 Pixel leuchtet in einer eigenen Farbe, die weich und mit eigener Geschwindigkeit wandert.
class RandomColors : public Animation {
 public:
  explicit RandomColors(uint32_t seed = 1) : seed_(seed) {}
  const char *name() const override { return "Zufallsfarben"; }
  void update(uint32_t dt_ms) override { t_ms_ += dt_ms; }
  void render(Frame &f) override;

 private:
  uint32_t seed_;
  uint32_t t_ms_ = 0;
};

// Lage der Panels am Wuerfel. Alle Indizes sind Datenbloecke des Bildes (Panel i = Spalten 64*i...). Welcher Block auf welchem
// Panel erscheint, haengt von der Kettenreihenfolge ab (siehe ChainLayout/chain_to_blocks): ein HUB75-Panel zeigt den LETZTEN
// gesendeten Block, das erste Panel am ESP also Block N-1.
struct CubeLayout {
  int up_corner[FACES];  // Panel-Ecke, die auf dem Wuerfel oben liegt: 0=oben links, 1=oben rechts, 2=unten rechts, 3=unten links
  int upper[3];          // die drei oberen Flaechen, gegen den Uhrzeigersinn von oben gesehen (Start beliebig)
  int lower[3];          // lower[i] = Panel, das der oberen Flaeche upper[i] gegenueberliegt
};

// Benutzerfreundliche Beschreibung: Panels heissen A..F (0..5) nach ihrer Lage in der Kette, vom ESP aus gezaehlt (A = das Panel,
// das das Kabel vom ESP zuerst erreicht). Die Nummern aendern sich nicht, wenn hinten Panels angehaengt werden.
struct ChainLayout {
  int up_corner[FACES];  // je Panel A..F, wie CubeLayout::up_corner
  int upper[3];          // Panelbuchstaben der drei oberen Flaechen, gegen den Uhrzeigersinn von oben gesehen
  int lower[3];          // lower[i] liegt upper[i] gegenueber
};

// Block (Spalten 64*b ...), den das Panel an Kettenposition p (0 = A) zeigt. reversed: die Hardware zeigt den zuletzt gesendeten
// Block am ersten Panel. Nicht angeschlossene Panels (p >= n) bekommen Bloecke ausserhalb des gesendeten Ausschnitts.
constexpr int chain_block(int p, int n, bool reversed) { return (reversed && p >= 0 && p < n) ? n - 1 - p : p; }
constexpr int chain_position(int b, int n, bool reversed) { return chain_block(b, n, reversed); }  // Umkehrung ist dieselbe Abbildung

constexpr CubeLayout chain_to_blocks(const ChainLayout &c, int n, bool reversed) {
  CubeLayout out{};
  for (int p = 0; p < FACES; p++) out.up_corner[chain_block(p, n, reversed)] = c.up_corner[p];
  for (int i = 0; i < 3; i++) {
    out.upper[i] = chain_block(c.upper[i], n, reversed);
    out.lower[i] = chain_block(c.lower[i], n, reversed);
  }
  return out;
}

// "Matrix"-Regen, der ueber die Flaechen weiterfliesst: Ein Tropfen faellt auf einer oberen Flaeche in Weltrichtung "unten"
// (diagonal von der hoechsten Ecke weg), laeuft an der Kante auf die untere Nachbarflaeche und faellt dort weiter,
// bis er an einer Kante zwischen unteren Flaechen oder an der untersten Ecke endet.
class MatrixRain : public Animation {
 public:
  explicit MatrixRain(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Matrix-Regen"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

  struct Chain {
    int panel_a, k_a, len_a;  // obere Flaeche (Panel-Index), Diagonale, Laenge in Pixeln
    int panel_b, k_b, len_b;  // untere Flaeche (len_b = 0: kein Uebergang)
    float head;   // Kopf entlang des Gesamtweges (Pixel, kann negativ sein)
    float speed;  // Pixel pro Sekunde
    float len;    // Schweiflaenge
    float gap;    // Pause nach dem Durchlauf
  };
  static constexpr int LANES = 2 * FACE - 1;  // Diagonalen u-v = -63..63
  Chain chains_[3 * LANES];
  CubeGeom geom_;

 private:
  void respawn(Chain &c, bool initial);
  float rnd();  // 0..1
  CubeLayout lay_;
  uint32_t rng_;
  uint32_t t_ms_ = 0;
};

// Panel-Test: die ganze Flaeche in einer Farbe, Taster schaltet durch: Weiss, Rot, Gruen, Blau, Gelb, Cyan, Magenta, Schwarz.
// Zum Pruefen der Panels (tote Pixel, vertauschte Farbkanaele) und zum Messen der Stromaufnahme (Weiss = Hoechstlast, Schwarz = Ruhe).
// Nach dem letzten Schritt schaltet der Taster zur naechsten Animation weiter.
class PanelTest : public Animation {
 public:
  static constexpr int STEPS = 8;
  const char *name() const override { return "Panel-Test"; }
  void update(uint32_t) override {}
  void render(Frame &f) override;
  bool next_step() override;
  const char *status() const override;
  int step() const { return step_; }
  static Rgb color(int step);

 private:
  int step_ = 0;
};

// Kalibrierbild: zeigt pro Flaeche Panel-Nummer (Punkte), hoechste Ecke (weiss) und die Fallrichtung.
class Calibration : public Animation {
 public:
  // chain_len > 0: die Panels werden mit ihrem Kettenbuchstaben A..F beschriftet (A = erstes Panel am ESP, Kettenumkehr wie
  // chain_to_blocks mit reversed = true). 0: Buchstabe = Blocknummer (PC-Simulator).
  explicit Calibration(const CubeLayout &layout, int chain_len = 0) : lay_(layout), chain_len_(chain_len) {}
  const char *name() const override { return "Kalibrierbild"; }
  void update(uint32_t dt_ms) override { t_ms_ += dt_ms; }
  void render(Frame &f) override;

 private:
  CubeLayout lay_;
  int chain_len_ = 0;
  uint32_t t_ms_ = 0;
};

}  // namespace cube
