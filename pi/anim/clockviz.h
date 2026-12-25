// Uhr- und Datenanzeigen. Reines C++17, ohne Hardware. Eingaben: Uhrzeit, Wetter, Messwerte (Animation::set_inputs).
//   Digitaluhr  "HH:MM" auf allen sechs Flaechen aufrecht lesbar, blinkender Doppelpunkt, Sekundenbalken, nachts gedimmt
//   Ringuhr     drei Ringe um die Raumdiagonale: Stunden, Minuten, Sekunden laufen als Kometen um den Wuerfel
//   Wetter      Szene zur Wetterlage (sonnig, wolkig, Regen, Schnee, Gewitter, Nebel) mit Aussentemperatur auf den oberen Flaechen
//   Messwerte   vier Saeulen (frei belegbar, z. B. Zisterne, Pool, Solar, Heizung) mit Skalenstrichen
#pragma once
#include <cstdint>

#include "skin.h"
#include "walk.h"

namespace cube {

// Schrift 5x7 (Ziffern, :, -, Grad, C) und Rasterung auf die Flaechen. Text steht auf jeder Flaeche aufrecht und von aussen lesbar.
struct FaceText {
  // Spaltenbild des Textes: cols[x] hat Bit y gesetzt, wenn dort ein Punkt ist; width Spalten, 7 Zeilen
  static constexpr int kMaxCols = 48;
  uint8_t cols[kMaxCols] = {};
  int width = 0;
  // Text setzen: Zeichen aus "0123456789:-" plus 'o' (Grad), 'C'; ':' wird nur gezeichnet, wenn colon_on
  void set(const char *s, bool colon_on = true);
};

// Pro Flaeche: Pixelkoordinaten (u,v) -> (X,Y) in Pixeleinheiten, Mitte der Flaeche = 0, X nach rechts (von aussen gesehen), Y nach unten
struct TextFrame {
  float ox[6], ax[6], bx[6], oy[6], ay[6], by[6];
  TextFrame();
};

class DigitalClock : public InputAnimation {
 public:
  explicit DigitalClock(const CubeLayout &layout);
  const char *name() const override { return "Digitaluhr"; }
  void update(uint32_t dt_ms) override;
  void render(Frame &f) override;
  const FaceText &text() const { return text_; }

 private:
  PanelMap pm_[6];
  TextFrame ff_;
  FaceText text_;
  int last_key_ = -1;
  float bright_ = 1.0f;
  float sec_ = 0;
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
  FaceText text_;
  float sin_[256];
  int code_ = -1, temp_shown_ = 9999;
  float t_ = 0, fade_ = 0, flash_ = 0, next_flash_ = 2.0f;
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
