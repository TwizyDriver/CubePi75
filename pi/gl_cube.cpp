#include "gl_cube.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>

#include <chrono>
#include <cstdio>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "gl_geo.h"
#include "art.h"
#include "glyph_data.h"
#include "skin.h"

namespace glcube {

namespace {

using Clock = std::chrono::steady_clock;
double ms_since(Clock::time_point t0) { return std::chrono::duration<double, std::milli>(Clock::now() - t0).count(); }

const char *kVertex = R"(
attribute vec2 aPos;
void main() { gl_Position = vec4(aPos, 0.0, 1.0); }
)";

// Gemeinsamer Kopf aller Fragment-Shader. Der Shader definiert shade(P) mit P = Raumposition des Pixels (Wuerfel von -1 bis 1).
const char *kHead = R"(
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
uniform vec3 uO;
uniform vec3 uX;
uniform vec3 uY;
uniform vec2 uOff;     // linke untere Ecke des Blocks im Fenster
uniform float uT;      // Sekunden
uniform vec3 uDown;    // Richtung der Schwerkraft im Wuerfelsystem
uniform float uShake;
uniform vec4 uAud;     // Musik: Lautstaerke, Bass, Mitten, Hoehen (0..1, geglaettet; ohne Ton 0)
uniform float uBeat;   // Schlag: springt auf 1 und klingt in ca. 0,3 s ab
uniform float uAT;     // Zeit, die mit der Musik schneller laeuft (ohne Ton = uT)
uniform sampler2D uGlyph;  // Zeichenatlas fuer "matrix" (Einheit 3)
uniform sampler2D uOver;   // vom Rechner je Bild gezeichnete Flaechen (Einheit 5): Atlas 3 x 2 Flaechen zu 64 x 64 (Spalte = Achse x/y/z, Zeile 0 = +, 1 = -)
vec3 overlay(vec3 P) {
  vec3 aP = abs(P);
  float mx = max(aP.x, max(aP.y, aP.z));
  vec3 nr = step(vec3(mx - 0.0001), aP);                // Normalenachse der Flaeche
  float ax = nr.y + 2.0 * nr.z;
  float neg = dot(P, nr) < 0.0 ? 1.0 : 0.0;
  float u = dot(P, vec3(nr.z, nr.x, nr.y));
  float v = dot(P, vec3(nr.y, nr.z, nr.x));
  return texture2D(uOver, vec2((ax * 64.0 + (u * 0.5 + 0.5) * 64.0) * (1.0 / 192.0), (neg * 64.0 + (v * 0.5 + 0.5) * 64.0) * (1.0 / 128.0))).rgb;
}
uniform sampler2D uPal;    // Farbverlaeufe, 16 Zeilen zu 256 (Einheit 4)
uniform vec4 uP[80];       // Parameter, die der Rechner je Bild liefert (z. B. Lage der Glasscheiben, Ecken des Tesserakts)
float st(float x) { return sin(6.2831853 * x); }   // Sinus in Umdrehungen

vec3 cubePos() {
  vec2 f = gl_FragCoord.xy - vec2(0.5);
  float px = f.x - uOff.x;
  float py = 63.0 - (f.y - uOff.y);
  return uO + px * uX + py * uY;
}
vec3 hue(float h) {
  vec3 k = fract(vec3(0.0, 2.0 / 3.0, 1.0 / 3.0) + h);
  return clamp(abs(k * 6.0 - 3.0) - 1.0, 0.0, 1.0);
}
float hash3(vec3 p) {
  p = fract(p * 0.3183099 + vec3(0.1, 0.2, 0.3));
  p *= 17.0;
  return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}
// Rauschen aus Hashes: 8 Hashes je Aufruf, teuer (Original-Shader und PI_CUBE_NOISE=hash)
float noise3h(vec3 x) {
  vec3 i = floor(x);
  vec3 f = fract(x);
  f = f * f * (3.0 - 2.0 * f);
  return mix(mix(mix(hash3(i), hash3(i + vec3(1, 0, 0)), f.x), mix(hash3(i + vec3(0, 1, 0)), hash3(i + vec3(1, 1, 0)), f.x), f.y),
             mix(mix(hash3(i + vec3(0, 0, 1)), hash3(i + vec3(1, 0, 1)), f.x), mix(hash3(i + vec3(0, 1, 1)), hash3(i + vec3(1, 1, 1)), f.x), f.y), f.z);
}
float fbmh(vec3 p) {
  float a = 0.5, s = 0.0;
  for (int i = 0; i < 4; i++) { s += a * noise3h(p); p = p * 2.03 + vec3(1.7, 9.2, 3.1); a *= 0.5; }
  return s;
}
#ifdef NOISE_TEX
// Rauschen aus einer 256x256-Textur (Kanal r = Zufall, g = dieselbe Ebene um (37,17) verschoben, so sind zwei z-Ebenen ein Zugriff):
// die Grafikkarte interpoliert in x/y selbst, es bleibt eine Mischung in z. Ein Zugriff statt 8 Hashes.
uniform sampler2D uNoise;
float noise3(vec3 x) {
  vec3 i = floor(x);
  vec3 f = fract(x);
  f = f * f * (3.0 - 2.0 * f);
  vec2 uv = i.xy + vec2(37.0, 17.0) * i.z + f.xy;
  vec2 rg = texture2D(uNoise, (uv + 0.5) * (1.0 / 256.0)).xy;
  return mix(rg.x, rg.y, f.z);
}
#else
float noise3(vec3 x) { return noise3h(x); }
#endif
float fbm2(vec3 p) {
  float s = 0.5 * noise3(p);
  p = p * 2.03 + vec3(1.7, 9.2, 3.1);
  return (s + 0.25 * noise3(p)) * 1.25;  // Faktor: gleicher Mittelwert wie bei 4 Stufen
}
float fbm3(vec3 p) {
  float s = 0.5 * noise3(p);
  p = p * 2.03 + vec3(1.7, 9.2, 3.1);
  s += 0.25 * noise3(p);
  p = p * 2.03 + vec3(1.7, 9.2, 3.1);
  return (s + 0.125 * noise3(p)) * 1.0714;
}
// Schwerkraft: vom IMU, ohne Messwert steht der Wuerfel auf der Ecke (1,1,1) oben, "unten" ist dann die Gegenecke
vec3 gdown() { float l = length(uDown); return l > 0.2 ? uDown / l : -vec3(0.57735); }
vec3 shade(vec3 P);
void main() { gl_FragColor = vec4(clamp(shade(cubePos()), 0.0, 1.0), 1.0); }
)";


// Farbverlaeufe wie bei den CPU-Animationen: alle 45 s wechselt die Palette (5 s Ueberblendung), die Auswahl steuert der Shader (palN/palRowOf)
const char *kPalChunk = R"(
float palN();
float palRowOf(float i);
vec3 palRow(float x, float row) { return texture2D(uPal, vec2(x, (row + 0.5) * 0.0625)).rgb; }
vec3 palMix(float x, float t) {
  float seg = floor(t * (1.0 / 45.0));
  float ft = t - seg * 45.0;
  float n = palN();
  float a = palRowOf(floor(n * hash3(vec3(seg, 2.7, 9.1))));
  float b = palRowOf(floor(n * hash3(vec3(seg + 1.0, 2.7, 9.1))));
  float f = clamp((ft - 40.0) * 0.2, 0.0, 1.0);
  f = f * f * (3.0 - 2.0 * f);
  x = fract(x);
  vec3 ca = palRow(x, a);
  return f > 0.0 ? mix(ca, palRow(x, b), f) : ca;
}
)";

struct ShaderDef {
  const char *name;
  const char *about;
  const char *body;
};

