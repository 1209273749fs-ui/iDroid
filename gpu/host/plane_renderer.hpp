// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#include <android/hardware_buffer.h>
#ifdef TIANMEN_LAB_INPUT
#include <fcntl.h>
#endif
#include <poll.h>
#include <unistd.h>
#include <atomic>
#include <chrono>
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
    uint64_t versions[4]{};
    Texture tex[4][2]{};
  } panels_[2];
  EGLDisplay display_ = EGL_NO_DISPLAY;
  EGLContext context_ = EGL_NO_CONTEXT;
  EGLConfig config_{};
  bool bind_failed_ = false, lost_ = false, allocation_failed_ = false;
  unsigned resets_ = 0;
  bool pending_reset_ = false;
  GLuint program_ = 0, fbo_ = 0;
  bool failed_ = false;
  using Clock = std::chrono::steady_clock;
  Clock::time_point retry_at_{};
  unsigned delay_ = 0, notice_ = 0;
  Texture staging_{};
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
        if (AHardwareBuffer_allocate(&desc, &s.buffer) != 0) {
          allocation_failed_ = true;
          return nullptr;
        }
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
    EGLConfig& config = config_;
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
)"
#ifdef TIANMEN_LAB_INPUT
R"(uniform int markBase;
)"
#endif
R"(
uniform vec3 rows[3];
uniform vec2 coeff;
uniform vec4 levels, bounds;
in highp vec2 uv;
out vec4 color;
vec2 filtered10(highp usampler2D plane, vec2 p) {
  ivec2 maxPos=textureSize(plane,0)-1;
  vec2 xy=p*vec2(maxPos+1)-0.5;
  ivec2 lo=clamp(ivec2(floor(xy)),ivec2(0),maxPos);
  ivec2 hi=clamp(ivec2(floor(xy))+1,ivec2(0),maxPos);
  vec2 t=fract(xy);
  vec2 a=mix(vec2(texelFetch(plane,lo,0).rg>>6u),vec2(texelFetch(plane,ivec2(hi.x,lo.y),0).rg>>6u),t.x);
  vec2 b=mix(vec2(texelFetch(plane,ivec2(lo.x,hi.y),0).rg>>6u),vec2(texelFetch(plane,hi,0).rg>>6u),t.x);
  return mix(a,b,t.y)/1023.0;
}
void main() {
  vec2 q=clamp(uv,bounds.xy,bounds.zw);
  if(kind>=5) {
    vec4 v;
    if(kind==5) {
      v=texelFetch(rgb,ivec2(gl_FragCoord.xy),0);
    } else {
      vec4 c=texelFetch(rgb,ivec2(q*vec2(textureSize(rgb,0))),0);
      v=vec4(kind==6 ? c.bgr : (kind==7 ? c.rgb : c.gba),1.0);
    }
    vec3 a=mix(v.rgb/12.92,pow((v.rgb+0.055)/1.055,vec3(2.4)),greaterThan(v.rgb,vec3(0.04045)));
    vec3 b=clamp(vec3(dot(rows[0],a),dot(rows[1],a),dot(rows[2],a)),0.0,1.0);
    color=vec4(mix(12.92*b,1.055*pow(b,vec3(1.0/2.4))-0.055,greaterThan(b,vec3(0.0031308))),v.a);
  } else if(kind<3) {
    vec4 c=texture(rgb,q);
    color=kind==0 ? c.bgra : (kind==1 ? c : c.gbar);
)"
#ifdef TIANMEN_LAB_INPUT
R"(    if(markBase==1 && all(equal(c,vec4(0.0)))) color=vec4(1,0,1,1);
)"
#endif
R"(
  } else {
    vec3 a;
    if(kind==4) {
      a=vec3(filtered10(y10,q).r,filtered10(uv10,q));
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

#ifdef TIANMEN_LAB_INPUT
  AHardwareBuffer* immutable_ = nullptr;
  int ready_fd_ = -1; // borrowed for render(), including an in-place retry
  bool order_input() {
    if (ready_fd_ < 0) return true;
    auto wait = reinterpret_cast<PFNEGLWAITSYNCKHRPROC>(eglGetProcAddress("eglWaitSyncKHR"));
    if (!sync_ || !unsync_ || !wait) return false;
    int copy = fcntl(ready_fd_, F_DUPFD_CLOEXEC, 0);
    if (copy < 0) return false;
    // EGL owns the duplicated descriptor once eglCreateSyncKHR is called.
    EGLint attrs[] = {EGL_SYNC_NATIVE_FENCE_FD_ANDROID, copy, EGL_NONE};
    EGLSyncKHR sync = sync_(display_, EGL_SYNC_NATIVE_FENCE_ANDROID, attrs);
    if (!sync) return false;
    bool ordered = wait(display_, sync, 0) == EGL_TRUE;
    unsync_(display_, sync);
    return ordered;
  }
  bool import_failed_ = false;
#endif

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
#ifdef TIANMEN_LAB_INPUT
      if (immutable_ && l.slot == 0) {
        const EGLint attrs[] = {EGL_IMAGE_PRESERVED_KHR, EGL_TRUE, EGL_NONE};
        auto image = create_(display_, EGL_NO_CONTEXT, EGL_NATIVE_BUFFER_ANDROID, native_(immutable_), attrs);
        if (!image) { import_failed_ = true; return; }
        if (stage_input) {
          // Lab alternative: snapshot GPU storage without a CPU map or readback.
          GLint prior = 0;
          glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prior);
          GLuint src = 0, read = 0;
          glGenTextures(1, &src);
          glBindTexture(GL_TEXTURE_2D, src);
          bind_(GL_TEXTURE_2D, image);
          destroy_(display_, image);
          glGenFramebuffers(1, &read);
          glBindFramebuffer(GL_READ_FRAMEBUFFER, read);
          glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, src, 0);
          glBindTexture(GL_TEXTURE_2D, t.id);
          if (glCheckFramebufferStatus(GL_READ_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            import_failed_ = true;
          } else {
            if (t.internal != GL_RGBA8 || t.w != a.width || t.h != a.height) {
              glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
              glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
              glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
              glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
              glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, a.width, a.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
              t.w = a.width; t.h = a.height; t.internal = GL_RGBA8;
            }
            glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, a.width, a.height);
          }
          glBindFramebuffer(GL_READ_FRAMEBUFFER, prior);
          glDeleteFramebuffers(1, &read);
          glDeleteTextures(1, &src);
          continue;
        }
        bind_(GL_TEXTURE_2D, image);
        destroy_(display_, image);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        // Force glTexImage2D when a later frame returns to RAM. Never write
        // through an EGLImage sibling with glTexSubImage2D.
        t.internal = 0;
        continue;
      }
