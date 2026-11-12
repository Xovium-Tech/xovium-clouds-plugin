#define GL_GLEXT_PROTOTYPES
#include <GL/gl.h>
#include <zlib.h>
#include <algorithm>
#include <stdexcept>
#include <vector>
#include "Clouds.hh"
#include "Shaders.hh"

extern "C" const unsigned char xov_cloud_data[];
extern "C" const unsigned int xov_cloud_size;

namespace clouds {
namespace {
// OGRE caches GL state. Restore everything we change before OGRE continues.
struct State {
  GLint framebuffer, viewport[4], program, vao, active, tex0, tex1, tex2d;
  GLint sampler[2], blend[4], equation[2], depthFunc, unpack;
  GLboolean depthMask, blendOn, depthOn, scissorOn, cullOn, stencilOn;
  State() {
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &framebuffer);
    glGetIntegerv(GL_VIEWPORT, viewport);
    glGetIntegerv(GL_CURRENT_PROGRAM, &program);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &unpack);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    for (int i=0; i<2; ++i) {
      glActiveTexture(GL_TEXTURE0+i);
      glGetIntegerv(GL_TEXTURE_BINDING_3D, i ? &tex1 : &tex0);
      glGetIntegerv(GL_SAMPLER_BINDING, &sampler[i]);
      glBindSampler(i, 0);
    }
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex2d);
    glGetIntegerv(GL_BLEND_SRC_RGB, &blend[0]);
    glGetIntegerv(GL_BLEND_DST_RGB, &blend[1]);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &blend[2]);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &blend[3]);
    glGetIntegerv(GL_BLEND_EQUATION_RGB, &equation[0]);
    glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &equation[1]);
    glGetIntegerv(GL_DEPTH_FUNC, &depthFunc);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
    blendOn = glIsEnabled(GL_BLEND);
    depthOn = glIsEnabled(GL_DEPTH_TEST);
    scissorOn = glIsEnabled(GL_SCISSOR_TEST);
    cullOn = glIsEnabled(GL_CULL_FACE);
    stencilOn = glIsEnabled(GL_STENCIL_TEST);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
  }
  void target() const {
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer);
    glViewport(viewport[0],viewport[1],viewport[2],viewport[3]);
  }
  ~State() {
    target();
    glUseProgram(program);
    glBindVertexArray(vao);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, unpack);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_3D,tex1);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_3D,tex0);
    glBindTexture(GL_TEXTURE_2D,tex2d);
    glBindSampler(0, sampler[0]);
    glBindSampler(1, sampler[1]);
    glActiveTexture(active);
    glDepthMask(depthMask);
    glDepthFunc(depthFunc);
    glBlendEquationSeparate(equation[0],equation[1]);
    glBlendFuncSeparate(blend[0],blend[1],blend[2],blend[3]);
    const auto set = [](GLenum cap, bool on) { on ? glEnable(cap) : glDisable(cap); };
    set(GL_BLEND, blendOn);
    set(GL_DEPTH_TEST, depthOn);
    set(GL_SCISSOR_TEST, scissorOn);
    set(GL_CULL_FACE, cullOn);
    set(GL_STENCIL_TEST, stencilOn);
  }
};

GLuint compile(GLenum type, const char *src) {
  GLuint id = glCreateShader(type);
  glShaderSource(id, 1, &src, nullptr);
  glCompileShader(id);
  GLint ok;
  glGetShaderiv(id, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[2048]{};
    glGetShaderInfoLog(id, sizeof log, nullptr, log);
    glDeleteShader(id);
    throw std::runtime_error(log);
  }
  return id;
}

GLuint program(const char *src) {
  GLuint vs = compile(GL_VERTEX_SHADER, glsl::vertex);
  GLuint id = glCreateProgram();
  glAttachShader(id, vs);
  glDeleteShader(vs);
  try {
    GLuint fs = compile(GL_FRAGMENT_SHADER, src);
    glAttachShader(id, fs);
    glDeleteShader(fs);
    glLinkProgram(id);
    GLint ok;
    glGetProgramiv(id, GL_LINK_STATUS, &ok);
    if (!ok) {
      char log[2048]{};
      glGetProgramInfoLog(id, sizeof log, nullptr, log);
      throw std::runtime_error(log);
    }
  } catch (...) {
    glDeleteProgram(id);
    throw;
  }
  return id;
}

void setup(GLenum target) {
  glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  if (target == GL_TEXTURE_2D) {
    glTexParameteri(target, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  }
}
}