const ShaderDef kShaders[] = {
    {"position", "Testbild: Farbe = Raumposition (zeigt, ob Flaechen und Kanten stimmen)", R"(
vec3 shade(vec3 P) { return 0.5 + 0.5 * P; }
)"},
    {"plasma", "3D-Plasma: Summe von Sinuswellen im Raum, Regenbogenfarben, laeuft nahtlos ueber alle Kanten", R"(
vec3 shade(vec3 P) {
  float t = uT;
  float v = sin(P.x * 3.1 + t * 0.9) + sin(P.y * 3.7 - t * 1.1) + sin(P.z * 3.3 + t * 0.7)
          + sin(length(P) * 4.5 - t * 1.6) + sin((P.x + P.y + P.z) * 2.2 + t * 0.5);
  float h = v * 0.22 + t * 0.03;
  float b = 0.50 + 0.50 * sin(v * 1.9 + t);
  return pow(hue(h), vec3(1.6)) * (0.25 + 1.1 * b);
}
)"},
    {"nebel", "Nebel: verwirbeltes 3D-Rauschen (Domain-Warping), fliesst in Richtung der Schwerkraft", R"(
vec3 shade(vec3 P) {
  vec3 q = P * 1.6 + gdown() * (uT * 0.10 + uShake);
  float w = fbm3(q + vec3(0.0, uT * 0.05, 0.0));
  float n = fbm3(q * 1.3 + 2.2 * vec3(w, fbm2(q + 5.2), w * 0.7));
  float glow = smoothstep(0.30, 0.80, n);
  vec3 c = mix(vec3(0.01, 0.02, 0.20), vec3(0.15, 0.35, 1.0), smoothstep(0.20, 0.45, n));
  c = mix(c, vec3(0.90, 0.10, 0.65), smoothstep(0.42, 0.62, n));
  c = mix(c, vec3(1.0, 0.70, 0.15), smoothstep(0.60, 0.82, n));
  return c * (0.15 + 1.65 * glow);
}
)"},
    {"nebel-original", "Nebel: verwirbeltes 3D-Rauschen (Domain-Warping), fliesst in Richtung der Schwerkraft (Original ohne Beschleunigung, zum Vergleichen)", R"(
vec3 shade(vec3 P) {
  vec3 q = P * 1.6 + gdown() * (uT * 0.10 + uShake);
  float w = fbmh(q + vec3(0.0, uT * 0.05, 0.0));
  float n = fbmh(q * 1.3 + 2.2 * vec3(w, fbmh(q + 5.2), w * 0.7));
  float glow = smoothstep(0.30, 0.80, n);
  vec3 c = mix(vec3(0.01, 0.02, 0.20), vec3(0.15, 0.35, 1.0), smoothstep(0.20, 0.45, n));
  c = mix(c, vec3(0.90, 0.10, 0.65), smoothstep(0.42, 0.62, n));
  c = mix(c, vec3(1.0, 0.70, 0.15), smoothstep(0.60, 0.82, n));
  return c * (0.15 + 1.5 * glow);
}
)"},
    {"tiefe", "Schwerer Test: volumetrischer Raymarch durch ein Kaliset-Fraktal (Idee nach Kalis Star-Nest), vom Mittelpunkt in Pixelrichtung", R"(
vec3 shade(vec3 P) {
  vec3 dir = normalize(P);
  vec3 from = vec3(1.0, 0.5, 0.5) + vec3(0.021, 0.014, 0.032) * uT * 6.0;
  float s = 0.1, fade = 1.0;
  vec3 v = vec3(0.0);
  for (int r = 0; r < 10; r++) {
    vec3 p = from + s * dir * 0.5;
    p = abs(vec3(0.85) - mod(p, vec3(1.7)));
    float pa = 0.0, a = 0.0;
    for (int i = 0; i < 9; i++) {
      p = abs(p) / dot(p, p) - 0.53;
      float na = length(p);
      a += abs(na - pa);
      pa = na;
    }
    float dm = max(0.0, 0.3 - a * a * 0.001);
    a = a * a * a;
    if (r > 2) fade *= 1.0 - dm;
    v += vec3(fade);
    v += vec3(s, s * s, s * s * s * s) * a * 0.0021 * fade;
    fade *= 0.73;
    s += 0.14;
  }
  v = mix(vec3(length(v)), v, 0.8);
  return 1.0 - exp(-v * 0.053);
}
)"},
    {"tiefe-original", "Schwerer Test: volumetrischer Raymarch durch ein Kaliset-Fraktal (Idee nach Kalis Star-Nest), vom Mittelpunkt in Pixelrichtung (Original ohne Beschleunigung, zum Vergleichen)", R"(
vec3 shade(vec3 P) {
  vec3 dir = normalize(P);
  vec3 from = vec3(1.0, 0.5, 0.5) + vec3(0.021, 0.014, 0.032) * uT * 6.0;
  float s = 0.1, fade = 1.0;
  vec3 v = vec3(0.0);
  for (int r = 0; r < 14; r++) {
    vec3 p = from + s * dir * 0.5;
    p = abs(vec3(0.85) - mod(p, vec3(1.7)));
    float pa = 0.0, a = 0.0;
    for (int i = 0; i < 12; i++) {
      p = abs(p) / dot(p, p) - 0.53;
      float na = length(p);
      a += abs(na - pa);
      pa = na;
    }
    float dm = max(0.0, 0.3 - a * a * 0.001);
    a = a * a * a;
    if (r > 2) fade *= 1.0 - dm;
    v += vec3(fade);
    v += vec3(s, s * s, s * s * s * s) * a * 0.0015 * fade;
    fade *= 0.73;
    s += 0.1;
  }
  v = mix(vec3(length(v)), v, 0.8);
  return 1.0 - exp(-v * 0.05);
}
)"},
    {"feuer", "Feuer: Flammen steigen gegen die Schwerkraft auf, oben zuenden sie aus, Rauschen laeuft ueber alle Kanten", R"(
vec3 shade(vec3 P) {
  vec3 up = -gdown();
  float y = clamp((dot(P, up) + 1.2) / 2.9, 0.0, 1.0);     // 0 unten .. 1 oben
  vec3 q = P * 2.0 - up * uT * 1.15;
  float w = fbm3(q * 1.7 + vec3(0.0, uT * 0.15, 3.0));
  float n = fbm3(q + 0.9 * vec3(w, fbm2(q * 1.4 + 7.1), w * 0.6));
  float f = clamp((n * 1.45 - y * 1.55 + 0.05) * 1.9, 0.0, 1.3);
  vec3 c = vec3(0.0);
  c = mix(c, vec3(0.55, 0.02, 0.0), smoothstep(0.0, 0.35, f));
  c = mix(c, vec3(1.0, 0.35, 0.0), smoothstep(0.30, 0.65, f));
  c = mix(c, vec3(1.0, 0.85, 0.15), smoothstep(0.60, 0.95, f));
  c = mix(c, vec3(1.0, 1.0, 0.8), smoothstep(0.95, 1.30, f));
  return c * (1.0 + uShake * 0.5);
}
)"},
    {"feuer-original", "Feuer: Flammen steigen gegen die Schwerkraft auf, oben zuenden sie aus, Rauschen laeuft ueber alle Kanten (Original ohne Beschleunigung, zum Vergleichen)", R"(
vec3 shade(vec3 P) {
  vec3 up = -gdown();
  float y = clamp((dot(P, up) + 1.2) / 2.9, 0.0, 1.0);     // 0 unten .. 1 oben
  vec3 q = P * 2.0 - up * uT * 1.15;
  float w = fbmh(q * 1.7 + vec3(0.0, uT * 0.15, 3.0));
  float n = fbmh(q + 0.9 * vec3(w, fbmh(q * 1.4 + 7.1), w * 0.6));
  float f = clamp((n * 1.45 - y * 1.55 + 0.05) * 1.9, 0.0, 1.3);
  vec3 c = vec3(0.0);
  c = mix(c, vec3(0.55, 0.02, 0.0), smoothstep(0.0, 0.35, f));
  c = mix(c, vec3(1.0, 0.35, 0.0), smoothstep(0.30, 0.65, f));
  c = mix(c, vec3(1.0, 0.85, 0.15), smoothstep(0.60, 0.95, f));
  c = mix(c, vec3(1.0, 1.0, 0.8), smoothstep(0.95, 1.30, f));
  return c * (1.0 + uShake * 0.5);
}
)"},
    {"tunnel", "Tunnel: Flug entlang der Hochachse, Ringe und Streifen wandern von der oberen und unteren Ecke ueber die Flaechen", R"(
vec3 shade(vec3 P) {
  vec3 ax = -gdown();
  vec3 d = normalize(P);
  float z = acos(clamp(dot(d, ax), -1.0, 1.0));
  float zz = min(z, 3.14159 - z);                          // beide Haelften gleich: oben und unten je ein Tunnel
  vec3 ref = abs(ax.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
  vec3 e1 = normalize(cross(ax, ref));
  vec3 e2 = cross(ax, e1);
  float a = atan(dot(d, e2), dot(d, e1));                  // Winkel um die Achse
  float depth = 1.0 / (zz + 0.12);
  float rings = 0.5 + 0.5 * sin(depth * 3.2 - uT * 3.0);
  float spokes = 0.5 + 0.5 * sin(a * 6.0 + depth * 1.4 + uT * 0.8);
  float v = pow(rings, 2.0) * 0.8 + pow(spokes, 6.0) * 0.6;
  vec3 col = hue(depth * 0.09 + uT * 0.06 + (z > 1.5708 ? 0.5 : 0.0));
  float fog = smoothstep(0.0, 0.5, zz);                    // Tunnelende in der Mitte der Spitze dunkel
  return col * v * (0.25 + 0.9 * fog) + vec3(0.04, 0.0, 0.08) * fog;
}
)"},
    {"wellen", "Wellen: drei wandernde Quellen schicken Ringe ueber die Oberflaeche, sie laufen ueber die Kanten und ueberlagern sich", R"(
vec3 shade(vec3 P) {
  float t = uT * 0.45;
  vec3 s1 = 1.25 * normalize(vec3(sin(t * 1.0), cos(t * 0.8), sin(t * 0.6 + 1.0)));
  vec3 s2 = 1.25 * normalize(vec3(cos(t * 0.7 + 2.0), sin(t * 0.9 + 1.0), cos(t * 1.1)));
  vec3 s3 = 1.25 * normalize(vec3(sin(t * 0.5 + 4.0), sin(t * 1.2), cos(t * 0.9 + 3.0)));
  float k = 7.5 - uShake * 3.0;
  float v = sin(length(P - s1) * k - uT * 3.2) / (1.0 + length(P - s1))
          + sin(length(P - s2) * k - uT * 2.7 + 1.0) / (1.0 + length(P - s2))
          + sin(length(P - s3) * k - uT * 3.6 + 2.0) / (1.0 + length(P - s3));
  float b = pow(clamp(0.5 + 0.55 * v, 0.0, 1.0), 2.4);
  vec3 col = mix(vec3(0.0, 0.25, 0.9), vec3(0.0, 0.95, 0.9), 0.5 + 0.5 * sin(dot(P, vec3(1.0, 0.7, 0.4)) * 1.5 + uT * 0.3));
  return col * (0.04 + 1.3 * b) + vec3(1.0) * pow(b, 6.0) * 0.5;
}
)"},
    {"lava", "Lavalampe: weiche Metaball-Blasen steigen gegen die Schwerkraft auf, sinken wieder und verschmelzen, auch ueber die Kanten", R"(
vec3 shade(vec3 P) {
  vec3 up = -gdown();
  vec3 ref = abs(up.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
  vec3 e1 = normalize(cross(up, ref));
  vec3 e2 = cross(up, e1);
  float f = 0.0;
  for (int i = 0; i < 6; i++) {
    float fi = float(i);
    float ph = uT * (0.22 + 0.05 * fi) + fi * 2.1;
    float hgt = 1.15 * sin(ph);                              // steigt und sinkt entlang der Hochachse
    float ang = fi * 1.9 + uT * 0.07;
    vec3 c = up * hgt + (e1 * cos(ang) + e2 * sin(ang)) * (0.55 + 0.25 * sin(ph * 0.7 + fi));
    vec3 d = P - c;
    f += (0.24 + 0.03 * fi) / (dot(d, d) + 0.04);
  }
  f += uShake * 0.2;
  float body = smoothstep(1.05, 1.35, f);
  float rim = smoothstep(0.70, 1.05, f) - body;
  float hy = clamp(dot(P, up) * 0.35 + 0.5, 0.0, 1.0);
  vec3 core = mix(vec3(1.0, 0.15, 0.35), vec3(1.0, 0.65, 0.10), hy);
  vec3 bg = mix(vec3(0.02, 0.0, 0.08), vec3(0.10, 0.0, 0.18), hy);
  return bg + core * body * 1.1 + vec3(1.0, 0.4, 0.6) * rim * 0.55;
}
)"},
    {"matrix", "Matrix-Zeichen: gespiegelte Katakana, Ziffern und Symbole regnen in senkrechten Spalten ueber die drei oberen Flaechen und weiter auf die unteren (wie im Film)", R"(
// Projektion entlang der Schwerkraft auf die Ecke, Spalten laufen im Bild senkrecht nach unten.
// Zeichenraster 0,20 x 0,27 Wuerfeleinheiten (rund 16 Spalten ueber die Ecke). Der Atlas hat 64 Zeichen (8 x 8).
const float MZ = 1.5;                                  // Verkleinerung gegenueber dem alten Raster
const float CWID = 0.30 / MZ;
const float CHGT = 0.40 / MZ;
float glyphCov(float idx, vec2 uv) {
  float gx = mod(idx, 8.0);
  float gy = floor(idx * 0.125);
  return texture2D(uGlyph, (vec2(gx, gy) + uv) * 0.125).r;
}
vec3 shade(vec3 P) {
  vec3 up = -gdown();
  vec3 ref = abs(up.z) < 0.9 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
  vec3 e2 = normalize(ref - up * dot(ref, up));
  vec3 e1 = cross(e2, up);
  float sx = dot(P, e1);
  float lowerF = 1.0;
  if (dot(P, up) < 0.0) { sx = -sx; lowerF = 0.55; }   // untere Flaechen: gespiegelt, dunkler
  float x = sx / CWID + 50.0;
  float y = -dot(P, e2) / CHGT + 3.6 * MZ;               // Zeilenkoordinate, waechst nach unten (sichtbar rund 0..10)
  float cx = floor(x);
  float r = floor(y);
  vec2 cu = vec2(fract(x), fract(y));
  vec3 outc = vec3(0.0);
  for (int k = 0; k < 3; k++) {                          // drei Tropfen je Spalte, damit die Spalten dicht werden
    float fk = float(k);
    float h1 = hash3(vec3(cx, fk, 1.3));
    float h2 = hash3(vec3(cx, fk, 7.1));
    float h3 = hash3(vec3(cx, fk, 3.7));
    float speed = (2.5 + 6.5 * h1) * MZ;                  // Zeilen pro Sekunde
    float len = (4.0 + 7.0 * h2) * MZ;                    // Schweiflaenge in Zeilen
    float period = 9.0 * MZ + len + 7.0 * h3;            // sichtbare Hoehe (rund 10 Zeilen) + Schweif + Pause
    float hp = mod(uT * speed + h3 * 97.0, period) - 2.0;
    float dd = floor(hp) - r;                            // Zeilen hinter dem Kopf
    if (dd >= 0.0 && dd < len) {
      float b = pow(1.0 - dd / len, 1.7);
      float rate = dd < 0.5 ? 14.0 : 2.0 + 2.0 * h2;     // der Kopf wechselt schnell das Zeichen
      float idx = floor(64.0 * hash3(vec3(cx, r, fk * 5.0 + floor(uT * rate + h1 * 10.0))));
      float flick = 0.8 + 0.2 * hash3(vec3(r, cx, floor(uT * 6.0)));
      float cov = smoothstep(0.2, 0.8, glyphCov(idx, cu));
      vec3 tint = dd < 0.5 ? vec3(0.80, 1.0, 0.85) : vec3(0.0, 1.0, 0.28) * (0.12 + 0.88 * b) * flick;
      outc = max(outc, tint * cov);
    }
  }
  return outc * lowerF;
}
)"},
    {"seifenblase", "Seifenblase (GL, 64x64 je Flaeche): Interferenzfarben eines duennen Films, verwirbelt und nach unten ablaufend; Farbwelten wechseln", R"(
float palN() { return 4.0; }
float palRowOf(float i) { return i < 0.5 ? 0.0 : (i < 1.5 ? 3.0 : (i < 2.5 ? 5.0 : 4.0)); }
vec3 shade(vec3 P) {
  float t = uT + 131.0;
  vec3 up = -gdown();
  vec3 w = vec3(st(P.y * 0.55 + t * 0.021), st(P.z * 0.55 - t * 0.017 + 0.3), st(P.x * 0.55 + t * 0.019 + 0.6));
  vec3 q = P + 0.45 * w;
  float f1 = st(q.x * 0.7 + q.y * 0.45 + t * 0.013);
  float f2 = st(q.y * 0.9 - q.z * 0.6 + 0.5 - t * 0.016);
  float f3 = st(q.z * 1.1 + q.x * 0.4 + t * 0.011);
  float th = f1 + 0.7 * f2 + 0.5 * f3 - 0.55 * dot(P, up);   // oben duenner
  return palMix((th * 75.0 + 128.0 + t * 3.0) * (1.0 / 256.0), t);
}
)"},
    {"marmor", "Marmor (GL, 64x64 je Flaeche): verwirbelte Adern wie in Marmor oder Achat, feine Nebenadern, Farbwelt wechselt", R"(
float palN() { return 5.0; }
float palRowOf(float i) { return i < 0.5 ? 6.0 : (i < 1.5 ? 7.0 : (i < 2.5 ? 1.0 : (i < 3.5 ? 2.0 : 4.0))); }
vec3 shade(vec3 P) {
  float t = uT + 87.0;
  float x = P.x, y = P.y, z = P.z;
  float wx = st(y * 0.9 + t * 0.02) + 0.5 * st(z * 1.9 + 0.2 - t * 0.015);
  float wy = st(z * 0.9 + 0.33 - t * 0.018) + 0.5 * st(x * 1.9 + 0.7 + t * 0.012);
  float wz = st(x * 0.9 + 0.66 + t * 0.016) + 0.5 * st(y * 1.9 + 0.1 - t * 0.02);
  float a = x + 0.35 * wx, b = y + 0.35 * wy, c = z + 0.35 * wz;
  float turb = 0.5 * (wx * wy + wz);
  float s0 = a + 0.6 * b + 0.3 * c;
  float v = 0.5 + 0.5 * st(0.3 * s0 + 0.22 * turb + t * 0.006);
  float dv = 2.0 * v - 1.0;
  float ridge = 1.0 - dv * dv;
  ridge = ridge * ridge;
  float base = 0.5 + 0.5 * st(c * 0.25 + b * 0.2 + wx * 0.12 + 0.3);
  float fine = 1.0 - abs(st(0.9 * s0 + 0.4 * turb + 0.13 + t * 0.004));   // feine Nebenadern, erst bei 64 x 64 sichtbar
  fine = fine * fine * fine * fine * fine * fine;
  float idx = 0.56 * ridge + 0.34 * base + 0.16 * fine;
  return palMix(idx, t);
}
)"},
    {"kaleidoskop", "Kaleidoskop (GL, 64x64 je Flaeche): Mandalas in der Grundzelle der 48fachen Wuerfel-Spiegelsymmetrie, laufen ueber alle Flaechen", R"(
float palN() { return 8.0; }
float palRowOf(float i) { return i; }
vec3 shade(vec3 P) {
  float t = uT + 211.0;
  vec3 q = abs(P);
  float a = max(max(q.x, q.y), q.z), c = min(min(q.x, q.y), q.z);
  float b = q.x + q.y + q.z - a - c;                 // a >= b >= c
  float r2 = a * a + b * b + c * c;
  float v = 0.5 * st((a - b) * 2.2 + t * 0.05) + 0.4 * st((b - c) * 3.1 - t * 0.043) + 0.4 * st(c * 3.6 + a * 1.4 + t * 0.031) + 0.5 * st(r2 * 1.6 - t * 0.06);
  return palMix((v * 70.0 + 128.0 + t * 5.0) * (1.0 / 256.0), t);
}
)"},
    {"moire", "Moire (GL, 64x64 je Flaeche): drei wandernde Wellenquellen ueberlagern sich zu Interferenzringen", R"(
float palN() { return 5.0; }
float palRowOf(float i) { return i < 0.5 ? 3.0 : (i < 1.5 ? 1.0 : (i < 2.5 ? 0.0 : (i < 3.5 ? 2.0 : 7.0))); }
vec3 shade(vec3 P) {
  float t = uT + 41.0;
  float v = 0.0;
  for (int i = 0; i < 3; i++) {
    float fi = float(i);
    vec3 s = 1.15 * vec3(st(t * 0.021 * (1.0 + fi * 0.3) + fi * 0.33), st(t * 0.017 * (1.0 + fi * 0.4) + 0.2 + fi * 0.41), st(t * 0.013 * (1.0 + fi * 0.5) + 0.5 + fi * 0.27));
    v += st(length(P - s) * 3.0 - t * 0.18 * (1.0 + 0.2 * fi));
  }
  return palMix((v * 42.0 + 128.0) * (1.0 / 256.0), t);
}
)"},
    {"chladni", "Chladni (GL, 64x64 je Flaeche): stehende Wellen, leuchtende Knotenlinien wie Sand auf einer schwingenden Platte, die Schwingungsform wechselt fliessend (alle 10 s)", R"(
float palN() { return 8.0; }
float palRowOf(float i) { return i; }
float cm(float seg, float k) { return 1.0 + floor(6.0 * hash3(vec3(seg, k, 5.3))); }
vec3 cmodes(float seg) {
  vec3 m = vec3(cm(seg, 0.0), cm(seg, 1.0), cm(seg, 2.0));
  if (m.x == m.y && m.y == m.z) m.z = mod(m.z, 6.0) + 1.0;
  return m;
}
float cval(vec3 m, vec3 P) {
  vec3 a = P * 3.14159265;
  return cos(m.x * a.x) * cos(m.y * a.y) * cos(m.z * a.z) + cos(m.y * a.x) * cos(m.z * a.y) * cos(m.x * a.z) + cos(m.z * a.x) * cos(m.x * a.y) * cos(m.y * a.z);
}
vec3 shade(vec3 P) {
  float t = uT + 77.0;
  float seg = floor(t * 0.1);
  float s = (t - seg * 10.0) * 0.1;
  s = s * s * (3.0 - 2.0 * s);
  float val = mix(cval(cmodes(seg), P), cval(cmodes(seg + 1.0), P), s);
  float w = 0.22 + 0.05 * st(t * 0.07);               // Linienbreite atmet
  float x = val / w;
  float line = exp(-x * x);
  vec3 c = palMix((val * 38.0 + 128.0 + t * 6.0) * (1.0 / 256.0), t) * 0.25;
  return min(c + line * (vec3(0.667) + c), vec3(1.0));
}
)"},
    {"buntglas", "Buntglas (GL, 64x64 je Flaeche): Voronoi-Scheiben wandern wie Bleiglas, duenne dunkle Bleilinien, leuchtende Scheiben", R"(
float palN() { return 8.0; }
float palRowOf(float i) { return i; }
vec3 shade(vec3 P) {
  float t = uT + 53.0;
  float d1 = 1e9, d2 = 1e9, hue = 0.0;
  for (int i = 0; i < 12; i++) {
    vec3 d = P - uP[i].xyz;
    float dd = dot(d, d);
    if (dd < d1) { d2 = d1; d1 = dd; hue = uP[i].w; } else if (dd < d2) { d2 = dd; }
  }
  float mg = sqrt(d2) - sqrt(d1);                    // 0 genau auf der Grenze zweier Scheiben
  float lead = smoothstep(0.004, 0.05, mg);          // Bleilinie
  float sh = 1.0 - 0.25 * clamp(d1 * (1.0 / 0.9), 0.0, 1.0);   // Mitte der Scheibe heller
  return palMix((hue + t * 4.0) * (1.0 / 256.0), t) * (sh * lead);
}
)"},
    {"galaxie", "Galaxie (GL, 64x64 je Flaeche): zwei Spiralarme um die Raumdiagonale, helle Kerne an den Ecken, feiner Sternenstaub mit weichem Glimmen", R"(
float palN() { return 1.0; }               // nur fuer den gemeinsamen Palettenbaustein, die Galaxie hat eine feste Palette
float palRowOf(float i) { return 0.0; }
vec3 shade(vec3 P) {
  float t = uT;
  vec3 up = -gdown();
  vec3 ref = abs(up.z) < 0.9 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
  vec3 e2 = normalize(ref - up * dot(ref, up));
  vec3 e1 = cross(e2, up);
  float ang = atan(dot(P, e2), dot(P, e1)) * 0.15915494;        // Umdrehungen um die Diagonale
  float hn = 512.0 * (1.0 - clamp(abs(dot(P, up)) * 0.57735027, 0.0, 1.0));   // Abstand zur naeheren Ecke, 0..512
  float ph = 2.0 * (ang - t * 0.035) + hn * (1.25 / 256.0);     // zwei Arme, Spirale
  float arm = 0.5 + 0.5 * sin(6.2831853 * ph);
  arm *= arm;
  float core = hn < 140.0 ? (140.0 - hn) * (1.0 / 140.0) : 0.0;
  float env = max(0.12, 1.0 - hn * (1.0 / 600.0));
  float val = arm * env * env * 200.0 + core * core * 255.0;
  // Sternenstaub: je Zelle (ca. 3 Pixel) eine eigene Dauer und Phase; in jedem Durchgang kommt mit etwa 30 % ein Stern an einer
  // neuen Stelle, die Helligkeit folgt einer weichen Glocke. Die Lage ist feiner als die Pixel, daher weiches Glimmen.
  vec3 nrm = step(vec3(0.97), abs(P));                           // Flaechennormale
  vec3 cell = floor(P * (1.0 / 0.09));
  vec3 cid = cell * (vec3(1.0) - nrm);
  float hs = hash3(cid + vec3(1.0, 2.0, 3.0));
  float hs2 = hash3(cid + vec3(5.1, 7.3, 2.9));
  float cyc = t / (2.5 + 4.0 * hs) + hs2;
  float n = floor(cyc);
  float x = cyc - n;
  float hh = hash3(cid + vec3(n * 0.37 + 11.0, 3.3, 1.9));
  if (hh < 0.30) {
    vec3 jit = (vec3(hash3(cid + vec3(n, 1.0, 4.0)), hash3(cid + vec3(n, 8.0, 2.0)), hash3(cid + vec3(n, 5.0, 6.0))) - 0.5) * 0.5;
    vec3 dd = (P - (cell + 0.5 + jit) * 0.09) * (vec3(1.0) - nrm);
    float g = exp(-dot(dd, dd) * (1.0 / (2.0 * 0.013 * 0.013)));
    float s = sin(3.14159265 * x);
    val += (70.0 + 63.0 * hash3(cid + vec3(n, 9.0, 9.0))) * (0.3 + 0.7 * arm) * s * s * g;
  }
  float xx = clamp(val * (1.0 / 255.0), 0.0, 0.99);
  return palRow(xx + 0.002, 8.0);
}
)"},
    {"tesserakt", "Tesserakt (GL, 64x64 je Flaeche): drehender 4D-Wuerfel als Drahtmodell, weiche Linien, Farbe nach Tiefe, helle Ecken (Linien zeichnet der Rechner in eine Textur)", R"(
vec3 shade(vec3 P) { return overlay(P); }
)"},
    {"sterne", "Sternenhimmel (GL, 64x64 je Flaeche): Milchstrasse, funkelnde Sterne mit weichem Glimmen, grosse Sterne mit Kreuz, Sternschnuppen", R"(
vec3 shade(vec3 P) {
  float t = uT + 29.0;
  vec3 nrm = step(vec3(0.97), abs(P));
  vec3 msk = vec3(1.0) - nrm;
  vec3 n = normalize(vec3(0.35, 0.88, -0.32));
  float s = dot(P, n);
  float band = exp(-10.6 * s * s);
  float dust = band * (10.0 + 14.0 * noise3(P * 13.0 + vec3(3.0))) * (1.0 / 255.0);
  vec3 col = vec3(0.004 + dust * 0.5, 0.008 + dust * 0.5, 0.031 + dust);
  // Sterne: eine Zelle (ca. 1,3 Pixel) hat mit wenigen Prozent einen Stern, in der Milchstrasse mehr
  vec3 cell = floor(P * (1.0 / 0.04));
  vec3 cid = cell * msk;
  float h1 = hash3(cid + vec3(1.0, 2.0, 3.0));
  if (h1 < 0.038 + 0.05 * band) {
    float h2 = hash3(cid + vec3(5.1, 7.3, 2.9));
    float h3 = hash3(cid + vec3(8.2, 1.7, 6.4));
    float h4 = hash3(cid + vec3(2.2, 9.1, 4.4));
    vec3 jit = (vec3(hash3(cid + vec3(4.0, 1.0, 7.0)), hash3(cid + vec3(6.0, 3.0, 2.0)), hash3(cid + vec3(9.0, 5.0, 1.0))) - 0.5) * 0.6;
    vec3 dd = (P - (cell + 0.5 + jit) * 0.04) * msk;
    float g = exp(-dot(dd, dd) * (1.0 / (2.0 * 0.014 * 0.014)));
    float tw = (150.0 + 105.0 * sin(t * (0.588 * (1.0 + floor(h3 * 4.0))) + h2 * 6.2831853)) * (1.0 / 255.0);
    float br = tw * (0.31 + 0.5 * h4) * 1.6 * g;
    vec3 sc = h3 < 0.62 ? vec3(0.84, 0.88, 1.0) : (h3 < 0.87 ? vec3(1.0, 0.86, 0.47) : vec3(1.0, 0.43, 0.27));
    col += sc * br;
  }
  // grosse Sterne mit Kreuz (nur auf der eigenen Flaeche)
  for (int i = 0; i < 16; i++) {
    float same = dot(step(vec3(0.97), abs(uP[i].xyz)), nrm);
    vec3 d = P - uP[i].xyz;
    float r2 = dot(d, d);
    if (same * (1.0 - step(0.6, r2)) > 0.5) {
    float tw2 = 0.6 + 0.4 * sin(t * (0.9 + 0.2 * mod(float(i), 5.0)) + uP[i].w);
    float core = exp(-r2 * (1.0 / (2.0 * 0.018 * 0.018)));
    float cx = exp(-abs(d.x) * 22.0 - (r2 - d.x * d.x) * 3000.0) + exp(-abs(d.y) * 22.0 - (r2 - d.y * d.y) * 3000.0) + exp(-abs(d.z) * 22.0 - (r2 - d.z * d.z) * 3000.0);
    col += vec3(1.0, 0.98, 0.92) * ((core + 0.35 * cx) * tw2);
    }
  }
  // Sternschnuppen: Kopf auf einem Grosskreis, Schweif dahinter
  vec3 ph = normalize(P);
  for (int m = 0; m < 3; m++) {
    vec4 A = uP[16 + 2 * m];
    vec4 K = uP[17 + 2 * m];
    if (K.w > 0.0) {
      float phi = atan(dot(ph, K.xyz), dot(ph, A.xyz));
      float dl = mod(A.w - phi + 3.14159265, 6.2831853) - 3.14159265;
      if (dl > -0.02 && dl < 1.0) {
        float lat = dot(P, cross(A.xyz, K.xyz));
        float g = exp(-lat * lat * (1.0 / (2.0 * 0.022 * 0.022)));
        float tr = exp(-max(dl, 0.0) * 3.5) * K.w;
        col += vec3(1.0, 0.92, 0.78) * (tr * g * 1.1);
      }
    }
  }
  return min(col, vec3(1.0));
}
)"},
    {"plasmasturm", "Plasma-Sturm (GL, 64x64 je Flaeche): fast schwarzer Wuerfel, auf dem sich wenige dicke, seidig gefaltete Leuchtbaender langsam winden, die Farbe wandert entlang des Bandes durch den Regenbogen; Schuetteln = Sturm", R"(
vec3 shade(vec3 P) {
  float sp = 1.0 + 2.5 * uShake;
  float t = uAT * sp;                                  // laeuft mit der Musik schneller
  float aw = 0.4 * uAud.y + 0.3 * uAud.z;              // Bass und Mitten verzerren staerker
  vec3 q = P * 0.62;
  // Verzerrung: je Band ein eigenes, langsam wanderndes Raumfeld (grosse, ruhige Falten)
  vec3 w1 = vec3(fbm2(q + vec3(0.0, t * 0.08, 0.0)), fbm2(q + vec3(5.2, 1.3, t * 0.06)), fbm2(q + vec3(1.7, 9.2, -t * 0.07)));
  vec3 r1 = q + (1.7 + 1.2 * uShake + aw) * (w1 - 0.37);
  float n1 = fbm3(r1 * 0.95 + vec3(0.0, 0.0, t * 0.04));
  vec3 w2 = vec3(fbm2(q * 1.1 + vec3(8.3, -t * 0.06, 2.1)), fbm2(q * 1.1 + vec3(2.9, 6.1, t * 0.05)), fbm2(q * 1.1 + vec3(t * 0.04, 3.3, 7.7)));
  vec3 r2 = q * 1.05 + (1.6 + 1.2 * uShake + aw) * (w2 - 0.37);
  float n2 = fbm3(r2 * 1.0 + vec3(4.0, 9.0, -t * 0.035));
  // Band = dort, wo das Feld nahe einem Wert liegt. Breiter, heller Kern; seitlich weich auslaufend, daneben dunkel
  float d1 = n1 - 0.50, d2 = n2 - 0.50;
  float a1 = exp(-d1 * d1 * 1000.0) + 0.10 * exp(-d1 * d1 * 140.0);
  float a2 = exp(-d2 * d2 * 1250.0) + 0.08 * exp(-d2 * d2 * 160.0);
  // Seidenfalten: Helligkeit variiert entlang und quer zum Band; Rand heller als die Mitte
  float fold1 = 0.62 + 0.38 * sin(14.0 * n1 + 3.0 * w1.x + t * 0.5);
  float fold2 = 0.62 + 0.38 * sin(12.0 * n2 - 3.0 * w2.y - t * 0.45);
  // Farbe laeuft ueber den Raum (entlang des Bandes) durch den Regenbogen und wandert mit der Zeit
  vec3 c1 = hue(fract(0.55 * dot(P, vec3(0.31, 0.52, 0.27)) + 0.9 * (w1.y - 0.37) + t * 0.02));
  vec3 c2 = hue(fract(0.55 * dot(P, vec3(-0.45, 0.28, 0.40)) + 0.9 * (w2.x - 0.37) + 0.55 - t * 0.018));
  c1 = mix(c1, vec3(1.0), 0.12); c2 = mix(c2, vec3(1.0), 0.12);
  // Nur stellenweise sichtbar: grossraeumige Masken, damit pro Flaeche nur wenige Baender stehen
  float m1 = smoothstep(0.34, 0.50, fbm2(P * 0.7 + vec3(3.0, 1.0, t * 0.02)));
  float m2 = smoothstep(0.34, 0.50, fbm2(P * 0.7 + vec3(-4.0, 6.0, -t * 0.02)));
  vec3 col = c1 * a1 * m1 * fold1 * 1.9 + c2 * a2 * m2 * fold2 * 1.7;
  col *= 0.70 + 0.9 * uAud.y + 0.5 * uAud.x + 0.9 * uBeat;       // Bass/Lautstaerke/Schlag: heller
  col += mix(c1, c2, 0.5) * (uAud.w * 0.35 + uBeat * 0.25) * (a1 * m1 + a2 * m2);  // Hoehen/Schlag: weisslicher Glanz
  return min(col + vec3(0.002, 0.003, 0.007), vec3(1.0));
}
)"},
    {"sternhaufen", "Sternhaufen (GL, 64x64 je Flaeche): auf jeder Flaeche dasselbe spiegelsymmetrische Muster - ein leuchtendes Regenbogenkreuz in der Mitte, in den vier Quadranten gespiegelte, wirbelnde Schlieren mit funkelnden Punkten; Farbe nach Richtung (oben violett, rechts orange, unten gruen, links blau)", R"(
vec3 shade(vec3 P) {
  float lv = min(uAud.x * 1.5, 1.0), bs = min(uAud.y * 1.5, 1.0), md = min(uAud.z * 1.5, 1.0), tr = min(uAud.w * 1.5, 1.0), bt = uBeat;
  float t = uAT * (1.0 + 1.5 * uShake);
  // Flaechenkoordinaten: dominante Achse = Normale, die anderen beiden = (u,v) in -1..1
  vec3 A = abs(P);
  vec2 uv; float fid;
  if (A.x >= A.y && A.x >= A.z) { uv = P.yz; fid = P.x > 0.0 ? 0.0 : 1.0; }
  else if (A.y >= A.z)          { uv = P.xz; fid = P.y > 0.0 ? 2.0 : 3.0; }
  else                          { uv = P.xy; fid = P.z > 0.0 ? 4.0 : 5.0; }
  vec2 q = abs(uv);                       // Spiegelung an beiden Achsen: das Muster ist vierfach symmetrisch
  float r = max(q.x, q.y);
  // Wirbelfeld auf den gespiegelten Koordinaten (stark verzerrt, daher die Haken und Schnecken)
  vec3 p3 = vec3(q * 1.7, t * 0.05);
  vec3 w = vec3(fbm3(p3 + vec3(0.0, 0.0, 1.7)), fbm3(p3 + vec3(5.2, 1.3, 3.1)), 0.0);
  vec3 p4 = vec3(q * 2.1 + (2.4 + 1.6 * md + 1.0 * bt) * (w.xy - 0.4), t * 0.07);
  float n = fbm3(p4);
  float n2 = fbm3(p4 * 1.9 + vec3(7.0, 3.0, -t * 0.05));
  float fil = exp(-(n - 0.50) * (n - 0.50) * 190.0);                  // breite Schlieren
  float thin = exp(-(n2 - 0.48) * (n2 - 0.48) * 400.0);              // feine helle Faeden
  float eye = smoothstep(0.36, 0.46, n);                              // dunkle Augen in den Schlieren
  float fade = 0.03 + 0.97 * smoothstep(0.95 + 0.20 * lv + 0.08 * bt, 0.40 + 0.28 * lv + 0.12 * bt, r);   // Lautstaerke weitet das Muster                // zum Rand hin ausklingend
  // Farbe nach Richtung vom Flaechenmittelpunkt (ungespiegelt): vier Quadranten, weicher Regenbogen
  float ang = atan(uv.y, uv.x) / 6.2831853;
  vec3 hc = hue(fract(0.80 + ang + 0.10 * n + t * 0.015 + 0.12 * md + 0.06 * bt));
  vec3 col = hc * (fil * eye * 0.75 + thin * 0.40) * fade;
  // Kreuz: helle Streifen entlang beider Achsen, innen weiss, aussen Regenbogen
  float cross = exp(-q.x * q.x * (420.0 - 300.0 * bs)) + exp(-q.y * q.y * (420.0 - 300.0 * bs));
  float cmid = exp(-dot(q, q) * 16.0);
  col += mix(hc, vec3(1.0), cmid) * cross * (0.10 + 0.75 * cmid) * (0.15 + 0.85 * fade);
  col *= 0.70 + 0.7 * lv + 0.6 * bt;
  col += vec3(1.0, 0.97, 0.9) * exp(-dot(q, q) * (90.0 - 65.0 * bs)) * (0.8 + 2.0 * bt);   // Bass/Schlag: Mitte blitzt
  // Funkelpunkte, an den Schlieren gehaeuft, ebenfalls gespiegelt (eine Zelle = 2x2 Pixel)
  vec2 cell = floor(q / 0.0625);
  float h1 = hash3(vec3(cell, 3.0));
  float dens = 0.01 + 0.55 * fil * eye + 0.35 * thin + 0.22 * tr + 0.18 * bt;
  if (h1 < dens * fade) {
    float h2 = hash3(vec3(cell, 8.0));
    float h3 = hash3(vec3(cell, 13.0));
    vec2 ctr = (cell + 0.5 + 0.5 * (vec2(h2, h3) - 0.5)) * 0.0625;
    vec2 dd = q - ctr;
    float g = exp(-dot(dd, dd) * (1.0 / (2.0 * 0.013 * 0.013)));
    float tw = 0.45 + 0.55 * sin(t * (1.0 + 2.5 * h3) + h2 * 6.2831853);
    col += mix(hc, vec3(1.0), 0.45) * (g * tw * (0.9 + 1.0 * h3) * (1.0 + 1.8 * tr + 1.4 * bt));
  }
  return min(col, vec3(1.0));
}
)"},
    {"kern", "Gluehender Kern (GL, 64x64 je Flaeche): Haut aus Metallbloecken, durch die Fugen leuchtet der Kern, Hitzewellen laufen von den Ecken, Bloecke kuehlen ab, Funken fallen mit der Schwerkraft", R"(
vec3 heatcol(float x) {
  vec3 c = mix(vec3(0.0), vec3(0.80, 0.10, 0.02), smoothstep(0.0, 0.35, x));
  c = mix(c, vec3(1.0, 0.45, 0.05), smoothstep(0.30, 0.65, x));
  c = mix(c, vec3(1.0, 0.85, 0.30), smoothstep(0.60, 0.90, x));
  return mix(c, vec3(1.0, 1.0, 0.85), smoothstep(0.90, 1.0, x));
}
vec3 shade(vec3 P) {
  float t = uT + 7.0;
  vec3 up = -gdown();
  vec3 nrm = step(vec3(0.97), abs(P));
  vec3 sgn = P * nrm;                                   // Flaechennormale mit Vorzeichen
  // Blockraster: 8 Bloecke je Kante
  vec3 q = P * 4.0;
  vec3 cell = floor(q);
  vec3 f = q - cell;
  vec3 cid = cell * (vec3(1.0) - nrm) + sgn * 7.0;
  float h1 = hash3(cid + vec3(1.0, 2.0, 3.0));
  float h2 = hash3(cid + vec3(5.1, 7.3, 2.9));
  float h3 = hash3(cid + vec3(8.2, 1.7, 6.4));
  vec3 e = mix(min(f, 1.0 - f), vec3(1.0), nrm);        // Abstand zum Blockrand je Achse (Normalenachse ausgenommen)
  float m = min(e.x, min(e.y, e.z));
  float gw = 0.035 + 0.075 * h1;                          // Fugenbreite, mal eng, mal weit
  // Hitze: Welle von den Ecken nach aussen plus eigener Rhythmus je Block, dazu langsames Abkuehlen
  float hn = 1.0 - clamp(abs(dot(P, up)) * 0.57735027, 0.0, 1.0);
  float wave = 0.5 + 0.5 * sin(6.2831853 * (t * 0.07 - hn * 0.9 + h1 * 0.12));
  float w2 = wave * wave;
  float pulse = w2 * w2 * w2 * wave * wave;
  float cyc = t / (5.0 + 7.0 * h2) + h3;
  float ph = cyc - floor(cyc);
  float flare = exp(-ph * 5.0) * step(0.70, hash3(cid + vec3(floor(cyc), 4.4, 9.9)));
  float heat = clamp(0.80 * pulse + 0.65 * flare + 0.5 * uShake, 0.0, 1.0);
  // Kern in den Fugen
  float core = 0.32 + 0.30 * noise3(P * 3.0 + vec3(0.0, 0.0, t * 0.35)) + 0.38 * pulse;
  vec3 gapc = heatcol(clamp(core, 0.0, 1.0)) * 1.0;
  // Blockoberflaeche
  float lit = 0.45 + 0.55 * clamp(dot(sgn, up) * 0.5 + 0.5, 0.0, 1.0);
  vec3 metal = vec3(0.46, 0.24, 0.13) * (0.40 + 0.60 * h2) * lit;
  vec3 ax = e.x <= min(e.y, e.z) ? vec3(1.0, 0.0, 0.0) : (e.y <= e.z ? vec3(0.0, 1.0, 0.0) : vec3(0.0, 0.0, 1.0));
  vec3 en = ax * sign(f - 0.5);                         // Richtung der naechsten Blockkante
  float bev = 1.0 - smoothstep(gw, gw + 0.14, m);
  float edgelit = clamp(dot(en, up) + 0.15, 0.0, 1.0);
  vec3 blk = metal + vec3(0.55, 0.28, 0.12) * (bev * edgelit * 0.7) - metal * (bev * (1.0 - edgelit) * 0.5);
  blk += heatcol(heat) * (heat * 1.1);                  // Block gluet selbst, solange er heiss ist
  blk += gapc * (exp(-(m - gw) * 16.0) * 0.30);         // Licht aus der Fuge faerbt den Rand
  float body = smoothstep(gw - 0.01, gw + 0.025, m);
  vec3 col = mix(gapc, blk, body);
  // Funken: fallen in Schwerkraftrichtung und kuehlen dabei ab
  vec3 ref = abs(up.z) < 0.9 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
  vec3 e2 = normalize(ref - up * dot(ref, up));
  vec3 e1 = cross(e2, up);
  float s = -dot(P, up);                                // waechst nach unten
  float xt = dot(P, e1) * (1.0 / 0.2);
  float colid = floor(xt);
  float ch = hash3(vec3(colid, 3.0, 5.0));
  float per = 2.4 + 1.6 * ch;
  float cy = (t + ch * 17.0) / per;
  float n = floor(cy);
  float x = cy - n;
  float hs = hash3(vec3(colid, n, 8.0));
  if (hs < 0.35 + 0.3 * uShake) {
    float sp = -1.7 + 3.4 * hash3(vec3(colid, n, 2.0));
    float v = 0.55 + 0.5 * ch;
    float ds = s - (sp + v * x * per);
    float dx = (xt - (colid + 0.5 + (hash3(vec3(colid, n, 6.0)) - 0.5) * 0.5)) * 0.2;
    float life = 1.0 - x;
    float tail = ds < 0.0 ? exp(ds * 9.0 / (0.3 + 0.7 * life)) : exp(-ds * ds * 900.0);
    float g = tail * exp(-dx * dx * 700.0) * life * life;
    col += heatcol(clamp(life * 1.05, 0.0, 1.0)) * (g * 2.2);
  }
  return min(col, vec3(1.0));
}
)"},
};

}  // namespace

const std::vector<std::string> &shader_names() {
  static std::vector<std::string> n;
  if (n.empty())
    for (const auto &s : kShaders) n.push_back(s.name);
  return n;
}

struct Renderer::Impl {
  EGLDisplay dpy = EGL_NO_DISPLAY;
  EGLContext ctx = EGL_NO_CONTEXT;
  EGLSurface surf = EGL_NO_SURFACE;
  GLuint fbo = 0, tex = 0, vbo = 0, vs = 0, prog = 0, fs = 0, noise_tex = 0, glyph_tex = 0, pal_tex = 0, over_tex = 0;
  bool tex_noise = true;  // PI_CUBE_NOISE=hash schaltet auf Hash-Rauschen (zum Vergleichen der Zeiten)
  GLint uP = -1;
  void (*overlay)(float, uint8_t *) = nullptr;     // zeichnet je Bild den Atlas fuer uOver (192 x 128 RGB)
  std::vector<uint8_t> over_buf;
  void (*params)(float, float (*)[4]) = nullptr;  // je Bild berechnete Parameter fuer uP (nur manche Shader)
  GLint uO = -1, uX = -1, uY = -1, uOff = -1, uT = -1, uDown = -1, uShake = -1, uAud = -1, uBeat = -1, uAT = -1;
  // Musik-Glaettung (je Bild nachgefuehrt)
  float a_level = 0, a_bass = 0, a_mid = 0, a_treb = 0, a_flash = 0, a_phase = 0, a_last_t = -1;
  uint32_t a_beat = 0;
  Block blocks[6];
  std::vector<uint8_t> rgba;
  bool ready = false;

  void release_program() {
    if (prog) glDeleteProgram(prog);
    if (fs) glDeleteShader(fs);
    prog = fs = 0;
  }
};

Renderer::Renderer() : p_(new Impl) {}

Renderer::~Renderer() {
  Impl &d = *p_;
  if (d.dpy != EGL_NO_DISPLAY) {
    eglMakeCurrent(d.dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, d.ctx);
    d.release_program();
    if (d.vs) glDeleteShader(d.vs);
    if (d.vbo) glDeleteBuffers(1, &d.vbo);
    if (d.fbo) glDeleteFramebuffers(1, &d.fbo);
    if (d.tex) glDeleteTextures(1, &d.tex);
    if (d.noise_tex) glDeleteTextures(1, &d.noise_tex);
    if (d.glyph_tex) glDeleteTextures(1, &d.glyph_tex);
    if (d.pal_tex) glDeleteTextures(1, &d.pal_tex);
    if (d.over_tex) glDeleteTextures(1, &d.over_tex);
    eglMakeCurrent(d.dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (d.surf != EGL_NO_SURFACE) eglDestroySurface(d.dpy, d.surf);
    if (d.ctx != EGL_NO_CONTEXT) eglDestroyContext(d.dpy, d.ctx);
    eglTerminate(d.dpy);
  }
  delete p_;
}



static GLuint compile(GLenum type, const char *src1, const char *src2, std::string &err) {
  GLuint s = glCreateShader(type);
  const char *srcs[2] = {src1, src2};
  glShaderSource(s, src2 ? 2 : 1, srcs, nullptr);
  glCompileShader(s);
  GLint ok = 0;
  glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[2048];
    glGetShaderInfoLog(s, sizeof(log), nullptr, log);
    err = std::string("Shader-Fehler: ") + log;
    glDeleteShader(s);
    return 0;
  }
  return s;
}

bool Renderer::init(const cube::CubeLayout &lay, std::string &err) {
  Impl &d = *p_;
  compute_blocks(lay, d.blocks);
  // Anzeige: erst "surfaceless" (kein Fenster, kein X), sonst die Standardanzeige
  std::string how;
  auto getPD = (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
  EGLint maj = 0, min = 0;
  if (getPD) {
    d.dpy = getPD(0x31DD /* EGL_PLATFORM_SURFACELESS_MESA */, EGL_DEFAULT_DISPLAY, nullptr);
    if (d.dpy != EGL_NO_DISPLAY && eglInitialize(d.dpy, &maj, &min)) how = "surfaceless";
    else d.dpy = EGL_NO_DISPLAY;
  }
  if (d.dpy == EGL_NO_DISPLAY) {
    d.dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (d.dpy == EGL_NO_DISPLAY || !eglInitialize(d.dpy, &maj, &min)) { err = "EGL konnte nicht gestartet werden (keine Grafik? /dev/dri, Gruppe video/render?)"; d.dpy = EGL_NO_DISPLAY; return false; }
    how = "Standardanzeige";
  }
  if (!eglBindAPI(EGL_OPENGL_ES_API)) { err = "OpenGL ES nicht verfuegbar"; return false; }
  const EGLint cattr[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_NONE};
  const EGLint cattr2[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_NONE};
  EGLConfig cfg;
  EGLint n = 0;
  bool have_cfg = eglChooseConfig(d.dpy, cattr, &cfg, 1, &n) && n > 0;
  if (!have_cfg) have_cfg = eglChooseConfig(d.dpy, cattr2, &cfg, 1, &n) && n > 0;
  if (!have_cfg) { err = "keine passende EGL-Konfiguration"; return false; }
  const EGLint ctxattr[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
  d.ctx = eglCreateContext(d.dpy, cfg, EGL_NO_CONTEXT, ctxattr);
  if (d.ctx == EGL_NO_CONTEXT) { err = "OpenGL-ES-2-Kontext nicht erzeugt"; return false; }
  if (!eglMakeCurrent(d.dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, d.ctx)) {  // ohne Flaeche geht nicht: kleine Pbuffer-Flaeche
    const EGLint pb[] = {EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};
    d.surf = eglCreatePbufferSurface(d.dpy, cfg, pb);
    if (d.surf == EGL_NO_SURFACE || !eglMakeCurrent(d.dpy, d.surf, d.surf, d.ctx)) { err = "eglMakeCurrent fehlgeschlagen"; return false; }
    how += " + Pbuffer";
  }
  char buf[256];
  snprintf(buf, sizeof(buf), "EGL %d.%d (%s), %s | %s", maj, min, how.c_str(), (const char *)glGetString(GL_RENDERER), (const char *)glGetString(GL_VERSION));
  info_ = buf;

  // Zielbild: 384 x 64, eine RGBA-Textur an einem Framebuffer-Objekt
  glGenTextures(1, &d.tex);
  glBindTexture(GL_TEXTURE_2D, d.tex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, cube::W, cube::H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glGenFramebuffers(1, &d.fbo);
  glBindFramebuffer(GL_FRAMEBUFFER, d.fbo);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, d.tex, 0);
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { err = "Framebuffer unvollstaendig"; return false; }
  // Rauschtextur (256x256, Kanal r = Zufall, g = r um (37,17) verschoben), wiederholt sich nahtlos
  {
    const char *env = getenv("PI_CUBE_NOISE");
    d.tex_noise = !(env && !strcmp(env, "hash"));
    std::vector<uint8_t> r(256 * 256), img(256 * 256 * 4);
    uint32_t st = 0x9E3779B9u;
    for (auto &v : r) {
      st ^= st << 13; st ^= st >> 17; st ^= st << 5;  // xorshift32
      v = (uint8_t)(st >> 11);
    }
    for (int y = 0; y < 256; y++)
      for (int x = 0; x < 256; x++) {
        uint8_t *o = &img[((size_t)y * 256 + x) * 4];
        o[0] = r[(size_t)y * 256 + x];
        o[1] = r[(size_t)((y + 17) & 255) * 256 + ((x + 37) & 255)];
        o[2] = o[0];
        o[3] = 255;
      }
    glActiveTexture(GL_TEXTURE1);
    glGenTextures(1, &d.noise_tex);
    glBindTexture(GL_TEXTURE_2D, d.noise_tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 256, 256, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glActiveTexture(GL_TEXTURE0);
  }
  // Zeichenatlas (Einheit 3), ein Kanal: 8 x 8 Zeichen zu 12 x 16 Pixeln
  {
    glActiveTexture(GL_TEXTURE3);
    glGenTextures(1, &d.glyph_tex);
    glBindTexture(GL_TEXTURE_2D, d.glyph_tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE, kGlyphCols * kGlyphW, kGlyphRows * kGlyphH, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, kGlyphAtlas);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glActiveTexture(GL_TEXTURE0);
  }
  // Farbverlaeufe (Einheit 4): Zeilen 0..7 wie PalFader der CPU-Animationen (zyklisch), Zeile 8 Galaxie
  {
    std::vector<uint8_t> img((size_t)16 * 256 * 3, 0);
    uint8_t row[256][3];
    for (int i = 0; i < 8; i++) {
      cube::palette_rgb(i, row);
      std::memcpy(&img[(size_t)i * 256 * 3], row, sizeof row);
    }
    static const cube::ColorStop gal[] = {{0, 0, 0, 6}, {50, 20, 10, 70}, {110, 80, 40, 170}, {170, 200, 90, 190}, {220, 255, 190, 150}, {255, 255, 250, 235}};
    cube::build_palette(row, gal, 6, false);
    std::memcpy(&img[(size_t)8 * 256 * 3], row, sizeof row);
    glActiveTexture(GL_TEXTURE4);
    glGenTextures(1, &d.pal_tex);
    glBindTexture(GL_TEXTURE_2D, d.pal_tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 256, 16, 0, GL_RGB, GL_UNSIGNED_BYTE, img.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);   // zyklische Verlaeufe schliessen nahtlos
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glActiveTexture(GL_TEXTURE0);
  }
  // Vom Rechner je Bild gezeichnete Flaechen (Einheit 5): 3 x 2 Flaechen zu 64 x 64, RGB
  {
    d.over_buf.assign((size_t)192 * 128 * 3, 0);
    glActiveTexture(GL_TEXTURE5);
    glGenTextures(1, &d.over_tex);
    glBindTexture(GL_TEXTURE_2D, d.over_tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 192, 128, 0, GL_RGB, GL_UNSIGNED_BYTE, d.over_buf.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glActiveTexture(GL_TEXTURE0);
  }
  // Ein Dreieck, das den ganzen Block ueberdeckt
  static const float tri[] = {-1, -1, 3, -1, -1, 3};
  glGenBuffers(1, &d.vbo);
  glBindBuffer(GL_ARRAY_BUFFER, d.vbo);
  glBufferData(GL_ARRAY_BUFFER, sizeof(tri), tri, GL_STATIC_DRAW);
  d.vs = compile(GL_VERTEX_SHADER, kVertex, nullptr, err);
  if (!d.vs) return false;
  d.rgba.resize((size_t)cube::W * cube::H * 4);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_BLEND);
  d.ready = true;
  return true;
}

// ---- Parameter je Bild (Uniform uP), fuer Shader, bei denen der Rechner billiger ist als jeder Pixel
// Buntglas: 12 Scheibenmitten (xyz) mit Farbwert (w). Jede Mitte laeuft auf einem Grosskreis um den Wuerfel, auf die Haut projiziert.
static void glass_params(float t, float (*out)[4]) {
  static float A[12][3], K[12][3], W[12], H[12];
  static bool init = false;
  if (!init) {
    init = true;
    uint32_t st = 0x2545F491u;
    auto rnd = [&]() { st ^= st << 13; st ^= st >> 17; st ^= st << 5; return (float)(st >> 8) / 16777216.0f; };
    auto unit = [&](float v[3]) {
      float l;
      do { v[0] = rnd() * 2 - 1; v[1] = rnd() * 2 - 1; v[2] = rnd() * 2 - 1; l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); } while (l < 0.2f || l > 1.0f);
      for (int k = 0; k < 3; k++) v[k] /= l;
    };
    for (int i = 0; i < 12; i++) {
      unit(A[i]);
      float r[3];
      unit(r);
      float d = r[0] * A[i][0] + r[1] * A[i][1] + r[2] * A[i][2];
      for (int k = 0; k < 3; k++) K[i][k] = r[k] - d * A[i][k];   // senkrecht zu A
      const float l = std::sqrt(K[i][0] * K[i][0] + K[i][1] * K[i][1] + K[i][2] * K[i][2]);
      for (int k = 0; k < 3; k++) K[i][k] /= l;
      W[i] = (0.07f + 0.09f * rnd()) * (rnd() < 0.5f ? -1.0f : 1.0f);
      H[i] = (float)(i * 21) + rnd() * 15.0f;
    }
  }
  for (int i = 0; i < 12; i++) {
    const float c = std::cos(W[i] * t), s = std::sin(W[i] * t);
    float d[3] = {A[i][1] * 0 + 0, 0, 0};
    // d = A cos + (K x A) sin  (K steht senkrecht auf A)
    const float kx = K[i][1] * A[i][2] - K[i][2] * A[i][1], ky = K[i][2] * A[i][0] - K[i][0] * A[i][2], kz = K[i][0] * A[i][1] - K[i][1] * A[i][0];
    d[0] = A[i][0] * c + kx * s; d[1] = A[i][1] * c + ky * s; d[2] = A[i][2] * c + kz * s;
    const float m = std::max(std::fabs(d[0]), std::max(std::fabs(d[1]), std::fabs(d[2])));
    out[i][0] = d[0] / m; out[i][1] = d[1] / m; out[i][2] = d[2] / m; out[i][3] = H[i];
  }
}


static void rot_diag_f(const float v[3], float c, float s, float out[3]) {
  const float k = 0.57735027f;
  const float kx = k * v[0] + k * v[1] + k * v[2];
  const float cx = k * v[2] - k * v[1], cy = k * v[0] - k * v[2], cz = k * v[1] - k * v[0];  // k x v
  out[0] = v[0] * c + cx * s + k * kx * (1 - c);
  out[1] = v[1] * c + cy * s + k * kx * (1 - c);
  out[2] = v[2] * c + cz * s + k * kx * (1 - c);
}

// Tesserakt: 16 gedrehte, perspektivisch auf 3D projizierte Ecken (xyz, w) und Farbversatz in uP[16].x
static void tess_params(float t, float (*out)[4]) {
  static float a0[6], rate[6];
  static bool init = false;
  if (!init) {
    init = true;
    uint32_t st = 0x9E3779B9u;
    auto rnd = [&]() { st ^= st << 13; st ^= st >> 17; st ^= st << 5; return (float)(st >> 8) / 16777216.0f; };
    static const float base[6] = {0.30f, 0.22f, 0.35f, 0.09f, 0.06f, 0.11f};
    for (int i = 0; i < 6; i++) {
      rate[i] = base[i] * (0.75f + 0.5f * rnd()) * (rnd() < 0.5f ? 1.0f : -1.0f);
      a0[i] = rnd() * 6.2831853f;
    }
  }
  static const int ax[6][2] = {{0, 3}, {1, 3}, {2, 3}, {0, 1}, {0, 2}, {1, 2}};
  float cs[6][2];
  for (int k = 0; k < 6; k++) {
    const float a = a0[k] + rate[k] * t;
    cs[k][0] = std::cos(a);
    cs[k][1] = std::sin(a);
  }
  const float sp = 0.11f * t, cd = std::cos(sp), sd = std::sin(sp);
  for (int i = 0; i < 16; i++) {
    float x[4] = {(i & 1) ? 1.0f : -1.0f, (i & 2) ? 1.0f : -1.0f, (i & 4) ? 1.0f : -1.0f, (i & 8) ? 1.0f : -1.0f};
    for (int k = 0; k < 6; k++) {
      const float a = x[ax[k][0]], b = x[ax[k][1]];
      x[ax[k][0]] = a * cs[k][0] - b * cs[k][1];
      x[ax[k][1]] = a * cs[k][1] + b * cs[k][0];
    }
    const float s = 3.2f / (3.2f - x[3]);
    const float p[3] = {x[0] * s, x[1] * s, x[2] * s};
    float r[3];
    rot_diag_f(p, cd, sd, r);
    out[i][0] = r[0]; out[i][1] = r[1]; out[i][2] = r[2]; out[i][3] = x[3];
  }
  out[16][0] = std::fmod(0.37f + t * (4.0f / 256.0f), 1.0f);
  // je Kante die Ebenennormale (Ebene durch Mittelpunkt, a, b) fuer den schnellen Ausschluss im Shader; je Ecke die Einheitsrichtung
  int k = 0;
  for (int i = 0; i < 16; i++)
    for (int bit = 0; bit < 4; bit++) {
      if (i & (1 << bit)) continue;
      const float *a = out[i], *b = out[i | (1 << bit)];
      float n[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
      const float l = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
      for (int c = 0; c < 3; c++) out[17 + k][c] = l > 1e-4f ? n[c] / l : 0.0f;   // entartet: 0 -> Kante wird immer geprueft
      out[17 + k][3] = 0;
      k++;
    }
  for (int i = 0; i < 16; i++) {
    const float l = std::sqrt(out[i][0] * out[i][0] + out[i][1] * out[i][1] + out[i][2] * out[i][2]) + 1e-6f;
    for (int c = 0; c < 3; c++) out[49 + i][c] = out[i][c] / l;
    out[49 + i][3] = out[i][3];
  }
}

// Sternenhimmel: 16 grosse Sterne (xyz auf der Haut, w = Phase) und 3 Sternschnuppen (je A: Start/Kopfwinkel, K: Richtung/Helligkeit)
static void stars_params(float t, float (*out)[4]) {
  static float big[16][4];
  static bool init = false;
  auto hsh = [](uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; };
  auto frand = [&](uint32_t x) { return (float)(hsh(x) >> 8) / 16777216.0f; };
  if (!init) {
    init = true;
    for (int i = 0; i < 16; i++) {
      const int face = (int)(frand(i * 7 + 1) * 6) % 6;
      const float u = (frand(i * 7 + 2) * 2 - 1) * 0.88f, v = (frand(i * 7 + 3) * 2 - 1) * 0.88f;
      const int ax = face % 3;
      const float sg = face < 3 ? 1.0f : -1.0f;
      float p[3];
      p[ax] = sg; p[(ax + 1) % 3] = u; p[(ax + 2) % 3] = v;
      for (int k = 0; k < 3; k++) big[i][k] = p[k];
      big[i][3] = frand(i * 7 + 4) * 6.2831853f;
    }
  }
  for (int i = 0; i < 16; i++) for (int k = 0; k < 4; k++) out[i][k] = big[i][k];
  for (int m = 0; m < 3; m++) {
    const float per = 7.5f, T0 = m * 2.5f;
    const float tt = t - T0;
    const float kk = std::floor(tt / per);
    const float local = tt - kk * per;
    const uint32_t id = (uint32_t)((int)kk + 1000) * 31u + (uint32_t)m * 977u;
    const float life = 1.0f + 0.6f * frand(id + 1);
    float *A = out[16 + 2 * m], *K = out[17 + 2 * m];
    A[3] = 0; K[3] = -1;
    if (local < life) {
      float a[3], r[3];
      for (int c = 0; c < 3; c++) { a[c] = frand(id * 5 + 10 + c) * 2 - 1; r[c] = frand(id * 5 + 20 + c) * 2 - 1; }
      float al = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]) + 1e-6f;
      for (int c = 0; c < 3; c++) a[c] /= al;
      const float d = r[0] * a[0] + r[1] * a[1] + r[2] * a[2];
      for (int c = 0; c < 3; c++) r[c] -= d * a[c];
      float rl = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]) + 1e-6f;
      for (int c = 0; c < 3; c++) { A[c] = a[c]; K[c] = r[c] / rl; }
      A[3] = 1.4f * local;                               // Kopfwinkel im Bogenmass
      K[3] = std::min(1.0f, (life - local) / 0.3f) * std::min(1.0f, local / 0.1f + 0.2f);
    }
  }
}


