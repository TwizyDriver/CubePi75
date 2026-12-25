// Testmuster fuer die erste Inbetriebnahme der Panels am Pi. Jedes Muster steht in PANEL-Koordinaten (x nach rechts, y nach unten,
// Panel von vorn gesehen) und ist auf allen sechs Bloecken gleich, ohne Wuerfel-Orientierung. Reines C++17, am PC testbar.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "anim.h"

namespace pitest {

// balken rot gruen blau weiss verlauf rahmen mitte zeilen spalten schach diagonale lauf weissvoll farben
const std::vector<std::string> &names();
// nullptr, wenn der Name unbekannt ist
std::unique_ptr<cube::Animation> make(const std::string &name);
// kurze Erklaerung, worauf man beim Muster achtet (fuer --list)
const char *about(const std::string &name);

}  // namespace pitest
