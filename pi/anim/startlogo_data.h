// Erzeugt von logo/make_logo.py, nicht von Hand aendern. Daten fuer die Start-Animation (anim/startlogo.cpp).
#pragma once
#include <cstdint>
namespace cube {
namespace startlogo {
// Helligkeitsstufe je LED (0..4) der drei Flaechen des Logo-Wuerfels: [Flaeche oben, links, rechts][Zeile j][Spalte i]
static const uint8_t kLevel[3][8][8] = {
  {{2,2,0,0,1,0,0,0},{1,2,1,2,2,0,1,1},{3,2,2,2,2,1,0,0},{3,3,3,3,1,1,1,1},{3,3,3,3,2,2,1,0},{3,4,3,3,2,2,2,0},{4,4,3,3,2,2,2,1},{4,4,3,4,2,2,1,2}},
  {{1,2,2,3,3,3,3,4},{1,2,2,2,3,3,3,4},{2,1,3,2,3,2,3,4},{1,1,1,1,2,2,3,2},{2,2,1,2,2,2,2,3},{0,1,2,1,2,1,3,2},{1,1,1,1,1,2,2,1},{1,1,0,0,0,2,1,2}},
  {{4,4,4,3,2,2,1,2},{4,4,3,2,3,2,1,1},{3,3,3,3,3,2,1,1},{3,3,2,3,2,2,2,0},{2,2,2,2,3,1,1,0},{2,2,2,1,1,2,0,1},{1,1,1,1,1,0,1,0},{1,0,2,2,1,1,0,0}},
};
static const float kLevelValue[5] = {0.1, 0.3, 0.52, 0.76, 1.0};
static const uint8_t kFaceColor[3][3] = {{176, 80, 255}, {32, 192, 255}, {255, 144, 48}};
static const uint8_t kOffColor[3] = {30, 36, 48};
struct Glyph { uint8_t row[7]; uint8_t rgb[3]; };  // row: Bit 4 = linke Spalte
static const Glyph kWordA[4] = {{{0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}, {232, 237, 243}}, {{0x00, 0x00, 0x11, 0x11, 0x11, 0x13, 0x0D}, {232, 237, 243}}, {{0x10, 0x10, 0x16, 0x19, 0x11, 0x19, 0x16}, {232, 237, 243}}, {{0x00, 0x00, 0x0E, 0x11, 0x1F, 0x10, 0x0E}, {232, 237, 243}}};  // Cube
static const Glyph kWordB[4] = {{{0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}, {255, 61, 139}}, {{0x04, 0x00, 0x04, 0x04, 0x04, 0x04, 0x04}, {255, 61, 139}}, {{0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}, {255, 176, 32}}, {{0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}, {255, 176, 32}}};  // Pi75
}  // namespace startlogo
}  // namespace cube