// Tesserakt: Linien und Ecken weich in den Flaechenatlas zeichnen (uOver). Gleiche Farbe/Tiefe wie die CPU-Animation, aber mit 64x64 je Flaeche.
// Der Pi-Rechner ist langsam: Gewichte und Regenbogen kommen aus Tabellen, gerechnet wird mit Ganzzahlen, je Punkt nur ein 4x4-Feld.
static void tess_raster(float t, uint8_t *rgb) {
  static uint8_t wt_line[64], wt_dot[64], rb[256][3];
  static bool init = false;
  if (!init) {
    init = true;
    for (int k = 0; k < 64; k++) {
      wt_line[k] = (uint8_t)(255.0f * std::exp(-(k / 16.0f) / (2.0f * 0.7f * 0.7f)));      // Index = Abstand^2 * 16
      wt_dot[k] = (uint8_t)(255.0f * std::exp(-(k / 4.0f) / (2.0f * 1.4f * 1.4f)));        // Index = Abstand^2 * 4
    }
    for (int i = 0; i < 256; i++)
      for (int k = 0; k < 3; k++) {
        const float x = i / 256.0f + (k == 0 ? 0.0f : (k == 1 ? 0.6666667f : 0.3333333f));
        const float f = x - std::floor(x);
        rb[i][k] = (uint8_t)(255.0f * std::min(1.0f, std::max(0.0f, std::fabs(f * 6.0f - 3.0f) - 1.0f)) + 0.5f);
      }
  }
  std::memset(rgb, 0, (size_t)192 * 128 * 3);
  float pv[80][4] = {};
  tess_params(t, pv);
  const float h0 = pv[16][0];
  auto hue_idx = [](float h) { return ((int)((h - std::floor(h)) * 256.0f)) & 255; };
  // Atlaspunkt (Zelle, Texelindex) eines Richtungsvektors; false, wenn der Vektor fast null ist
  auto project = [](const float *q, float &px, float &py, int &cx, int &cy) {
    const float aq[3] = {std::fabs(q[0]), std::fabs(q[1]), std::fabs(q[2])};
    int ax = 0;
    if (aq[1] > aq[ax]) ax = 1;
    if (aq[2] > aq[ax]) ax = 2;
    const float mx = aq[ax];
    if (mx < 0.05f) return false;
    const float inv = 32.0f / mx;
    px = q[(ax + 1) % 3] * inv + 31.5f;   // (u*0.5+0.5)*64-0.5, Pixelmitte k liegt genau bei k
    py = q[(ax + 2) % 3] * inv + 31.5f;
    cx = ax * 64;
    cy = q[ax] < 0 ? 64 : 0;
    return true;
  };
  auto splat = [&](float px, float py, int cx, int cy, const uint8_t col[3], const uint8_t *tbl, float scale, int r) {
    const int i0 = (int)std::floor(px), j0 = (int)std::floor(py);
    for (int j = j0 - r; j <= j0 + r + 1; j++) {
      if (j < 0 || j > 63) continue;
      const float dy = j - py;
      for (int i = i0 - r; i <= i0 + r + 1; i++) {
        if (i < 0 || i > 63) continue;
        const float dx = i - px;
        const int idx = (int)((dx * dx + dy * dy) * scale);
        if (idx >= 64) continue;
        const int w = tbl[idx];
        uint8_t *a = rgb + ((size_t)(cy + j) * 192 + cx + i) * 3;
        for (int k = 0; k < 3; k++) {
          const uint8_t v = (uint8_t)((col[k] * w) >> 8);
          if (v > a[k]) a[k] = v;
        }
      }
    }
  };
  for (int i = 0; i < 16; i++)
    for (int bit = 0; bit < 4; bit++) {
      if (i & (1 << bit)) continue;
      const float *a = pv[i], *b = pv[i | (1 << bit)];
      const float la = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]), lb = std::sqrt(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]);
      if (la < 1e-3f || lb < 1e-3f) continue;
      float cs = (a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) / (la * lb);
      cs = std::max(-1.0f, std::min(1.0f, cs));
      const int n = std::min(300, (int)(std::acos(cs) * 100.0f) + 3);   // ca. 3 Proben je Pixel in der Flaechenmitte (Linien nahe der Mitte laufen schneller)
      const float hoff = h0 + (bit == 3 ? 0.375f : 0.0f);
      for (int s = 0; s <= n; s++) {
        const float u = (float)s / (float)n;
        const float q[3] = {a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u, a[2] + (b[2] - a[2]) * u};
        float px, py;
        int cx, cy;
        if (!project(q, px, py, cx, cy)) continue;
        const float w = a[3] + (b[3] - a[3]) * u;
        const float depth = std::max(0.0f, std::min(1.0f, (w + 2.0f) * 0.25f));
        const uint8_t *h = rb[hue_idx(hoff + depth * 0.586f)];
        const int lum = (int)((0.392f + 0.608f * depth) * 256.0f);
        const uint8_t c[3] = {(uint8_t)((h[0] * lum) >> 8), (uint8_t)((h[1] * lum) >> 8), (uint8_t)((h[2] * lum) >> 8)};
        splat(px, py, cx, cy, c, wt_line, 16.0f, 1);
      }
    }
  for (int i = 0; i < 16; i++) {   // Ecken: heller und dicker
    float px, py;
    int cx, cy;
    if (!project(pv[i], px, py, cx, cy)) continue;
    const float depth = std::max(0.0f, std::min(1.0f, (pv[i][3] + 2.0f) * 0.25f));
    splat(px, py, cx, cy, rb[hue_idx(h0 + depth * 0.586f + 0.156f)], wt_dot, 4.0f, 3);
  }
}