#endif
      GLenum internal = wide ? (i ? GL_RG16UI : GL_R16UI) : yuv ? (i ? GL_RG8 : GL_R8) : GL_RGBA8;
      GLenum fmt = wide ? (i ? GL_RG_INTEGER : GL_RED_INTEGER) : yuv ? (i ? GL_RG : GL_RED) : GL_RGBA;
      GLenum type = wide ? GL_UNSIGNED_SHORT : GL_UNSIGNED_BYTE;
      int bytes = yuv ? (i + 1) * (wide ? 2 : 1) : 4;
      glPixelStorei(GL_UNPACK_ROW_LENGTH, a.stride / bytes);
      if (t.w != a.width || t.h != a.height || t.internal != internal) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, wide ? GL_NEAREST : GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, wide ? GL_NEAREST : GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        // Define and populate in one call. Use the producer's padded stride
        // even on the first upload after a resize or format change.
        glTexImage2D(GL_TEXTURE_2D, 0, internal, a.width, a.height, 0, fmt, type, ram + a.at);
        t.w = a.width;
        t.h = a.height;
        t.internal = internal;
        continue;
      }
      glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, a.width, a.height, fmt, type, ram + a.at);
    }
  }

  void draw(const Layer& l, const Frame& f, const uint8_t* ram, Cache& cache, bool fuse) {
    bind_layer(l, f, ram, cache);
    const bool yuv = idroid::planes::video(l.format), wide = idroid::planes::ten(l.format);
    const float w = l.y.width, h = l.y.height;
    const auto* s = l.src;
    const auto* d = l.dst;
    glUniform4f(loc("crop"), s[0]/w, s[1]/h, s[2]/w, s[3]/h);
    glUniform4f(loc("bounds"), (s[0]+.5f)/w, (s[1]+.5f)/h, (s[0]+s[2]-.5f)/w, (s[1]+s[3]-.5f)/h);
    glUniform4f(loc("dest"), float(d[0])/f.width, float(d[1])/f.height, float(d[2])/f.width, float(d[3])/f.height);
#ifdef TIANMEN_LAB_INPUT
    glUniform1i(loc("markBase"), mark_input && l.slot == 0);
#endif
    glUniform1i(loc("turn"), l.turn);
    const int kind = wide ? 4 : yuv ? 3 : l.format == 32 ? 2 : l.format == 0x52474241 ? 1 : 0;
    glUniform1i(loc("kind"), fuse ? kind + 6 : kind);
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
  unsigned resets() const { return resets_; }
  bool allocation_failed() const { return allocation_failed_; }
  unsigned retry_ms() const {
    const auto now = Clock::now();
    if (retry_at_ <= now) return 0;
    return unsigned(std::chrono::ceil<std::chrono::milliseconds>(retry_at_ - now).count());
  }
  unsigned retry_notice() const { return notice_; }
  unsigned active(unsigned display) const { return panels_[display].active; }

#ifdef TIANMEN_LAB_INPUT
  // Lab only. The caller keeps the current input immutable across all
  // deltas. Reuse requires BOTH replacement and the final sampling fence.
  // Failed submissions are not permission to reuse any input.
  void (*sampled)(void*, int) = nullptr;
  void* sampled_ctx = nullptr;
  // A relay fixture can capture the output instead of opening a second panel.
  RvgAndroidAhbSink* capture = nullptr;
  bool stage_input = false;
  bool mark_input = false;
  bool render_immutable(const Frame& f, const void* ram, uint64_t size, DisplayOut& out,
                        bool* busy, AHardwareBuffer* buffer, int ready_fd = -1) {
    if (!buffer || !busy || !f.count || !(f.changed & 1) || !idroid::planes::valid(f, size))
      return false;
    const auto& base = f.layers[0];
    if (base.slot || base.format != 0x52474241) return false;
    AHardwareBuffer_Desc d{};
    AHardwareBuffer_describe(buffer, &d);
    if (d.layers != 1 || d.width != base.y.width || d.height != base.y.height ||
        d.format != AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM ||
        !(d.usage & AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE) ||
        (d.usage & AHARDWAREBUFFER_USAGE_PROTECTED_CONTENT)) return false;
    if (ready_fd < -1) return false;
    ready_fd_ = ready_fd;
    immutable_ = buffer;
    bool ok = render(f, ram, size, out, busy);
    immutable_ = nullptr;
    ready_fd_ = -1;
    return ok;
  }
#endif

  bool render(const Frame& f, const void* ram, uint64_t size, DisplayOut& out, bool* busy = nullptr,
              const DisplayColorState& color = {}) {
    notice_ = resets_ = 0;
    allocation_failed_ = false;
    if (busy) *busy = false;
    if (Clock::now() < retry_at_) return false;
    for (unsigned i = 0; i < 2; ++i) {
      bind_failed_ = lost_ = false;
      if (busy) *busy = false;
      if (pending_reset_) {
        reset_gl();
        if (pending_reset_) break;
      }
      if (attempt(f, ram, size, out, busy, color)) {
        delay_ = 0;
        return true;
      }
      if (!failed_) return false;
      // A failed bind touched no textures. Retry without throwing away a static overlay.
      if (!i && bind_failed_ && !lost_) {
        failed_ = false;
        continue;
      }
      reset_gl();
      if (pending_reset_) break;
    }
    delay_ = !delay_ ? 1 : delay_ < 16 ? 2 * delay_ : 16;
    notice_ = delay_;
    retry_at_ = Clock::now() + std::chrono::seconds(delay_);
    return false;
  }

 private:
  void reset_gl() {
    ++resets_;
    pending_reset_ = false;
    // Preserve only committed input textures. FBOs are context-local, and
    // the sink still owns all in-flight buffers and release fences.
    if (context_ && (program_ || panels_[0].active || panels_[1].active) && !lost_) {
      const EGLint attrs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
      EGLContext next = eglCreateContext(display_, config_, context_, attrs);
      if (next && eglMakeCurrent(display_, EGL_NO_SURFACE, EGL_NO_SURFACE, next)) {
        bool valid = true;
        for (auto& cache : panels_) {
          for (unsigned slot = 0; slot < 4; ++slot) {
            for (auto& t : cache.tex[slot]) {
              if (!(cache.active & (1u << slot))) {
                if (t.id) glDeleteTextures(1, &t.id);
                t = {};
              } else if (t.id && !glIsTexture(t.id)) {
                valid = false;
              }
            }
          }
        }
        for (auto& s : slots_) if (s.target) glDeleteTextures(1, &s.target);
        if (staging_.id) glDeleteTextures(1, &staging_.id);
        if (program_) glDeleteProgram(program_);
        valid = valid && glGetError() == GL_NO_ERROR;
        eglMakeCurrent(display_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (valid) {
          eglDestroyContext(display_, context_);
          context_ = next;
          for (auto& s : slots_) s.target = 0;
          program_ = fbo_ = 0;
          staging_ = {};
          failed_ = false;
          return;
        }
      } else if (eglGetError() != EGL_CONTEXT_LOST) {
        // The old context was never modified. Rebind it after a transient
        // bind error, or retry replacement before using partially written state.
        if (next) eglDestroyContext(display_, next);
        pending_reset_ = !bind_failed_;
        failed_ = false;
        return;
      }
      if (next) eglDestroyContext(display_, next);
    }
    if (context_) eglDestroyContext(display_, context_);
    context_ = EGL_NO_CONTEXT;
    for (auto& s : slots_) s.target = 0;
    for (auto& c : panels_) c = {};
    program_ = fbo_ = 0;
    staging_ = {};
    failed_ = false;
  }

  static bool is_identity(const DisplayColorState& color) {
    return !memcmp(color.matrix, DisplayColorState{}.matrix, sizeof color.matrix);
  }

  bool attempt(const Frame& f, const void* ram, uint64_t size, DisplayOut& out, bool* busy,
               const DisplayColorState& color) {
    if (busy) *busy = false;
#ifdef TIANMEN_LAB_INPUT
    import_failed_ = false;
#endif
    if (failed_ || !ram || !idroid::planes::valid(f, size)) return false;
#ifdef TIANMEN_LAB_INPUT
    if (!capture)
#endif
      if (!f.cache_only && !out.showing()) return false;
    auto& c = panels_[f.display];
    unsigned active = 0, missing = 0;
    for (unsigned i = 0; i < f.count; ++i) {
      unsigned bit = 1u << f.layers[i].slot;
      unsigned slot = f.layers[i].slot;
      if (!(f.changed & bit)) {
        if (!f.versions[slot]) {
          if (c.serial != f.previous || !(c.active & bit)) return false;
        } else if (!idroid::planes::retained(c.active, slot, c.versions[slot], f.versions[slot])) {
          missing |= bit;
        }
      }
      active |= bit;
    }
    auto sink = out.ahb_sink();
#ifdef TIANMEN_LAB_INPUT
    if (capture) sink = *capture;
#endif
    if (!f.cache_only && !sink.present) return false;
    if (!context_ && !init()) { failed_ = true; return false; }
    if (!eglMakeCurrent(display_, EGL_NO_SURFACE, EGL_NO_SURFACE, context_)) {
      lost_ = eglGetError() == EGL_CONTEXT_LOST;
      bind_failed_ = failed_ = true;
      return false;
    }
    struct Unbind {
      EGLDisplay d;
      ~Unbind() { eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT); }
    } unbind{display_};
#ifdef TIANMEN_LAB_INPUT
    if (!order_input()) return false;
#endif
    if (!program_ && !link()) { failed_ = true; return false; }
    // Never carry a partially uploaded or deleted texture across a reset.
    c.active &= active & ~f.changed & ~missing;
    for (unsigned i = 0; i < 4; ++i) {
      if (!(active & (1u << i))) {
        for (auto& t : c.tex[i]) {
          if (t.id) glDeleteTextures(1, &t.id);
          t = {};
        }
      }
    }
    const bool hold = missing || f.cache_only;
    if (hold && busy) *busy = true;
    // Retire idle outputs of the old panel. Never reclaim an outstanding release fence.
    if (!hold) {
      for (auto& s : slots_) {
        if (!s.buffer || (s.w == f.width && s.h == f.height)) continue;
        int fd = s.state.load(std::memory_order_acquire);
        if (fd == -2) continue;
        if (fd >= 0) {
          pollfd p{fd, POLLIN, 0};
          if (poll(&p, 1, 0) <= 0) continue;
          close(fd);
        }
        s.state.store(-1);
        if (sink.retire_ring) sink.retire_ring(sink.ctx, &s);
        glDeleteTextures(1, &s.target);
        s.target = 0;
        AHardwareBuffer_release(s.buffer);
        s.buffer = nullptr;
      }
    }
    Slot* slot = hold ? nullptr : acquire(f, sink, busy);
    auto commit = [&] {
      c.active = active & ~missing;
      for (unsigned i = 0; i < 4; ++i) c.versions[i] = f.versions[i];
      c.serial = f.serial;
    };
    if (!slot) {
      // All buffers on screen: skip delivery but keep the delta for the next frame.
      // A successful busy reply means the producer can reuse its input pages.
      if (!busy || !*busy) return false;
      c.serial = 0;
      for (unsigned i = 0; i < f.count; ++i)
        if (f.changed & (1u << f.layers[i].slot))
          bind_layer(f.layers[i], f, static_cast<const uint8_t*>(ram), c);
#ifdef TIANMEN_LAB_INPUT
      if (import_failed_) return false;
#endif
      if (glGetError()) { failed_ = true; return false; }
      commit();
      return true;
    }
    // This texture is an EGLImage sibling until the corresponding buffer retires.
    if (!slot->target) {
      const EGLint attrs[] = {EGL_IMAGE_PRESERVED_KHR, EGL_TRUE, EGL_NONE};
      auto image = create_(display_, EGL_NO_CONTEXT, EGL_NATIVE_BUFFER_ANDROID, native_(slot->buffer), attrs);
      if (!image) { failed_ = true; return false; }
      glActiveTexture(GL_TEXTURE4);
      glGenTextures(1, &slot->target);
      glBindTexture(GL_TEXTURE_2D, slot->target);
      bind_(GL_TEXTURE_2D, image);
      destroy_(display_, image);
      if (glGetError()) {
        glDeleteTextures(1, &slot->target);
        slot->target = 0;
        failed_ = true;
        return false;
      }
    }
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    // One unscaled RGB layer over opaque black already has the final
    // premultiplied RGB. Grade that texel directly, without a full-size FBO.
    const auto& base = f.layers[0];
    const bool adjust = color.applied && !is_identity(color);
    // Rotation is applied to UVs in the vertex shader. At 1:1 every output
    // pixel still samples one texel, so grade in place even on quarter turns.
    // Keep the intermediate for filtering, video conversion and layer blending.
    const bool sideways = (base.turn & 1) != 0;
    const bool fuse = adjust && f.count == 1 && !idroid::planes::video(base.format) &&
                      base.src[2] == base.dst[sideways ? 3 : 2] &&
                      base.src[3] == base.dst[sideways ? 2 : 3];
    const bool grade = adjust && !fuse;
    if (adjust) glUniform3fv(loc("rows[0]"), 3, color.matrix);
    if (grade) {
      glActiveTexture(GL_TEXTURE4);
      if (!staging_.id) glGenTextures(1, &staging_.id);
      glBindTexture(GL_TEXTURE_2D, staging_.id);
      if (staging_.w != f.width || staging_.h != f.height) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, f.width, f.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        staging_.w = f.width;
        staging_.h = f.height;
      }
    } else if (staging_.id) {
      glDeleteTextures(1, &staging_.id);
      staging_ = {};
    }
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                           grade ? staging_.id : slot->target, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE || glGetError()) {
      failed_ = true;
      return false;
    }
    glViewport(0, 0, f.width, f.height);