void Volume::init() {
  constexpr size_t grid = 256*256*40*2;
  std::vector<unsigned char> data(grid+64*64*64);
  uLongf len = data.size();
  if (uncompress(data.data(), &len, xov_cloud_data, xov_cloud_size) != Z_OK || len != data.size())
    throw std::runtime_error("Invalid embedded weather data");
  volume = program(glsl::volume);
  sky = program(glsl::sky);
  resolve = program(glsl::resolve);
  // Ogre may leave a staging texture's pitch and slice stride active.
  constexpr GLenum packing[] = {GL_UNPACK_ROW_LENGTH,GL_UNPACK_IMAGE_HEIGHT,
    GL_UNPACK_SKIP_ROWS,GL_UNPACK_SKIP_PIXELS,GL_UNPACK_SKIP_IMAGES};
  GLint old[std::size(packing)];
  for (size_t i=0; i<std::size(packing); ++i) {
    glGetIntegerv(packing[i],&old[i]);
    glPixelStorei(packing[i],0);
  }
  glGenTextures(1,&field);
  glBindTexture(GL_TEXTURE_3D,field);
  setup(GL_TEXTURE_3D);
  glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
  glTexImage3D(GL_TEXTURE_3D,0,GL_RG8,256,256,40,0,GL_RG,GL_UNSIGNED_BYTE,data.data());
  glGenTextures(1,&detail);
  glBindTexture(GL_TEXTURE_3D,detail);
  setup(GL_TEXTURE_3D);
  glTexImage3D(GL_TEXTURE_3D,0,GL_R8,64,64,64,0,GL_RED,GL_UNSIGNED_BYTE,data.data()+grid);
  for (size_t i=0; i<std::size(packing); ++i) glPixelStorei(packing[i],old[i]);
  glGenVertexArrays(1,&vao);
  glGenFramebuffers(1,&fbo);
  glGenTextures(1,&buffer);
  glBindTexture(GL_TEXTURE_2D,buffer);
  setup(GL_TEXTURE_2D);
}

void Volume::draw(const Settings &s, const View &v) {
  State state;
  if (!vao) init();
  glBindVertexArray(vao);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER,fbo);
  // One scratch buffer for sequential cameras. Never resize back and forth
  // between the chase view and the two onboard cameras.
  const int w = std::min(1280,(v.width+s.divisor-1)/s.divisor);
  const int h = std::min(800,(v.height+s.divisor-1)/s.divisor);
  if (w>width || h>height) {
    width = std::max(width,w);
    height = std::max(height,h);
    glBindTexture(GL_TEXTURE_2D,buffer);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA16F,width,height,0,GL_RGBA,GL_FLOAT,nullptr);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,buffer,0);
    if (glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
      throw std::runtime_error("Incomplete cloud render target");
  }
  const auto use = [&](GLuint p) {
    glUseProgram(p);
    glUniformMatrix3fv(glGetUniformLocation(p,"basis"),1,GL_FALSE,v.basis.data());
  };
  glViewport(0,0,w,h);
  glBindTexture(GL_TEXTURE_3D,field);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_3D,detail);
  glActiveTexture(GL_TEXTURE0);
  use(volume);
  glUniform1i(glGetUniformLocation(volume,"detail"),1);
  glUniform3fv(glGetUniformLocation(volume,"origin"),1,v.origin.data());
  glUniform1f(glGetUniformLocation(volume,"height"),s.thickness);
  glUniform1f(glGetUniformLocation(volume,"rangeMetres"),s.range);
  glUniform1f(glGetUniformLocation(volume,"density"),s.density);
  glUniform1i(glGetUniformLocation(volume,"samples"),s.samples);
  glDrawArrays(GL_TRIANGLES,0,3);

  state.target();
  glEnable(GL_DEPTH_TEST);
  glDepthFunc(v.reverse ? GL_GEQUAL : GL_LEQUAL);
  if (s.sky) {
    use(sky);
    glUniform1f(glGetUniformLocation(sky,"farDepth"),v.reverse ? 0.f : 1.f);
    glDrawArrays(GL_TRIANGLES,0,3);
  }
  glEnable(GL_BLEND);
  glBlendEquation(GL_FUNC_ADD);
  glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
  glBindTexture(GL_TEXTURE_2D,buffer);
  use(resolve);
  glUniform2f(glGetUniformLocation(resolve,"used"),float(w)/width,float(h)/height);
  const float a = v.nearClip/(v.farClip-v.nearClip);
  glUniform3f(glGetUniformLocation(resolve,"depthParams"),v.nearClip,
              v.reverse ? -a : 1+a, (v.reverse ? 1.f : -1.f)*v.nearClip*(1+a));
  glDrawArrays(GL_TRIANGLES,0,3);
  ++frames;
}

void Volume::clear() {
  if (vao) glDeleteVertexArrays(1,&vao);
  if (fbo) glDeleteFramebuffers(1,&fbo);
  const GLuint textures[] = {buffer,field,detail};
  if (field || buffer || detail) glDeleteTextures(3,textures);
  for (auto p : {volume,sky,resolve}) if (p) glDeleteProgram(p);
  *this = {};
}
}
