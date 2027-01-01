// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#include <android/hardware_buffer.h>
#include <poll.h>
#include <unistd.h>
#include <atomic>
#include <cstring>
#include "display_planes.h"

// Owned for the lifetime of gpu-host. Calls under present_lock_, including context migration
// after a guest relaunch. DisplayOut may release a slot on a different thread.
class PlaneRenderer {
  using Frame = idroid::planes::Frame;
  using Layer = idroid::planes::Layer;
  struct Slot {
    AHardwareBuffer* buffer = nullptr;
    GLuint target = 0;
    unsigned w = 0, h = 0;
    std::atomic<int> state{-1};  // available (-1), outstanding (-2), abandoned (-3), or release fence
  } slots_[8];
  struct Texture {
    GLuint id = 0;
    unsigned w = 0, h = 0;
    GLenum internal = 0;
  };
  struct Cache {
    uint64_t serial = 0;
    unsigned active = 0;
    Texture tex[4][2]{};
  } panels_[2];
  EGLDisplay display_ = EGL_NO_DISPLAY;
  EGLContext context_ = EGL_NO_CONTEXT;
  GLuint program_ = 0, fbo_ = 0;
  bool failed_ = false;
  PFNEGLGETNATIVECLIENTBUFFERANDROIDPROC native_ = nullptr;
  PFNEGLCREATEIMAGEKHRPROC create_ = nullptr;
  PFNEGLDESTROYIMAGEKHRPROC destroy_ = nullptr;
  PFNGLEGLIMAGETARGETTEXTURE2DOESPROC bind_ = nullptr;
  PFNEGLCREATESYNCKHRPROC sync_ = nullptr;
  PFNEGLDESTROYSYNCKHRPROC unsync_ = nullptr;
  PFNEGLDUPNATIVEFENCEFDANDROIDPROC dup_ = nullptr;

  static void release(void* key, int32_t fence, bool abandoned) {
    if (abandoned && fence >= 0) close(fence);
    static_cast<Slot*>(key)->state.store(abandoned ? -3 : fence, std::memory_order_release);
  }

  Slot* acquire(const Frame& f, const RvgAndroidAhbSink& sink, bool* busy) {
    for (unsigned index = 0; index < 8 && index < sink.max_images; ++index) {
      auto& s = slots_[index];
      int fd = s.state.load(std::memory_order_acquire);
      if (fd == -2) continue;
      if (fd >= 0) {
        pollfd p{fd, POLLIN, 0};
        if (poll(&p, 1, 0) <= 0) continue;
        close(fd);
        fd = p.revents == POLLIN ? -1 : -3;
      }
      s.state.store(-1);
      if (s.buffer && (fd == -3 || s.w != f.width || s.h != f.height)) {
        if (sink.retire_ring) sink.retire_ring(sink.ctx, &s);
        glDeleteTextures(1, &s.target);
        s.target = 0;
        AHardwareBuffer_release(s.buffer);
        s.buffer = nullptr;
      }
      if (!s.buffer) {
        AHardwareBuffer_Desc desc{};
        desc.width = f.width;
        desc.height = f.height;
        desc.layers = 1;
        desc.format = AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM;
        desc.usage = sink.usage;
        if (AHardwareBuffer_allocate(&desc, &s.buffer) != 0) return nullptr;
        s.w = f.width;
        s.h = f.height;
      }
      return &s;
    }
    if (busy) *busy = true;
    return nullptr;
  }

