// Animationen am PC beim Namen erzeugen (fuer Tests und Vorschau). Auf dem ESP legt main.cpp die Objekte selbst an.
#pragma once
#include <memory>

#include "anim.h"
#include "effects.h"

namespace cube {

// Namen: stroemung, gluehwuermchen, galaxie, wellen, tron, pacman, pacmanunten, pacman6, hologramm, holoformen, holoraster, plasmakugel, schwarzesloch, auge, aurora, supernova, planet, sternschnuppen, reaktion, lorenz, voronoi, glasfaser, reaktorkern, sternenstaub, musik, startlogo, bild, ameise, flummis, leben, schnee, lichterkette, sterne, zuckerstange, kantenlauf, wuerfeln, tageshimmel, wetterszene, kamin, unterwasser, fraktal, tetris, pong,
// digitaluhr, ringuhr, wetter, messwerte. nullptr bei unbekanntem Namen.
std::unique_ptr<Animation> make_by_name(const char *name, const CubeLayout &layout);

}  // namespace cube