static void (*overlay_for(const std::string &name))(float, uint8_t *) {
  if (name == "tesserakt") return tess_raster;
  return nullptr;
}

static void (*params_for(const std::string &name))(float, float (*)[4]) {
  if (name == "buntglas") return glass_params;
  if (name == "sterne") return stars_params;
  return nullptr;
}


bool Renderer::use_shader(const std::string &name, std::string &err) {
  Impl &d = *p_;
  if (!d.ready) { err = "nicht initialisiert"; return false; }
  const ShaderDef *def = nullptr;
  for (const auto &s : kShaders)
    if (name == s.name) def = &s;
  if (!def) { err = "unbekannter Shader '" + name + "'"; return false; }
  std::string head = std::string(d.tex_noise ? "#define NOISE_TEX\n" : "") + kHead;
  if (strstr(def->body, "palMix(") || strstr(def->body, "palRow(")) head += kPalChunk;
  GLuint fs = compile(GL_FRAGMENT_SHADER, head.c_str(), def->body, err);
  if (!fs) return false;
  GLuint prog = glCreateProgram();
  glAttachShader(prog, d.vs);
  glAttachShader(prog, fs);
  glBindAttribLocation(prog, 0, "aPos");
  glLinkProgram(prog);
  GLint ok = 0;
  glGetProgramiv(prog, GL_LINK_STATUS, &ok);
  if (!ok) {
    char log[2048];
    glGetProgramInfoLog(prog, sizeof(log), nullptr, log);
    err = std::string("Link-Fehler: ") + log;
    glDeleteProgram(prog);
    glDeleteShader(fs);
    return false;
  }
  d.release_program();
  d.prog = prog;
  d.fs = fs;
  d.uO = glGetUniformLocation(prog, "uO");
  d.uX = glGetUniformLocation(prog, "uX");
  d.uY = glGetUniformLocation(prog, "uY");
  d.uOff = glGetUniformLocation(prog, "uOff");
  d.uT = glGetUniformLocation(prog, "uT");
  d.uDown = glGetUniformLocation(prog, "uDown");
  d.uShake = glGetUniformLocation(prog, "uShake");
  d.uAud = glGetUniformLocation(prog, "uAud");
  d.uBeat = glGetUniformLocation(prog, "uBeat");
  d.uAT = glGetUniformLocation(prog, "uAT");
  d.uP = glGetUniformLocation(prog, "uP[0]");
  d.params = params_for(name);
  d.overlay = overlay_for(name);
  glUseProgram(prog);
  if (d.tex_noise) glUniform1i(glGetUniformLocation(prog, "uNoise"), 1);  // Textureinheit 1 (Einheit 0 gehoert dem Zielbild)
  glUniform1i(glGetUniformLocation(prog, "uPal"), 4);                     // Einheit 4: Farbverlaeufe
  glUniform1i(glGetUniformLocation(prog, "uOver"), 5);                    // Einheit 5: vom Rechner gezeichnete Flaechen
  glUniform1i(glGetUniformLocation(prog, "uGlyph"), 3);                   // Einheit 3: Zeichenatlas
  return true;
}

