#pragma once
#include <array>
#include <memory>
#include <string>
#include <gz/rendering/RenderTypes.hh>

namespace clouds {
struct Settings {
  float base = 320, thickness = 360, density = .024, range = 6500;
  float east = 4, north = 1;
  int samples = 40, divisor = 2;
  bool sky = true;
  void validate() const;
};

struct View {
  int width, height;
  float nearClip, farClip;
  bool reverse;
  std::array<float, 3> origin;
  std::array<float, 9> basis;
};

class Volume {
 public:
  void draw(const Settings &, const View &);
  void clear();
  unsigned long frames = 0;
 private:
  unsigned vao = 0, fbo = 0, buffer = 0, field = 0, detail = 0;
  unsigned volume = 0, sky = 0, resolve = 0;
  int width = 0, height = 0;
  void init();
};

class Renderer {
 public:
  explicit Renderer(Settings settings = {});
  ~Renderer();
  void update(const gz::rendering::ScenePtr &scene);
  void update();
  void clear();
  unsigned long frames() const;
  size_t cameras() const;
 private:
  struct Impl;
  std::unique_ptr<Impl> impl;
};
}
