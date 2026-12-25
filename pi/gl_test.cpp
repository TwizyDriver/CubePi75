// OpenGL-Test ohne Panels (laeuft auf jedem Rechner mit EGL + OpenGL ES 2, auch mit Mesa-Software-Renderer).
//   ./gl_test --check                       Geometrie: Shader "position" gegen die CPU-Rechnung (SkinGeo/PanelMap) vergleichen
//   ./gl_test --bench [--frames N]          Zeit je Shader: Zeichnen, Zuruecklesen
//   ./gl_test --dump out.raw SHADER SEK FPS Bilder als Rohdaten (384x64 RGB) fuer make_gifs.py
//   ./gl_test --view out.ppm SHADER T       Draufsicht aus der Richtung der oberen Ecke (Standardlage) als Bild, zum Pruefen von Kanten und Projektionen
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "gl_cube.h"
#include "pi_layout.h"
#include "skin.h"

using namespace glcube;

int main(int argc, char **argv) {
  if (argc < 2) { fprintf(stderr, "Aufruf: %s --check | --bench [--frames N] | --dump out.raw SHADER SEK FPS\n", argv[0]); return 1; }
  Renderer gl;
  std::string err;
  if (!gl.init(pi_layout::blocks, err)) { fprintf(stderr, "GL-Start fehlgeschlagen: %s\n", err.c_str()); return 2; }
  printf("%s\n", gl.info().c_str());
  static cube::Frame f;
  cube::Inputs in{};
  if (!strcmp(argv[1], "--check")) {
    if (!gl.use_shader("position", err)) { fprintf(stderr, "%s\n", err.c_str()); return 2; }
    gl.render(0, in, f);
    cube::SkinGeo sk;
    cube::PanelMap pm[6];
    cube::make_panel_maps(pi_layout::blocks, pm);
    int maxd = 0, bad = 0, n = 0;
    for (int face = 0; face < 6; face++)
      for (int u = 0; u < cube::FACE; u++)
        for (int v = 0; v < cube::FACE; v++) {
          const int byte = pm[face].base + u * pm[face].du + v * pm[face].dv;
          for (int i = 0; i < 3; i++) {
            const float P = sk.g[face].p0[i] + u * sk.g[face].ru[i] + v * sk.g[face].rv[i];
            int want = (int)std::lround(255.0f * std::fmin(1.0f, std::fmax(0.0f, 0.5f + 0.5f * P)));
            int got = f.data()[byte + i];
            int dd = std::abs(want - got);
            maxd = std::max(maxd, dd);
            bad += dd > 2;
            n++;
          }
        }
    printf("Geometrie am Bild: %d Werte, groesste Abweichung %d (von 255), davon > 2: %d\n", n, maxd, bad);
    if (bad) { printf("FEHLER\n"); return 1; }
    printf("OpenGL-Geometrie in Ordnung\n");
    return 0;
  }
  if (!strcmp(argv[1], "--bench")) {
    int frames = 200;
    for (int i = 2; i + 1 < argc; i++)
      if (!strcmp(argv[i], "--frames")) frames = std::max(10, atoi(argv[i + 1]));
    const float step = 40.0f / frames;  // Zeitpunkte ueber 0..40 s, damit auch lange Phasen dabei sind
    printf("%-15s %9s %9s %9s %9s   (%d Zeitpunkte von 0 bis 40 s, ms)\n", "Shader", "zeichn.", "Maximum", "lesen", "gesamt", frames);
    for (const auto &nm : shader_names()) {
      if (!gl.use_shader(nm, err)) { printf("%-15s %s\n", nm.c_str(), err.c_str()); continue; }
      gl.render(0, in, f);  // Aufwaermen
      double d = 0, r = 0, dmax = 0;
      for (int i = 0; i < frames; i++) {
        Timing tm;
        gl.render(i * step, in, f, &tm);
        d += tm.draw_ms;
        r += tm.read_ms;
        dmax = std::max(dmax, tm.draw_ms);
      }
      printf("%-15s %9.2f %9.2f %9.2f %9.2f\n", nm.c_str(), d / frames, dmax, r / frames, (d + r) / frames);
    }
    return 0;
  }
  if (!strcmp(argv[1], "--dump") && argc >= 6) {
    if (!gl.use_shader(argv[3], err)) { fprintf(stderr, "%s\n", err.c_str()); return 2; }
    const double secs = atof(argv[4]);
    const int fps = std::max(1, atoi(argv[5]));
    FILE *o = fopen(argv[2], "wb");
    if (!o) return 2;
    const int n = (int)(secs * fps);
    for (int i = 0; i < n; i++) {
      gl.render((float)i / fps, in, f);
      fwrite(f.data(), 1, cube::W * cube::H * 3, o);
    }
    fclose(o);
    printf("%d Bilder nach %s\n", n, argv[2]);
    return 0;
  }

  if (!strcmp(argv[1], "--view") && argc >= 5) {
    if (!gl.use_shader(argv[3], err)) { fprintf(stderr, "%s\n", err.c_str()); return 2; }
    gl.render((float)atof(argv[4]), in, f);
    cube::SkinGeo sk;
    cube::PanelMap pm[6];
    cube::make_panel_maps(pi_layout::blocks, pm);
    const int N = 640;
    std::vector<uint8_t> img((size_t)N * N * 3, 0);
    const double up[3] = {0.57735027, 0.57735027, 0.57735027};
    double ref[3] = {0, 0, 1};
    double dr = ref[0] * up[0] + ref[1] * up[1] + ref[2] * up[2];
    double e2[3] = {ref[0] - up[0] * dr, ref[1] - up[1] * dr, ref[2] - up[2] * dr};
    double l = std::sqrt(e2[0] * e2[0] + e2[1] * e2[1] + e2[2] * e2[2]);
    for (double &v : e2) v /= l;
    const double e1[3] = {e2[1] * up[2] - e2[2] * up[1], e2[2] * up[0] - e2[0] * up[2], e2[0] * up[1] - e2[1] * up[0]};
    const double scale = N / 3.6;  // Wuerfeleinheiten -> Bildpunkte
    for (int face = 0; face < 6; face++)
      for (int u = 0; u < cube::FACE; u++)
        for (int v = 0; v < cube::FACE; v++) {
          double P[3];
          for (int i = 0; i < 3; i++) P[i] = sk.g[face].p0[i] + u * sk.g[face].ru[i] + v * sk.g[face].rv[i];
          if (P[0] * up[0] + P[1] * up[1] + P[2] * up[2] < 0) continue;  // nur die oberen Flaechen sind von oben zu sehen
          const double x = (P[0] * e1[0] + P[1] * e1[1] + P[2] * e1[2]) * scale + N / 2, y = N / 2 - (P[0] * e2[0] + P[1] * e2[1] + P[2] * e2[2]) * scale;
          const int byte = pm[face].base + u * pm[face].du + v * pm[face].dv;
          for (int dy = -3; dy <= 3; dy++)
            for (int dx = -3; dx <= 3; dx++) {
              const int px = (int)x + dx, py = (int)y + dy;
              if (px < 0 || py < 0 || px >= N || py >= N) continue;
              for (int i = 0; i < 3; i++) img[((size_t)py * N + px) * 3 + i] = f.data()[byte + i];
            }
        }
    FILE *o = fopen(argv[2], "wb");
    if (!o) return 2;
    fprintf(o, "P6\n%d %d\n255\n", N, N);
    fwrite(img.data(), 1, img.size(), o);
    fclose(o);
    printf("Draufsicht nach %s\n", argv[2]);
    return 0;
  }
  if (!strcmp(argv[1], "--side") && argc >= 6) {  // Seitenansicht: --side out.ppm SHADER T AZIMUT_GRAD (Blick horizontal auf den stehenden Wuerfel)
    if (!gl.use_shader(argv[3], err)) { fprintf(stderr, "%s\n", err.c_str()); return 2; }
    gl.render((float)atof(argv[4]), in, f);
    cube::SkinGeo sk;
    cube::PanelMap pm[6];
    cube::make_panel_maps(pi_layout::blocks, pm);
    const int N = 640;
    std::vector<uint8_t> img((size_t)N * N * 3, 0);
    const double up[3] = {0.57735027, 0.57735027, 0.57735027};
    double ref[3] = {0, 0, 1};
    double dr = ref[0] * up[0] + ref[1] * up[1] + ref[2] * up[2];
    double e2[3] = {ref[0] - up[0] * dr, ref[1] - up[1] * dr, ref[2] - up[2] * dr};
    double l = std::sqrt(e2[0] * e2[0] + e2[1] * e2[1] + e2[2] * e2[2]);
    for (double &v : e2) v /= l;
    const double e1[3] = {e2[1] * up[2] - e2[2] * up[1], e2[2] * up[0] - e2[0] * up[2], e2[0] * up[1] - e2[1] * up[0]};
    const double az = atof(argv[5]) * 3.14159265358979 / 180.0;
    double vd[3], rt[3];  // vd: Richtung zum Betrachter (waagerecht), rt: rechts im Bild
    for (int i = 0; i < 3; i++) vd[i] = std::cos(az) * e1[i] + std::sin(az) * e2[i];
    rt[0] = up[1] * vd[2] - up[2] * vd[1]; rt[1] = up[2] * vd[0] - up[0] * vd[2]; rt[2] = up[0] * vd[1] - up[1] * vd[0];
    const double scale = N / 4.0;
    for (int face = 0; face < 6; face++) {
      double c[3];
      for (int i = 0; i < 3; i++) c[i] = sk.g[face].p0[i] + 31.5 * sk.g[face].ru[i] + 31.5 * sk.g[face].rv[i];
      if (c[0] * vd[0] + c[1] * vd[1] + c[2] * vd[2] <= 0) continue;  // abgewandte Flaeche
      for (int u = 0; u < cube::FACE; u++)
        for (int v = 0; v < cube::FACE; v++) {
          double P[3];
          for (int i = 0; i < 3; i++) P[i] = sk.g[face].p0[i] + u * sk.g[face].ru[i] + v * sk.g[face].rv[i];
          const double x = (P[0] * rt[0] + P[1] * rt[1] + P[2] * rt[2]) * scale + N / 2, y = N / 2 - (P[0] * up[0] + P[1] * up[1] + P[2] * up[2]) * scale;
          const int byte = pm[face].base + u * pm[face].du + v * pm[face].dv;
          for (int dy = -3; dy <= 3; dy++)
            for (int dx = -3; dx <= 3; dx++) {
              const int px = (int)x + dx, py = (int)y + dy;
              if (px < 0 || py < 0 || px >= N || py >= N) continue;
              for (int i = 0; i < 3; i++) img[((size_t)py * N + px) * 3 + i] = f.data()[byte + i];
            }
        }
    }
    FILE *o = fopen(argv[2], "wb");
    if (!o) return 2;
    fprintf(o, "P6\n%d %d\n255\n", N, N);
    fwrite(img.data(), 1, img.size(), o);
    fclose(o);
    printf("Seitenansicht nach %s\n", argv[2]);
    return 0;
  }
  fprintf(stderr, "Unbekannte Option\n");
  return 1;
}