void Renderer::render(float t, const cube::Inputs &in, cube::Frame &out, Timing *tm) {
  Impl &d = *p_;
  if (!d.ready || !d.prog) { out.clear(); return; }
  auto t0 = Clock::now();
  glBindFramebuffer(GL_FRAMEBUFFER, d.fbo);
  glUseProgram(d.prog);
  glBindBuffer(GL_ARRAY_BUFFER, d.vbo);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
  glUniform1f(d.uT, t);
  glUniform3f(d.uDown, in.down[0], in.down[1], in.down[2]);
  glUniform1f(d.uShake, in.shake);
  {
    // Musik: Baender zu Bass/Mitten/Hoehen, weich nachgefuehrt (Anstieg schnell, Abfall langsamer); Schlag = kurzer Blitz
    float dt = d.a_last_t < 0 ? 0.0f : t - d.a_last_t;
    if (dt < 0 || dt > 0.5f) dt = 0.0f;
    d.a_last_t = t;
    auto avg = [&](int a, int b) { float sum = 0; for (int i = a; i < b; i++) sum += in.bands[i]; return sum / (float)(b - a); };
    auto follow = [&](float &v, float target) { const float k = target > v ? 0.05f : 0.25f; v += (target - v) * (1.0f - std::exp(-dt / k)); };
    follow(d.a_level, in.level);
    follow(d.a_bass, avg(0, 4) * 1.6f);
    follow(d.a_mid, avg(4, 10) * 2.2f);
    follow(d.a_treb, avg(10, 16) * 3.0f);
    if (in.beat_id != d.a_beat) { d.a_beat = in.beat_id; d.a_flash = 1.0f; }
    d.a_flash *= std::exp(-dt / 0.30f);
    auto c01 = [](float v) { return v < 0 ? 0.0f : (v > 1 ? 1.0f : v); };
    d.a_phase += dt * (1.0f + 3.0f * c01(d.a_level * 1.5f) + 1.5f * c01(d.a_bass));
    glUniform4f(d.uAud, c01(d.a_level * 1.5f), c01(d.a_bass), c01(d.a_mid), c01(d.a_treb));
    glUniform1f(d.uBeat, d.a_flash);
    glUniform1f(d.uAT, d.a_phase);
  }
  if (d.overlay) {
    d.overlay(t, d.over_buf.data());
    glActiveTexture(GL_TEXTURE5);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 192, 128, GL_RGB, GL_UNSIGNED_BYTE, d.over_buf.data());
    glActiveTexture(GL_TEXTURE0);
  }
  if (d.params && d.uP >= 0) {
    float pv[80][4] = {};
    d.params(t, pv);
    glUniform4fv(d.uP, 80, &pv[0][0]);
  }
  for (int b = 0; b < 6; b++) {
    glViewport(b * cube::FACE, 0, cube::FACE, cube::FACE);
    glUniform3fv(d.uO, 1, d.blocks[b].O);
    glUniform3fv(d.uX, 1, d.blocks[b].X);
    glUniform3fv(d.uY, 1, d.blocks[b].Y);
    glUniform2f(d.uOff, (float)(b * cube::FACE), 0.0f);
    glDrawArrays(GL_TRIANGLES, 0, 3);
  }
  glFinish();
  const double draw = ms_since(t0);
  auto t1 = Clock::now();
  glReadPixels(0, 0, cube::W, cube::H, GL_RGBA, GL_UNSIGNED_BYTE, d.rgba.data());
  uint8_t *dst = out.raw();
  for (int r = 0; r < cube::H; r++) {  // GL-Zeile 0 ist unten, Bildzeile 0 oben
    const uint8_t *s = &d.rgba[(size_t)r * cube::W * 4];
    uint8_t *o = dst + (size_t)(cube::H - 1 - r) * cube::W * 3;
    for (int x = 0; x < cube::W; x++, s += 4, o += 3) { o[0] = s[0]; o[1] = s[1]; o[2] = s[2]; }
  }
  if (tm) { tm->draw_ms = draw; tm->read_ms = ms_since(t1); }
}

}  // namespace glcube
