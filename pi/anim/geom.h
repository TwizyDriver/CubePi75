// Geometrie des Wuerfels (steht auf einer Ecke): Flaechen, Fallrichtung und die Uebergaenge zwischen den Flaechen.
//
// Wuerfel mit Eckpunkten (+-1,+-1,+-1); die Raumdiagonale (1,1,1) zeigt nach oben.
// Flaechen-IDs: 0,1,2 = obere Flaechen mit Normalen +x,+y,+z (gegen den Uhrzeigersinn von oben gesehen),
//               3,4,5 = untere Flaechen mit Normalen -x,-y,-z (Flaeche 3+i liegt der Flaeche i gegenueber).
// Kanonische Flaechenkoordinaten (u,v): (0,0) = hoechste Ecke der Flaeche, Wasser fliesst nach (+1,+1).
#pragma once
#include <cmath>

#include "frame.h"

namespace cube {

struct FaceFrame {
  int n[3];  // Normale (Achsenvektor)
  int r[3];  // Richtung von u (Kante bei u=63 liegt in Richtung +r)
  int d[3];  // Richtung von v (Kante bei v=63 liegt in Richtung +d)
};

struct Link {
  bool ok = false;
  int face = -1;  // Ziel-Flaeche (ID)
  int k = 0;      // Diagonale auf der Zielflaeche (u-v)
  int u = 0, v = 0;  // Eintrittspixel auf der Zielflaeche
};

class CubeGeom {
 public:
  CubeGeom();
  const FaceFrame &face(int id) const { return f_[id]; }
  // Mittelpunkt von Pixel (u,v) in Wuerfelkoordinaten (Kantenlaenge 2)
  void pixel_pos(int id, int u, int v, double out[3]) const;
  // Hoehe (Skalarprodukt mit der Raumdiagonale, normiert)
  static double height(const double p[3]) { return (p[0] + p[1] + p[2]) / std::sqrt(3.0); }
  // Wohin fliesst Wasser, das auf Flaeche id die Diagonale k entlangfaellt und die Kante erreicht?
  // Nur fuer obere Flaechen (0..2) sinnvoll; ok=false, wenn dort kein Uebergang existiert.
  Link exit_link(int id, int k) const;
  // Zelle direkt hinter einer Kante. edge: 0 = u=63 (Richtung +r), 1 = v=63 (+d), 2 = u=0 (-r), 3 = v=0 (-d);
  // pos = Pixelposition entlang der Kante (0..63). Rueckgabe: Zellindex (face<<12 | v<<6 | u).
  int edge_neighbor(int id, int edge, int pos) const;

 // Flaeche mit der Aussennormalen v (Achsenvektor), -1 wenn keine
  int face_with_normal(const int v[3]) const;

 private:
  FaceFrame f_[6];
};

// Zellindex einer Flaeche: face*4096 + v*64 + u
inline int cell_index(int face, int u, int v) { return (face << 12) | (v << 6) | u; }

// Diagonale u-v = k, Pixel j (0..63-|k|) -> kanonische Koordinaten (u,v)
inline void lane_pixel(int k, int j, int &u, int &v) {
  if (k >= 0) { u = k + j; v = j; }
  else { u = j; v = j - k; }
}

}  // namespace cube
