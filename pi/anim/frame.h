// Bildspeicher fuer den Wuerfel: 6 Panels a 64x64 in einer Kette = logisch 384x64 Pixel.
// Panel i (Reihenfolge in der HUB75-Kette, 0 = erstes Panel am ESP) belegt die Spalten 64*i .. 64*i+63.
#pragma once
#include <cstdint>
#include <cstring>

namespace cube {

constexpr int FACE = 64;
constexpr int FACES = 6;
constexpr int W = FACE * FACES;  // 384
constexpr int H = FACE;          // 64

struct Rgb {
  uint8_t r, g, b;
};

// Ecke, die auf dem Wuerfel (steht auf einer Ecke) am HOECHSTEN liegt, in Panel-Koordinaten
// (x nach rechts, y nach unten, Panel von vorn betrachtet):
//   0 = oben links, 1 = oben rechts, 2 = unten rechts, 3 = unten links
// Daraus ergibt sich die Fallrichtung "nach unten" auf jeder Flaeche: diagonal von dieser Ecke
// zur gegenueberliegenden Ecke.
inline void canon_to_phys(int up_corner, int u, int v, int &x, int &y) {
  // Kanonische Koordinaten: (0,0) = hoechste Ecke, (63,63) = tiefste Ecke, Fall in Richtung (+1,+1).
  switch (up_corner & 3) {
    case 0: x = u;           y = v;           break;
    case 1: x = FACE - 1 - v; y = u;           break;
    case 2: x = FACE - 1 - u; y = FACE - 1 - v; break;
    default: x = v;           y = FACE - 1 - u; break;
  }
}

class Frame {
 public:
  void clear() { memset(px_, 0, sizeof(px_)); }

  // Physische Panel-Koordinaten
  void set_phys(int face, int x, int y, Rgb c) {
    uint8_t *p = &px_[((y * W) + face * FACE + x) * 3];
    p[0] = c.r; p[1] = c.g; p[2] = c.b;
  }
  Rgb get_phys(int face, int x, int y) const {
    const uint8_t *p = &px_[((y * W) + face * FACE + x) * 3];
    return {p[0], p[1], p[2]};
  }
  // Kanonische Koordinaten (Fall nach +u/+v), up_corner = Ecke dieser Flaeche, die oben liegt
  void set_canon(int face, int up_corner, int u, int v, Rgb c) {
    int x, y;
    canon_to_phys(up_corner, u, v, x, y);
    set_phys(face, x, y, c);
  }

  const uint8_t *data() const { return px_; }
  uint8_t *raw() { return px_; }

 private:
  uint8_t px_[W * H * 3];
};

}  // namespace cube