  bool init() {
    display_ = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (!eglInitialize(display_, nullptr, nullptr)) return false;
    EGLConfig config;
    EGLint n = 0;
    const EGLint attrs[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT_KHR, EGL_SURFACE_TYPE,
                            EGL_PBUFFER_BIT, EGL_NONE};
    if (!eglChooseConfig(display_, attrs, &config, 1, &n) || !n) return false;
    const EGLint version[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    context_ = eglCreateContext(display_, config, EGL_NO_CONTEXT, version);
    if (!context_) return false;
#define PLANE_EXT(fn, name) fn = reinterpret_cast<decltype(fn)>(eglGetProcAddress(#name))
    PLANE_EXT(native_, eglGetNativeClientBufferANDROID);
    PLANE_EXT(create_, eglCreateImageKHR);
    PLANE_EXT(destroy_, eglDestroyImageKHR);
    PLANE_EXT(bind_, glEGLImageTargetTexture2DOES);
    PLANE_EXT(sync_, eglCreateSyncKHR);
    PLANE_EXT(unsync_, eglDestroySyncKHR);
    PLANE_EXT(dup_, eglDupNativeFenceFDANDROID);
#undef PLANE_EXT
    return native_ && create_ && destroy_ && bind_;
  }

  bool link() {
    const char* vertex = R"(#version 300 es
uniform vec4 dest, crop;
uniform int turn;
out highp vec2 uv;
void main() {
  vec2 p=vec2(gl_VertexID&1,gl_VertexID>>1);
  gl_Position=vec4((dest.xy+p*dest.zw)*2.0-1.0,0,1);
  if(turn==1) p=vec2(1.0-p.y,p.x);
  else if(turn==2) p=1.0-p;
  else if(turn==3) p=vec2(p.y,1.0-p.x);
  uv=crop.xy+p*crop.zw;
})";
    const char* fragment = R"(#version 300 es
precision highp float;
precision highp usampler2D;
uniform sampler2D rgb, chroma;
uniform usampler2D y10, uv10;
uniform int kind;
uniform vec2 coeff;
uniform vec4 levels, bounds;
in highp vec2 uv;
out vec4 color;
void main() {
  vec2 q=clamp(uv,bounds.xy,bounds.zw);
  if(kind<3) {
    vec4 c=texture(rgb,q);
    color=kind==0 ? c.bgra : (kind==1 ? c : c.gbar);
  } else {
    vec3 a;
    if(kind==4) {
      a=vec3(uvec3(texture(y10,q).r,texture(uv10,q).rg)>>6u)/1023.0;
    } else {
      a=vec3(texture(rgb,q).r,texture(chroma,q).rg);
    }
    float y=(a.x-levels.x)/levels.y;
    vec2 cbcr=(a.yz-levels.z)/levels.w;
    float r=y+2.0*(1.0-coeff.x)*cbcr.y;
    float b=y+2.0*(1.0-coeff.y)*cbcr.x;
    float g=(y-coeff.x*r-coeff.y*b)/(1.0-coeff.x-coeff.y);
    color=vec4(r,g,b,1);
  }
})";
    program_ = glCreateProgram();
    for (GLenum kind : {GL_VERTEX_SHADER, GL_FRAGMENT_SHADER}) {
      GLuint shader = glCreateShader(kind);
      glShaderSource(shader, 1, kind == GL_VERTEX_SHADER ? &vertex : &fragment, nullptr);
      glCompileShader(shader);
      glAttachShader(program_, shader);
      glDeleteShader(shader);
    }
    glLinkProgram(program_);
    GLint ok = 0;
    glGetProgramiv(program_, GL_LINK_STATUS, &ok);
    if (!ok) return false;
    glUseProgram(program_);
    glUniform1i(loc("rgb"), 0);
    glUniform1i(loc("chroma"), 1);
    glUniform1i(loc("y10"), 2);
    glUniform1i(loc("uv10"), 3);
    glGenFramebuffers(1, &fbo_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_BLEND);
    return true;
  }

  GLint loc(const char* s) const { return glGetUniformLocation(program_, s); }

  void bind_layer(const Layer& l, const Frame& f, const uint8_t* ram, Cache& cache) {
    using namespace idroid::planes;
    bool yuv = video(l.format), wide = ten(l.format);
    for (int i = 0; i < (yuv ? 2 : 1); ++i) {
      auto& t = cache.tex[l.slot][i];
      const auto& a = i ? l.uv : l.y;
      glActiveTexture(GL_TEXTURE0 + i + (wide ? 2 : 0));
      if (!t.id) glGenTextures(1, &t.id);
      glBindTexture(GL_TEXTURE_2D, t.id);
      if (!(f.changed & (1u << l.slot))) continue;
      GLenum internal = wide ? (i ? GL_RG16UI : GL_R16UI) : yuv ? (i ? GL_RG8 : GL_R8) : GL_RGBA8;
      GLenum fmt = wide ? (i ? GL_RG_INTEGER : GL_RED_INTEGER) : yuv ? (i ? GL_RG : GL_RED) : GL_RGBA;
      GLenum type = wide ? GL_UNSIGNED_SHORT : GL_UNSIGNED_BYTE;
      if (t.w != a.width || t.h != a.height || t.internal != internal) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, wide ? GL_NEAREST : GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, wide ? GL_NEAREST : GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, internal, a.width, a.height, 0, fmt, type, nullptr);
        t.w = a.width;
        t.h = a.height;
        t.internal = internal;
      }
      int bytes = yuv ? (i + 1) * (wide ? 2 : 1) : 4;
      glPixelStorei(GL_UNPACK_ROW_LENGTH, a.stride / bytes);
      glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, a.width, a.height, fmt, type, ram + a.at);
    }
  }

  void draw(const Layer& l, const Frame& f, const uint8_t* ram, Cache& cache) {
    bind_layer(l, f, ram, cache);
    const bool yuv = idroid::planes::video(l.format), wide = idroid::planes::ten(l.format);
    const float w = l.y.width, h = l.y.height;
    const auto* s = l.src;
    const auto* d = l.dst;
    glUniform4f(loc("crop"), s[0]/w, s[1]/h, s[2]/w, s[3]/h);
    glUniform4f(loc("bounds"), (s[0]+.5f)/w, (s[1]+.5f)/h, (s[0]+s[2]-.5f)/w, (s[1]+s[3]-.5f)/h);
    glUniform4f(loc("dest"), float(d[0])/f.width, float(d[1])/f.height, float(d[2])/f.width, float(d[3])/f.height);
    glUniform1i(loc("turn"), l.turn);
    glUniform1i(loc("kind"), wide ? 4 : yuv ? 3 : l.format == 32 ? 2 : l.format == 0x52474241 ? 1 : 0);
    if (yuv) {
      bool hd = l.matrix == 1 || l.matrix == 7 || (!l.matrix && (w >= 1280 || h >= 720));
      glUniform2f(loc("coeff"), l.matrix == 9 ? .2627f : hd ? .2126f : .299f,
                                 l.matrix == 9 ? .0593f : hd ? .0722f : .114f);
      bool full = l.format == 0x78663230 || l.format == 0x34323066;
      float k = wide ? 4.f/1023 : 1.f/255;
      glUniform4f(loc("levels"), full ? 0 : 16*k, full ? 1 : 219*k, 128*k, full ? 1 : 224*k);
    }
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  }

 public:
  bool render(const Frame& f, const void* ram, uint64_t size, DisplayOut& out, bool* busy = nullptr) {
    if (busy) *busy = false;
    if (failed_ || !ram || !idroid::planes::valid(f, size) || !out.showing()) return false;
    auto& c = panels_[f.display];
    unsigned active = 0;
    for (unsigned i = 0; i < f.count; ++i) {
      unsigned bit = 1u << f.layers[i].slot;
      if (!(f.changed & bit) && (c.serial != f.previous || !(c.active & bit))) return false;
      active |= bit;
    }
    auto sink = out.ahb_sink();
    if (!sink.present) return false;
    if (!context_ && !init()) { failed_ = true; return false; }
    if (!eglMakeCurrent(display_, EGL_NO_SURFACE, EGL_NO_SURFACE, context_)) return false;
    struct Unbind {
      EGLDisplay d;
      ~Unbind() { eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT); }
    } unbind{display_};
    if (!program_ && !link()) { failed_ = true; return false; }
    Slot* slot = acquire(f, sink, busy);
    if (!slot) {
      // All buffers on screen: skip delivery but keep the delta for the next frame.
      // A successful busy reply means the producer can reuse its input pages.
      if (!busy || !*busy) return false;
      c.serial = 0;
      for (unsigned i = 0; i < f.count; ++i)
        bind_layer(f.layers[i], f, static_cast<const uint8_t*>(ram), c);
      if (glGetError()) { failed_ = true; return false; }
      c.active = active;
      c.serial = f.serial;
      return true;
    }
    // This texture is an EGLImage sibling until the corresponding buffer retires.
    if (!slot->target) {
      const EGLint attrs[] = {EGL_IMAGE_PRESERVED_KHR, EGL_TRUE, EGL_NONE};
      auto image = create_(display_, EGL_NO_CONTEXT, EGL_NATIVE_BUFFER_ANDROID, native_(slot->buffer), attrs);
      if (!image) return false;
      glActiveTexture(GL_TEXTURE4);
      glGenTextures(1, &slot->target);
      glBindTexture(GL_TEXTURE_2D, slot->target);
      bind_(GL_TEXTURE_2D, image);
      destroy_(display_, image);
      if (glGetError()) {
        glDeleteTextures(1, &slot->target);
        slot->target = 0;
        return false;
      }
    }
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, slot->target, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE || glGetError()) return false;
    glViewport(0, 0, f.width, f.height);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    c.serial = 0;
    for (unsigned i = 0; i < f.count; ++i) draw(f.layers[i], f, static_cast<const uint8_t*>(ram), c);
    if (glGetError()) { glFinish(); failed_ = true; return false; }
    c.active = active;
    c.serial = f.serial;
    int fence = -1;
    if (sync_ && unsync_ && dup_) {
      EGLSyncKHR s = sync_(display_, EGL_SYNC_NATIVE_FENCE_ANDROID, nullptr);
      if (s) {
        glFlush();
        fence = dup_(display_, s);
        unsync_(display_, s);
      }
    }
    if (fence < 0) glFinish();
    slot->state.store(-2);
    out.note_presented(f.swap);
    out.note_drawn(f.swap);
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC, &now);
    sink.present(sink.ctx, slot, slot->buffer, fence, now.tv_sec * 1000000000LL + now.tv_nsec, release, slot);
    return true;
  }
};
