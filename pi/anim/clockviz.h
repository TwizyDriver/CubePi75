// Uhr- und Datenanzeigen. Reines C++17, ohne Hardware. Eingaben: Uhrzeit, Wetter, Messwerte (Animation::set_inputs).
//   Digitaluhr  "HH:MM" auf allen sechs Flaechen aufrecht lesbar, blinkender Doppelpunkt, Sekundenbalken, nachts gedimmt
//   Ringuhr     drei Ringe um die Raumdiagonale: Stunden, Minuten, Sekunden laufen als Kometen um den Wuerfel
//   Wetter      Szene zur Wetterlage (sonnig, wolkig, Regen, Schnee, Gewitter, Nebel) mit Aussentemperatur auf den oberen Flaechen
//   Messwerte   vier Saeulen (frei belegbar, z. B. Zisterne, Pool, Solar, Heizung) mit Skalenstrichen
#pragma once
#include <cstdint>
#include <vector>

#include "bildmotion.h"
#include "livecfg.h"
#include "skin.h"
#include "walk.h"

namespace cube {

// Schrift 5x7 (Ziffern, Buchstaben, : . - / % Grad) und Rasterung auf die Flaechen. Text steht auf jeder Flaeche aufrecht und von aussen lesbar.
struct FaceText {
  // Spaltenbild des Textes: cols[x] hat Bit y gesetzt, wenn dort ein Punkt ist; width Spalten, 7 Zeilen
  static constexpr int kMaxCols = 64;
  uint8_t cols[kMaxCols] = {};
  int width = 0;
  // Text setzen: Ziffern, Buchstaben A-Z (klein = gross), ':' '.' '-' '/' '%' und Leerzeichen; kleines 'o' ist das Gradzeichen; ':' wird nur gezeichnet, wenn colon_on
  void set(const char *s, bool colon_on = true);
};

// Pro Flaeche: Pixelkoordinaten (u,v) -> (X,Y) in Pixeleinheiten, Mitte der Flaeche = 0, X nach rechts (von aussen gesehen), Y nach unten
struct TextFrame {
  float ox[6], ax[6], bx[6], oy[6], ay[6], by[6];
  TextFrame();
};

// Deckung (0..4) des Textes am Pixel (u,v) der Flaeche fc (siehe text_cover in clockviz.cpp)
int face_text_cover(const FaceText &t, const TextFrame &ff, int fc, int u, int v, float scale, float tw, float th, float yoff = 0.0f);

// Anzeigetafel aus einer oder zwei Textzeilen (Uhr, Wetter): Zeile 0 oben, Zeile 1 unten; Groesse passt sich der Raute der Flaeche an
struct Sign {
  FaceText line[2];
  float yc[2] = {0, 0};        // Mitte der Zeile (Pixeleinheiten, Mitte der Flaeche = 0, nach unten)
  float scale[2] = {1, 1};
  float tw[2] = {8, 8};
  uint8_t rgb[2][3] = {{150, 235, 255}, {150, 235, 255}};
  char txt[2][32] = {"", ""};  // Text der Zeilen (zum Pruefen)
  int n = 0;                   // Anzahl der Zeilen (0 = leer)
  void clear() { n = 0; }
  // Eine Zeile in der Mitte
  void one(const char *s, bool colon_on, float max_scale, int fixed_cols = 0);
  // Zwei Zeilen: oben top (Mitte ytop, hoechstens smax_top), unten bottom (Mitte ybot)
  void two(const char *top, float ytop, float smax_top, const char *bottom, float ybot, float smax_bot);
  void color(int k, int r, int g, int b) { rgb[k][0] = (uint8_t)r; rgb[k][1] = (uint8_t)g; rgb[k][2] = (uint8_t)b; }
};

// Digitaluhr: Seiten Uhrzeit, Datum (Wochentag und Tag.Monat.) und Aussentemperatur im Wechsel (Einstellungen: live_cfg().clock()).
// Zwischen den Seiten loest sich die Anzeige mit dem gewaehlten Effekt auf und baut die naechste Seite neu auf.
class DigitalClock : public InputAnimation {
 public:
  explicit DigitalClock(const CubeLayout &layout);
  const char *name() const override { return "Digitaluhr"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  const Sign &sign() const { return sign_; }
  int page() const { return cur_; }                 // 0 Uhrzeit, 1 Datum, 2 Temperatur
  float transition() const { return tp_p_; }       // 0 = Seite steht, 1 = aufgeloest
  static constexpr float kOut = 1.3f, kIn = 1.3f;  // Dauer des Aufloesens und Aufbauens in Sekunden

 private:
  void build_sign();
  std::vector<int> pages() const;
  PanelMap pm_[6];
  TextFrame ff_;
  Sign sign_;
  ClockCfg cfg_;
  int cur_ = 0, phase_ = 0;   // phase: 0 Seite steht, 1 loest sich auf, 2 baut sich auf
  float tp_ = 0, tp_p_ = 0, t_ = 0;
  uint32_t cyc_ = 0;
  float bright_ = 1.0f;
  float sec_ = 0;
  std::vector<uint8_t> cells_, cells2_;
  bild::BildMotion tr_;
};

class RingClock : public InputAnimation {
 public:
  explicit RingClock(const CubeLayout &layout);
  const char *name() const override { return "Ringuhr"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  // Position der drei Zeiger im Winkel 0..255 (Stunde, Minute, Sekunde); zum Testen
  int pos[3] = {0, 0, 0};

 private:
  PanelMap pm_[6];
  HeightMap hm_;
  AzimuthMap az_;
};

class WeatherViz : public InputAnimation {
 public:
  explicit WeatherViz(const CubeLayout &layout, uint32_t seed = 1);
  const char *name() const override { return "Wetter"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

 private:
  PanelMap pm_[6];
  HeightMap hm_;
  AzimuthMap az_;
  TextFrame ff_;
  Sign sign_;
  float sin_[256];
  int code_ = -1, page_ = 0, shown_page_ = -1;
  float t_ = 0, fade_ = 0, flash_ = 0, next_flash_ = 2.0f;
  float page_t_ = 0, sign_a_ = 1.0f;   // Zeit auf der Seite, Helligkeit der Tafel (Ueberblenden)
  bool icon_on_ = false;
  int icon_kind_ = -1;   // -1 = Wetterlage von jetzt, 0..5 Wetterlage, 10 Thermometer, 11 Tropfen, 12 Wind
  float icon_y_ = -10.0f, icon_r_ = 18.0f;
  float bx0_ = 0, bx1_ = 0, by0_ = 0, by1_ = 0;   // Rechteck der Tafel (abgedunkelter Hintergrund)
 public:
  bool icon() const { return icon_on_; }   // Wettersymbol sichtbar (Seite Temperatur mit Daten)
  int page() const { return page_; }   // 0 Temperatur, 1 Tief/Hoch, 2 Regen, 3 Wind, 4 Morgen (nur zum Testen)
  int icon_kind() const { return icon_kind_; }
  const Sign &sign() const { return sign_; }
};

class Gauges : public InputAnimation {
 public:
  explicit Gauges(const CubeLayout &layout);
  const char *name() const override { return "Messwerte"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  float level(int i) const { return lv_[i]; }

 private:
  PanelMap pm_[6];
  HeightMap hm_;
  AzimuthMap az_;
  float lv_[4] = {0.5f, 0.5f, 0.5f, 0.5f};
  float t_ = 0;
  uint8_t pal_[4][256][3];
};

// Netzstatus beim Start: WLAN-Symbol (Punkt und drei Boegen) aufrecht auf allen sechs Flaechen.
//   Suche      die Boegen leuchten nacheinander auf (weissblau)
//   Verbunden  alle Boegen gruen
//   Hotspot    orange und rot durchgestrichen (kein bekanntes WLAN, der Wuerfel macht einen eigenen Hotspot auf)
class NetStatus : public Animation {
 public:
  enum State { Searching = 0, Connected = 1, Hotspot = 2 };
  explicit NetStatus(const CubeLayout &layout);
  const char *name() const override { return "Netzstatus"; }
  void set_state(int s);
  int state() const { return state_; }
  float state_seconds() const { return ts_; }  // Zeit seit dem letzten Zustandswechsel
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;

 private:
  PanelMap pm_[6];
  TextFrame ff_;
  int state_ = Searching;
  float t_ = 0, ts_ = 0;
};

}  // namespace cube
