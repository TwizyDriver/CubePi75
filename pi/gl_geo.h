// Pixel -> Raumposition fuer den OpenGL-Weg. Ohne GL, am PC testbar.
// Jedes Panel (Block des Bildes, 64x64) zeigt eine Flaeche der Wuerfelhaut. Die Raumposition eines Pixels ist affin in den
// Panelkoordinaten (x nach rechts, y nach unten): P(x, y) = O + x * X + y * Y. Der Shader bekommt je Block diese drei Vektoren.
// Raum: Wuerfel mit Kantenlaenge 2 um den Ursprung (wie SkinGeo), Pixelabstand 2/64.
#pragma once
#include "anim.h"

namespace glcube {

struct Block {
  float O[3], X[3], Y[3];
  int face;  // Flaechen-ID der Geometrie (0..2 = +x,+y,+z, 3..5 = -x,-y,-z)
};

// out[Block 0..5]; Block = Panelnummer im Bild (Spalten 64*Block ...)
void compute_blocks(const cube::CubeLayout &lay, Block out[6]);

}  // namespace glcube
