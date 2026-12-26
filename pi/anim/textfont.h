// Kleine 3 x 5 Schrift (Ziffern und die Buchstaben, die Spiele fuer Anzeigen brauchen), fuer Punktestand-Flaechen und Meldungen.
// Alle Funktionen liefern, ob der Punkt (x, y) relativ zur Mitte des Textes auf einem gesetzten Pixel liegt; s = Pixelgroesse in LEDs.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace cube {
namespace font {

inline const uint8_t *glyph(char c) {
  static const uint8_t kDigit[10][5] = {{7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7}, {7, 1, 7, 1, 7}, {5, 5, 7, 1, 1},
                                        {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 1, 1, 1}, {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7}};
  static const uint8_t A[5] = {2, 5, 7, 5, 5}, C[5] = {7, 4, 4, 4, 7}, D[5] = {6, 5, 5, 5, 6}, E[5] = {7, 4, 6, 4, 7}, G[5] = {3, 4, 5, 5, 3},
                       L[5] = {4, 4, 4, 4, 7}, M[5] = {5, 7, 7, 5, 5}, O[5] = {2, 5, 5, 5, 2}, R[5] = {6, 5, 6, 5, 5}, S[5] = {7, 4, 7, 1, 7},
                       V[5] = {5, 5, 5, 5, 2}, Y[5] = {5, 5, 2, 2, 2}, X[5] = {2, 2, 2, 0, 2}, B[5] = {0, 0, 0, 0, 0};
  switch (c) {
    case 'A': return A; case 'C': return C; case 'D': return D; case 'E': return E; case 'G': return G; case 'L': return L;
    case 'M': return M; case 'O': return O; case 'R': return R; case 'S': return S; case 'V': return V; case 'Y': return Y;
    case '!': return X;
    default:
      if (c >= '0' && c <= '9') return kDigit[c - '0'];
      return B;
  }
}

// Zeichenkette, waagerecht um x = 0 und senkrecht um y = 0 zentriert; Zeichenabstand 4 * s
inline bool text_on(const char *t, float x, float y, float s) {
  const int n = (int)std::strlen(t);
  const float pitch = 4.0f * s, w = n * pitch - s;
  const float fx = (x + w * 0.5f) / pitch, fy = y / s + 2.5f;
  if (fx < 0 || fx >= n || fy < 0 || fy >= 5) return false;
  const int i = (int)fx;
  const float cx = (fx - i) * pitch / s;
  if (cx >= 3.0f) return false;
  return (glyph(t[i])[(int)fy] >> (2 - (int)cx)) & 1;
}

inline bool number_on(int v, float x, float y, float s) {
  char buf[16];
  std::snprintf(buf, sizeof buf, "%d", v < 0 ? 0 : (v > 9999999 ? 9999999 : v));
  return text_on(buf, x, y, s);
}

}  // namespace font
}  // namespace cube
