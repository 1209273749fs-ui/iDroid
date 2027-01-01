// SPDX-License-Identifier: GPL-3.0-or-later
// Test-only host substitute. Mesa renders into an ordinary GL texture.
// Read it synchronously here. AHB import and native fences need Android.
#pragma once
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#include <cstring>
#include <vector>
#include <cstdint>

enum {
  AHARDWAREBUFFER_USAGE_GPU_FRAMEBUFFER = 1, AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE = 2,
  AHARDWAREBUFFER_USAGE_COMPOSER_OVERLAY = 4, AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN = 8,
  AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM = 1
};
struct AHardwareBuffer_Desc {
  uint32_t width, height, layers, format;
  uint64_t usage;
  uint32_t stride;
};
struct AHardwareBuffer {
  AHardwareBuffer_Desc desc{};
  std::vector<uint32_t> data;
};
inline int AHardwareBuffer_allocate(const AHardwareBuffer_Desc* d, AHardwareBuffer** out) {
  *out = new AHardwareBuffer;
  (*out)->desc = *d;
  (*out)->desc.stride = d->width;
  return 0;
}
inline void AHardwareBuffer_release(AHardwareBuffer* b) { delete b; }
inline void AHardwareBuffer_describe(AHardwareBuffer* b, AHardwareBuffer_Desc* d) { *d = b->desc; }
inline int AHardwareBuffer_lock(AHardwareBuffer* b, uint64_t, int, const void*, void** out) {
  b->data.resize(b->desc.width * b->desc.height);
  glReadPixels(0, 0, b->desc.width, b->desc.height, GL_RGBA, GL_UNSIGNED_BYTE, b->data.data());
  *out = b->data.data();
  return glGetError() != GL_NO_ERROR;
}
inline int AHardwareBuffer_unlock(AHardwareBuffer*, int*) { return 0; }
inline EGLClientBuffer native_buffer(const AHardwareBuffer* b) {
  return reinterpret_cast<EGLClientBuffer>(const_cast<AHardwareBuffer*>(b));
}
inline EGLImageKHR make_image(EGLDisplay, EGLContext, EGLenum, EGLClientBuffer b, const EGLint*) {
  return reinterpret_cast<EGLImageKHR>(b);
}
inline EGLBoolean destroy_image(EGLDisplay, EGLImageKHR) { return EGL_TRUE; }
inline void attach_image(GLenum target, GLeglImageOES image) {
  auto d = reinterpret_cast<AHardwareBuffer*>(image)->desc;
  glTexImage2D(target, 0, GL_RGBA8, d.width, d.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
}
inline auto test_proc(const char* name) -> decltype(eglGetProcAddress(name)) {
  using Proc = decltype(eglGetProcAddress(name));
  if (!strcmp(name, "eglGetNativeClientBufferANDROID")) return reinterpret_cast<Proc>(native_buffer);
  if (!strcmp(name, "eglCreateImageKHR")) return reinterpret_cast<Proc>(make_image);
  if (!strcmp(name, "eglDestroyImageKHR")) return reinterpret_cast<Proc>(destroy_image);
  if (!strcmp(name, "glEGLImageTargetTexture2DOES")) return reinterpret_cast<Proc>(attach_image);
  return nullptr;
}
#define eglGetProcAddress test_proc
