// Welche Daten-Bloecke zeigt welches Panel? Auf dem Pi ist Panelbuchstabe = Blocknummer (A=0 ... F=5). Mit `--six` (Triple Bonnet) ist der
// niedrigere Block jeder Kette das Panel am Bonnet (Port 1: A, B; Port 2: C, D; Port 3: E, F), eingemessen am 23.12.2026.
// Aufbau: Eingaenge in der oberen Spitze, A/C/E oben, B/D/F darunter. Von oben im Uhrzeigersinn: A -> E -> C.
// B liegt unter A und beruehrt zusaetzlich E, D liegt unter C (beruehrt A), F liegt unter E (beruehrt C).
// Damit liegt jedes untere Panel dem oberen gegenueber, das es nicht beruehrt: A-F, C-B, E-D.
// Alle Panels sind gleich eingebaut, die Ecke oben rechts (zwei Cyan-Punkte im Kalibrierbild) liegt auf dem Wuerfel oben.
#pragma once
#include "anim.h"

namespace pi_layout {
enum Panel { A, B, C, D, E, F };
static constexpr cube::ChainLayout chain = {
    {1, 1, 1, 1, 1, 1},  // up_corner fuer A..F, am Aufbau abgelesen (zwei Cyan-Punkte an der oberen Ecke)
    {A, C, E},           // upper: gegen den Uhrzeigersinn von oben gesehen (im Uhrzeigersinn A, E, C)
    {F, B, D},           // lower: gegenueber von A, C, E
};
static constexpr cube::CubeLayout blocks = cube::chain_to_blocks(chain, cube::FACES, false);
}  // namespace pi_layout
