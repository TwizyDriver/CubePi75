// Controller (Gamepad, z. B. 8BitDo ueber Bluetooth) fuer die Spiele. Reiner Teil ohne Hardware: Zustand aus Linux-Eingabeereignissen
// (struct input_event: type, code, value), Tastenmasken und Umrechnung "Richtung am Controller" -> Richtung auf der Wuerfelhaut.
// Das Lesen von /dev/input/event* steht in pi_pad.h (nur Pi/Linux).
//
// Tasten sind nach ihrer LAGE benannt, nicht nach dem Aufdruck (Nintendo und Xbox vertauschen A/B und X/Y):
//   South = unten, East = rechts, North = oben, West = links. Haupttaste der Spiele = South oder East, Zweittaste = West oder North.
#pragma once
#include <cstdint>

namespace cube {

enum PadBtn : uint32_t {
  kPadSouth = 1u << 0,
  kPadEast = 1u << 1,
  kPadNorth = 1u << 2,
  kPadWest = 1u << 3,
  kPadL = 1u << 4,       // linke Schultertaste
  kPadR = 1u << 5,       // rechte Schultertaste
  kPadStart = 1u << 6,
  kPadSelect = 1u << 7,
  kPadLeft = 1u << 8,    // Richtung (Steuerkreuz oder linker Stick) als Taste: immer nur EINE Richtung zugleich (bei schraeg die zuletzt dazugekommene)
  kPadRight = 1u << 9,
  kPadUp = 1u << 10,
  kPadDown = 1u << 11,
  kPadMain = kPadSouth | kPadEast,   // Haupttaste (drehen, Wurf, Aktion)
  kPadSide = kPadWest | kPadNorth,   // Zweittaste (schnell fallen lassen, mischen)
  kPadDirs = kPadLeft | kPadRight | kPadUp | kPadDown,
};

// Zustand eines Controllers aus Eingabeereignissen (Linux: EV_KEY = 1, EV_ABS = 3).
class PadState {
 public:
  // Wertebereich einer Achse (aus EVIOCGABS), fuer den Stick. Ohne Aufruf: -32768..32767.
  void set_abs_range(int code, int mn, int mx);
  void feed(uint16_t type, uint16_t code, int32_t value);
  uint32_t held() const { return held_; }   // gerade gehalten (Tasten und eine Richtung)
  uint32_t take_press() { const uint32_t p = press_; press_ = 0; return p; }   // seit dem letzten Aufruf neu gedrueckt
  uint32_t last_code() const { return last_code_; }   // zuletzt gedrueckte Taste (Linux-Code), zur Fehlersuche
  int dx() const;   // -1 links, +1 rechts, 0; auch schraeg (dx und dy zugleich), z. B. zwei Richtungen am Steuerkreuz oder Stick schraeg
  int dy() const;   // -1 oben, +1 unten, 0

 private:
  void recompute();
  uint32_t buttons_ = 0, held_ = 0, press_ = 0, last_code_ = 0;
  int hat_x_ = 0, hat_y_ = 0, dp_l_ = 0, dp_r_ = 0, dp_u_ = 0, dp_d_ = 0, st_x_ = 0, st_y_ = 0;
  int mn_[2] = {-32768, -32768}, mx_[2] = {32767, 32767};
  int x_seq_ = 0, y_seq_ = 0, seq_ = 0, px_ = 0, py_ = 0, rx_ = 0, ry_ = 0;
};

// Richtung wie auf der Flaeche aufrecht gesehen (dx +1 rechts, dy +1 unten, wie die Uhrzeit lesbar steht) -> Einheitsvektor in der Flaechenebene
// (Wuerfelkoordinaten). false bei dx = dy = 0. Gleiche Ausrichtung wie die Uhr (TextFrame): "oben" ist, was auf dem stehenden Wuerfel oben ist.
bool pad_heading(int face, int dx, int dy, float out[3]);

// Fuer Spiele auf dem Zellraster (Tron): naechste achsenparallele Fahrtrichtung zur Controller-Richtung. h = aktuelle Richtung (achsenparallel, in der Flaechenebene).
// Zur Wahl stehen geradeaus, links und rechts (rueckwaerts nie). Weil die Flaechen als Raute zu sehen sind, liegen die Zellrichtungen schraeg: "oben" passt zu
// zwei Richtungen gleich gut, dann bleibt h, sonst wird die abgebogen, die nicht rueckwaerts ist. false, wenn nichts passt (keine Richtung gedrueckt).
bool pad_grid_dir(int face, int dx, int dy, const float h[3], float out[3]);

}  // namespace cube
