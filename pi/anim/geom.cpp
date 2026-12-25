#include "geom.h"

#include <cstdlib>

namespace cube {

static void cross(const double a[3], const double b[3], double o[3]) {
  o[0] = a[1] * b[2] - a[2] * b[1];
  o[1] = a[2] * b[0] - a[0] * b[2];
  o[2] = a[0] * b[1] - a[1] * b[0];
}

CubeGeom::CubeGeom() {
  const double down[3] = {-1 / std::sqrt(3.0), -1 / std::sqrt(3.0), -1 / std::sqrt(3.0)};
  for (int id = 0; id < 6; id++) {
    int axis = id % 3, sign = id < 3 ? 1 : -1;
    double n[3] = {0, 0, 0};
    n[axis] = sign;
    double dn = down[0] * n[0] + down[1] * n[1] + down[2] * n[2];
    double a[3] = {down[0] - dn * n[0], down[1] - dn * n[1], down[2] - dn * n[2]};
    double la = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    for (double &x : a) x /= la;
    double b[3];
    cross(n, a, b);
    for (int i = 0; i < 3; i++) {
      f_[id].n[i] = (int)std::lround(n[i]);
      f_[id].r[i] = (int)std::lround((a[i] + b[i]) / std::sqrt(2.0));
      f_[id].d[i] = (int)std::lround((a[i] - b[i]) / std::sqrt(2.0));
    }
  }
}

void CubeGeom::pixel_pos(int id, int u, int v, double out[3]) const {
  const FaceFrame &f = f_[id];
  double su = (u + 0.5) / 32.0 - 1.0, sv = (v + 0.5) / 32.0 - 1.0;
  for (int i = 0; i < 3; i++) out[i] = f.n[i] + su * f.r[i] + sv * f.d[i];
}

int CubeGeom::face_with_normal(const int v[3]) const {
  for (int id = 0; id < 6; id++)
    if (f_[id].n[0] == v[0] && f_[id].n[1] == v[1] && f_[id].n[2] == v[2]) return id;
  return -1;
}

Link CubeGeom::exit_link(int id, int k) const {
  Link L;
  const FaceFrame &f = f_[id];
  int ue, ve;
  const int *dir;  // Richtung der Kante, ueber die das Wasser laeuft
  const int *run;  // Achse entlang der Kante
  int pos;         // Pixelposition entlang der Kante
  if (k >= 0) { ue = FACE - 1; ve = FACE - 1 - k; dir = f.r; run = f.d; pos = ve; }
  else { ue = FACE - 1 + k; ve = FACE - 1; dir = f.d; run = f.r; pos = ue; }
  int nb = face_with_normal(dir);
  if (nb < 0) return L;
  const FaceFrame &g = f_[nb];
  // Die gemeinsame Kante liegt auf der Nachbarflaeche in Richtung -n (also u=0 oder v=0)?
  bool edge_u0 = true, edge_v0 = true;
  for (int i = 0; i < 3; i++) {
    if (f.n[i] != -g.r[i]) edge_u0 = false;
    if (f.n[i] != -g.d[i]) edge_v0 = false;
  }
  if (!edge_u0 && !edge_v0) return L;  // keine "obere" Kante der Nachbarflaeche -> kein Uebergang abwaerts
  double s = (pos + 0.5) / 32.0 - 1.0;
  const int *axis = edge_u0 ? g.d : g.r;  // laufende Achse auf der Nachbarflaeche
  double c = 0;
  for (int i = 0; i < 3; i++) c += s * run[i] * axis[i];
  int w = (int)std::lround((c + 1.0) * 32.0 - 0.5);
  if (w < 0 || w >= FACE) return L;
  L.ok = true;
  L.face = nb;
  if (edge_u0) { L.u = 0; L.v = w; } else { L.u = w; L.v = 0; }
  L.k = L.u - L.v;
  return L;
}

int CubeGeom::edge_neighbor(int id, int edge, int pos) const {
  const FaceFrame &f = f_[id];
  int dir[3], run[3];
  const int *dsrc = (edge & 1) ? f.d : f.r;
  const int *rsrc = (edge & 1) ? f.r : f.d;
  int sgn = (edge < 2) ? 1 : -1;
  for (int i = 0; i < 3; i++) { dir[i] = sgn * dsrc[i]; run[i] = rsrc[i]; }
  int nb = face_with_normal(dir);
  const FaceFrame &g = f_[nb];
  // Wo liegt die gemeinsame Kante auf der Nachbarflaeche? Sie liegt in Richtung der Normalen n von dort aus gesehen.
  int fixed_u = -1, fixed_v = -1;
  bool run_is_v = true;
  auto same = [&](const int *a, int s) { return a[0] * s == f.n[0] && a[1] * s == f.n[1] && a[2] * s == f.n[2]; };
  if (same(g.r, +1)) { fixed_u = FACE - 1; run_is_v = true; }
  else if (same(g.r, -1)) { fixed_u = 0; run_is_v = true; }
  else if (same(g.d, +1)) { fixed_v = FACE - 1; run_is_v = false; }
  else { fixed_v = 0; run_is_v = false; }
  const int *axis = run_is_v ? g.d : g.r;
  double s = (pos + 0.5) / 32.0 - 1.0, c = 0;
  for (int i = 0; i < 3; i++) c += s * run[i] * axis[i];
  int w = (int)std::lround((c + 1.0) * 32.0 - 0.5);
  if (w < 0) w = 0;
  if (w > FACE - 1) w = FACE - 1;
  return run_is_v ? cell_index(nb, fixed_u, w) : cell_index(nb, w, fixed_v);
}

}  // namespace cube
