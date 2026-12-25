// OpenGL-ES-2-Renderer fuer den Wuerfel (ohne Fenster, EGL). Ein Fragment-Shader berechnet jedes der 6 x 64 x 64 Pixel aus seiner
// 3D-Position auf der Wuerfelhaut; das Ergebnis wird in ein cube::Frame zurueckgelesen und geht wie jede andere Animation an die Panels.
#pragma once
#include <string>
#include <vector>

#include "anim.h"

namespace glcube {

struct Timing {
  double draw_ms = 0;  // Zeichnen bis glFinish (GPU-Zeit einschliesslich Warten)
  double read_ms = 0;  // glReadPixels + Umkopieren ins Frame
};

const std::vector<std::string> &shader_names();

class Renderer {
 public:
  Renderer();
  ~Renderer();
  Renderer(const Renderer &) = delete;
  Renderer &operator=(const Renderer &) = delete;
  bool init(const cube::CubeLayout &lay, std::string &err);
  bool use_shader(const std::string &name, std::string &err);
  const std::string &info() const { return info_; }
  // t: Sekunden seit Start. Das Frame wird komplett ueberschrieben.
  void render(float t, const cube::Inputs &in, cube::Frame &out, Timing *tm = nullptr);

 private:
  struct Impl;
  Impl *p_;
  std::string info_;
};

}  // namespace glcube