#ifdef TIANMEN_LAB_INPUT
    glClearColor(0, mark_input ? 1 : 0, 0, 1);
#else
    glClearColor(0, 0, 0, 1);
#endif
    glClear(GL_COLOR_BUFFER_BIT);
    c.serial = 0;
    for (unsigned i = 0; i < f.count; ++i) draw(f.layers[i], f, static_cast<const uint8_t*>(ram), c, fuse);
    if (grade) {
      glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, slot->target, 0);
      glActiveTexture(GL_TEXTURE0);
      glBindTexture(GL_TEXTURE_2D, staging_.id);
      glUniform4f(loc("dest"), 0, 0, 1, 1);
      glUniform1i(loc("kind"), 5);
      glDisable(GL_BLEND);
      glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
      glEnable(GL_BLEND);
    }
#ifdef TIANMEN_LAB_INPUT
    if (import_failed_) return false;
#endif
    if (glGetError()) { glFinish(); failed_ = true; return false; }
    commit();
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
#ifdef TIANMEN_LAB_INPUT
    if (sampled) {
      // Includes overlay-only draws that sampled the cached input again.
      int copy = fence < 0 ? -1 : fcntl(fence, F_DUPFD_CLOEXEC, 0);
      if (copy < 0 && fence >= 0) glFinish();
      sampled(sampled_ctx, copy);
    }
#endif
    slot->state.store(-2);
#ifdef TIANMEN_LAB_INPUT
    if (!capture)
#endif
    {
      out.note_presented(f.swap, f.not_before_ns, color);
      out.note_drawn(f.swap);
    }
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC, &now);
    sink.present(sink.ctx, slot, slot->buffer, fence, now.tv_sec * 1000000000LL + now.tv_nsec, release, slot);
    return true;
  }
};
