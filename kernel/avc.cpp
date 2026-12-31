// SPDX-License-Identifier: GPL-3.0-or-later

// VideoToolbox decoders for the simulated iPhone and Mac. The callbacks below run on guest threads
// with guest TLS. Keep this translation unit freestanding: no host system calls,
// C++ runtime initialization, or host allocator. Ikernel provides the device fd.
//
// ABI sources: the CoreMedia, CoreVideo and VideoToolbox SDK interfaces and the
// CMBaseObject / VTVideoDecoder SPI declarations published by WebKit (r268805).
// On this arm64e cache CMBaseClassVersion is pointer-aligned. The emulator only
// selects this implementation for the cache and registration in kernel/avc.h.
#include "avc.h"
#include "log.h"

namespace idroid::avc {
namespace {
using Ref = void*;
using Size = unsigned long;
struct Dimensions {
  int width, height;
};
struct Table;
struct Video;
constexpr int kBadData = -12909, kUnsupported = -12910, kFailed = -12911, kEintr = 4;  // Darwin EINTR
constexpr unsigned kMaxBytes = 4 * 1024 * 1024, kCapacity = 64, k420v = 0x34323076;
constexpr unsigned kDoNotOutput = 2, kAsynchronous = 1, kDropped = 2;

using Factory = int (*)(unsigned, Ref, Ref*);
constexpr unsigned kX420 = 0x78343230;  // 10-bit video-range bi-planar YCbCr
constexpr bool packet_codec(unsigned codec) { return codec == kVp9 || codec == kAv1; }

void log_line(const char* msg, Size len) {
#ifdef __aarch64__
  register long x0 asm("x0") = kLogFd;
  register long x1 asm("x1") = reinterpret_cast<long>(msg);
  register long x2 asm("x2") = static_cast<long>(len);
  register long x8 asm("x8") = 64;  // Linux aarch64 __NR_write
  asm volatile("svc #0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x8) : "memory");
#else
  (void)msg;
  (void)len;
#endif
}

// One line about a video session, for a phone's log. No formatting: this runs as guest code.
void log_choice(unsigned codec, const char* what, int number = -1, int second = -1, int third = -1) {
  char line[200];
  Size n = 0;
  auto add = [&](const char* t) { while (*t && n < sizeof line - 1) line[n++] = *t++; };
  add("ikernel: video session ");
  add(codec == kHevc ? "hvc1" : codec == kVp9 ? "vp09" : codec == kAv1 ? "av01" : "avc1");
  add(what);
  for (int value : {number, second, third}) {
    if (value < 0) continue;
    char digits[12];
    Size d = sizeof digits;
    digits[--d] = 0;
    do digits[--d] = static_cast<char>('0' + value % 10); while (value /= 10);
    add(" ");
    add(digits + d);
  }
  line[n++] = '\n';
  log_line(line, n);
}

// How often the phone's decoder broke off in this process after it had taken a stream.
std::atomic<unsigned> broken_off{0};
constexpr unsigned kMostBreaks = 3;

template <class F>
F symbol(const char* name) {
  auto resolve = reinterpret_cast<Ref (*)(Ref, const char*)>(active.resolve);
  return reinterpret_cast<F>(resolve(reinterpret_cast<Ref>(-2), name));  // RTLD_DEFAULT
}

// Resolve once at creation. A missing interface leaves the original factory in charge.
struct Api {
  int (*open)(const char*, int);
  long (*send)(int, const void*, Size, int);
  long (*read)(int, void*, Size);
  int (*close)(int);
  int (*shutdown)(int, int);
  Ref (*malloc)(Size);
  void (*free)(Ref);
  Ref (*CFRetain)(Ref);
  void (*CFRelease)(Ref);
  Ref (*CFNumberCreate)(Ref, long, const void*);
  Ref (*CFDictionaryCreate)(Ref, Ref*, Ref*, long, Ref, Ref);
  Ref kCFTypeDictionaryKeyCallBacks, kCFTypeDictionaryValueCallBacks;
  Ref *kCVPixelBufferWidthKey, *kCVPixelBufferHeightKey, *kCVPixelBufferPixelFormatTypeKey;
  Ref* kCVPixelBufferIOSurfacePropertiesKey;
  int (*CMDerivedObjectCreate)(Ref, const Table*, Ref, Ref*);
  Video* (*CMBaseObjectGetDerivedStorage)(Ref);
  Dimensions (*CMVideoFormatDescriptionGetDimensions)(Ref);
  int (*getParameterSet)(Ref, Size, const uint8_t**, Size*, Size*, int*);
  Ref (*CMSampleBufferGetDataBuffer)(Ref);
  Size (*CMBlockBufferGetDataLength)(Ref);
  int (*CMBlockBufferCopyDataBytes)(Ref, Size, Size, void*);
  Ref (*VTVideoDecoderGetClassID)();
  int (*VTDecoderSessionSetPixelBufferAttributes)(Ref, Ref);
  Ref (*VTDecoderSessionGetPixelBufferPool)(Ref);
  int (*VTDecoderSessionEmitDecodedFrame)(Ref, Ref, int, unsigned, Ref);
  int (*CVPixelBufferPoolCreatePixelBuffer)(Ref, Ref, Ref*);
  unsigned (*CVPixelBufferGetPixelFormatType)(Ref);
  Size (*CVPixelBufferGetPlaneCount)(Ref);
  int (*CVPixelBufferLockBaseAddress)(Ref, Size);
  uint8_t* (*CVPixelBufferGetBaseAddressOfPlane)(Ref, Size);
  Size (*CVPixelBufferGetBytesPerRowOfPlane)(Ref, Size);
  Size (*CVPixelBufferGetHeightOfPlane)(Ref, Size);
  int (*CVPixelBufferUnlockBaseAddress)(Ref, Size);
  Ref (*CVPixelBufferGetIOSurface)(Ref);
  unsigned (*IOSurfaceGetID)(Ref);
  // Darwin arm64 passes the variadic ioctl argument on the stack. Place
  // it there as well as in x2 for the non-variadic syscall entry point.
  int (*ioctl)(int, Size, Ref, Ref, Ref, Ref, Ref, Ref, Ref);
  int* (*error)();  // Darwin libSystem __error()

  bool load(unsigned codec) {
#define RESOLVE(fn) \
  if (!(fn = symbol<decltype(fn)>(#fn))) return false
    RESOLVE(open);
    RESOLVE(send);
    RESOLVE(read);
    RESOLVE(close);
    RESOLVE(shutdown);
    RESOLVE(malloc);
    RESOLVE(free);
    RESOLVE(CFRetain);
    RESOLVE(CFRelease);
    RESOLVE(CFNumberCreate);
    RESOLVE(CFDictionaryCreate);
    RESOLVE(kCFTypeDictionaryKeyCallBacks);
    RESOLVE(kCFTypeDictionaryValueCallBacks);
    RESOLVE(kCVPixelBufferWidthKey);
    RESOLVE(kCVPixelBufferHeightKey);
    RESOLVE(kCVPixelBufferPixelFormatTypeKey);
    RESOLVE(kCVPixelBufferIOSurfacePropertiesKey);
    RESOLVE(CMDerivedObjectCreate);
    RESOLVE(CMBaseObjectGetDerivedStorage);
    RESOLVE(CMVideoFormatDescriptionGetDimensions);
    if (!packet_codec(codec)) {
      getParameterSet =
          symbol<decltype(getParameterSet)>(codec == kHevc ? "CMVideoFormatDescriptionGetHEVCParameterSetAtIndex"
                                                          : "CMVideoFormatDescriptionGetH264ParameterSetAtIndex");
      if (!getParameterSet) return false;
    }
    RESOLVE(CMSampleBufferGetDataBuffer);
    RESOLVE(CMBlockBufferGetDataLength);
    RESOLVE(CMBlockBufferCopyDataBytes);
    RESOLVE(VTVideoDecoderGetClassID);
    RESOLVE(VTDecoderSessionSetPixelBufferAttributes);
    RESOLVE(VTDecoderSessionGetPixelBufferPool);
    RESOLVE(VTDecoderSessionEmitDecodedFrame);
    RESOLVE(CVPixelBufferPoolCreatePixelBuffer);
    RESOLVE(CVPixelBufferGetPixelFormatType);
    RESOLVE(CVPixelBufferGetPlaneCount);
    RESOLVE(CVPixelBufferLockBaseAddress);
    RESOLVE(CVPixelBufferGetBaseAddressOfPlane);
    RESOLVE(CVPixelBufferGetBytesPerRowOfPlane);
    RESOLVE(CVPixelBufferGetHeightOfPlane);
    RESOLVE(CVPixelBufferUnlockBaseAddress);
    if (active.direct) {
      CVPixelBufferGetIOSurface = symbol<decltype(CVPixelBufferGetIOSurface)>("CVPixelBufferGetIOSurface");
      IOSurfaceGetID = symbol<decltype(IOSurfaceGetID)>("IOSurfaceGetID");
      ioctl = symbol<decltype(ioctl)>("ioctl");
    }
    error = symbol<decltype(error)>("__error");
#undef RESOLVE
    return true;
  }

  int connect(unsigned codec) const {
    char name[24];
    return open(device_name(codec, name), 2);  // O_RDWR
  }
};

struct Pending {
  Ref frame;
  unsigned tag, flags;
};

struct Video {
  Api api;
  Ref session, format;
  Ref inner;         // iOS's own decoder, where the phone's refused the stream or broke off
  unsigned type;     // the media type and the allocator that the factory was asked with
  Ref allocator;
  // The calls of the session under way, and whether VideoToolbox ended it (not: the link failed).
  static constexpr unsigned kEnded = 1u << 31;
  unsigned calls;
  bool ended() const { return __atomic_load_n(&calls, __ATOMIC_ACQUIRE) & kEnded; }
  unsigned innerTook;  // pictures that `inner` took
  bool innerFailed;
  int fd;
  unsigned codec;
  bool stopped, changingFd, primeIsCra, skipRasl, surfaces;
  enum : uint8_t { kUnsaid, kRealTime, kNotRealTime };
  uint8_t realTime;  // what the session's owner said of it (atomic): only iOS's decoder heeds it
  bool asked;        // whether hardware decodes it (atomic)
  unsigned pixelFormat, rowBytes, temporalLimit;
  unsigned width, height, submitted, delivered;
  static constexpr Size kChunkRows = 32;
  uint8_t *bytes, *scratch, *prime;
  Size capacity, primingBytes;
  Pending pending[kCapacity];

  bool interrupted() const {
    if (!api.error || cancelled()) return false;
    int* err = api.error();
    return err && *err == kEintr;
  }
  bool writeAll(const void* data, Size left) {
    auto p = static_cast<const uint8_t*>(data);
    while (left) {
      // ikernel's send path suppresses SIGPIPE on a disconnected session.
      long n = api.send(fd, p, left, 0);
      if (n < 0 && interrupted()) continue;
      if (n <= 0) return false;
      left -= n;
      p += n;
    }
    return true;
  }
  bool readAll(void* data, Size left) {
    auto p = static_cast<uint8_t*>(data);
    while (left) {
      long n = api.read(fd, p, left);
      if (n < 0 && interrupted()) continue;
      if (n <= 0) return false;
      left -= n;
      p += n;
    }
    return true;
  }
  bool put(uint32_t v) {
    v = __builtin_bswap32(v);
    return writeAll(&v, 4);
  }
  bool get(uint32_t& v) {
    if (!readAll(&v, 4)) return false;
    v = __builtin_bswap32(v);
    return true;
  }
  // Decode and drain own the fd. Invalidation can run concurrently, but must
  // never close a descriptor under a blocked reader or shut down a reused fd.
  bool cancelled() const { return __atomic_load_n(&stopped, __ATOMIC_ACQUIRE); }
  void lockFd() {
    while (__atomic_test_and_set(&changingFd, __ATOMIC_ACQUIRE)) asm volatile("yield");
  }
  void unlockFd() { __atomic_clear(&changingFd, __ATOMIC_RELEASE); }
  void stop() {
    __atomic_store_n(&stopped, true, __ATOMIC_RELEASE);
    lockFd();
    if (fd >= 0) api.shutdown(fd, 2);  // SHUT_RDWR, wake a blocked transfer
    unlockFd();
  }
  void close() {
    lockFd();
    int old = fd;
    fd = -1;
    unlockFd();
    if (old >= 0) api.close(old);
  }
  bool reconnect() {
    int next = api.connect(codec);
    if (next < 0) return false;
    lockFd();
    bool accept = !cancelled();
    if (accept) fd = next;
    unlockFd();
    if (!accept) api.close(next);
    return accept;
  }

  // AV1 and VP9 use the sample description record, not NAL parameter
  // sets. An elementary stream may carry its configuration in-band.
  bool sendRecord() {
    auto extension = symbol<Ref (*)(Ref, Ref)>("CMFormatDescriptionGetExtension");
    auto atoms = symbol<Ref*>("kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms");
    auto string = symbol<Ref (*)(Ref, const char*, uint32_t)>("CFStringCreateWithCString");
    auto value = symbol<Ref (*)(Ref, Ref)>("CFDictionaryGetValue");
    auto length = symbol<Size (*)(Ref)>("CFDataGetLength");
    auto data = symbol<const uint8_t* (*)(Ref)>("CFDataGetBytePtr");
    auto type = symbol<Size (*)(Ref)>("CFGetTypeID");
    auto dictType = symbol<Size (*)()>("CFDictionaryGetTypeID");
    auto dataType = symbol<Size (*)()>("CFDataGetTypeID");
    if (!extension || !atoms || !*atoms || !string || !value || !length || !data || !type || !dictType || !dataType)
      return false;
    Ref dict = extension(format, *atoms);
    if (!dict) return put(0);
    if (type(dict) != dictType()) return false;
    Ref key = string(nullptr, codec == kVp9 ? "vpcC" : "av1C", 0x08000100u);
    if (!key) return false;
    Ref record = value(dict, key);
    api.CFRelease(key);
    if (!record) return put(0);
    if (type(record) != dataType()) return false;
    Size n = length(record);
    return n <= 65535 && put(n) && (!n || (data(record) && writeAll(data(record), n)));
  }

  bool sendParameters() {
    bool hevc = codec == kHevc;
    const Size sets = hevc ? 3 : 2;  // VPS (HEVC only), SPS, PPS
    const uint8_t* params[3]{};
    Size sizes[3]{}, count = 1;
    for (Size i = 0; i < count; i++) {
      const uint8_t* data = nullptr;
      Size size = 0;
      int length = 0;
      if (api.getParameterSet(format, i, &data, &size, &count, &length) || length != 4 || count < sets ||
          count > (hevc ? 16 : 2) || size < 2 || size > 65535 || !data)
        return false;
      Size slot = i;
      if (hevc) {
        // hvcC may include prefix/suffix SEI alongside the decoder parameter sets.
        unsigned type = (data[0] >> 1) & 63;
        if (type == 39 || type == 40) continue;
        if (type < 32 || type > 34) return false;
        slot = type - 32;
      }
      if (params[slot]) return false;
      params[slot] = data;
      sizes[slot] = size;
    }
    for (Size i = 0; i < sets; i++)
      if (!params[i] || !put(sizes[i]) || !writeAll(params[i], sizes[i])) return false;
    return true;
  }

  bool configure() {
    auto dim = api.CMVideoFormatDescriptionGetDimensions(format);
    if (dim.width <= 0 || dim.height <= 0 || dim.width > 4096 || dim.height > 4096 ||
        dim.width * dim.height > 4096 * 2304 || ((dim.width | dim.height) & 1))
      return false;
    unsigned oldWidth = width, oldHeight = height;
    width = dim.width;
    height = dim.height;
    bool aerial = codec == kHevc && active.aerial;
    unsigned magic = aerial ? 0x49485632 : codec == kHevc ? 0x49485631 : codec == kVp9 ? 0x49565039
                     : codec == kAv1 ? 0x49414f31 : 0x49415631;
    surfaces = active.direct && api.CVPixelBufferGetIOSurface && api.IOSurfaceGetID && api.ioctl;
    if (surfaces) magic |= 0x80000000u;
    if (!put(magic) || !put(width) || !put(height)) return false;
    if (aerial && (!put(active.panel_width) || !put(active.panel_height))) return false;
    if (!(packet_codec(codec) ? sendRecord() : sendParameters())) return false;
    uint32_t status;
    if (!get(status) || (status != 0 && !(codec != kAvc && status == 10))) return false;
    if (aerial) {
      uint32_t limit, w, h;
      if (status != 0 || !get(limit) || !limit || limit > 7 || (temporalLimit && temporalLimit != limit) ||
          !get(w) || !get(h) || !w || !h || ((w | h) & 1) || w > width || h > height ||
          w * height != h * width || (oldWidth && (w != oldWidth || h != oldHeight)))
        return false;
      temporalLimit = limit;
      width = w;
      height = h;
    }
    // 重建会话时不能改变既有像素池的位深。P010 与 x420 的有效位均在高 10 位。
    unsigned next = status == 10 ? kX420 : k420v;
    if (pixelFormat && pixelFormat != next) return false;
    pixelFormat = next;
    rowBytes = width * (pixelFormat == kX420 ? 2 : 1);
    if (!scratch) scratch = static_cast<uint8_t*>(api.malloc(rowBytes * kChunkRows));
    return scratch != nullptr;
  }

  int attributes() {
    Ref keys[] = {*api.kCVPixelBufferWidthKey, *api.kCVPixelBufferHeightKey,
                  *api.kCVPixelBufferPixelFormatTypeKey, *api.kCVPixelBufferIOSurfacePropertiesKey};
    Ref values[] = {api.CFNumberCreate(nullptr, 3, &width), api.CFNumberCreate(nullptr, 3, &height),
                    api.CFNumberCreate(nullptr, 3, &pixelFormat),
                    // 相册取首帧时，CoreVideo 会向副本追加 IOSurface 属性，需保留键和值。
                    api.CFDictionaryCreate(nullptr, nullptr, nullptr, 0, api.kCFTypeDictionaryKeyCallBacks,
                                           api.kCFTypeDictionaryValueCallBacks)};
    Ref attrs = nullptr;
    if (values[0] && values[1] && values[2] && values[3])
      attrs = api.CFDictionaryCreate(nullptr, keys, values, 4, api.kCFTypeDictionaryKeyCallBacks,
                                     api.kCFTypeDictionaryValueCallBacks);
    for (auto v : values)
      if (v) api.CFRelease(v);
    if (!attrs) return kFailed;
    int rc = api.VTDecoderSessionSetPixelBufferAttributes(session, attrs);
    api.CFRelease(attrs);
    return rc;
  }

  // A single UHD P010 frame occupies nearly 24 MiB. Read tightly packed
  // planes straight into the locked pool buffer. For padded or discarded
  // pictures, a small batch of rows is enough.
  bool readRows(uint8_t* dst, Size stride, Size rows) {
    if (dst && stride == rowBytes) return readAll(dst, rows * rowBytes);
    while (rows) {
      Size n = rows < kChunkRows ? rows : kChunkRows;
      if (!readAll(scratch, n * rowBytes)) return false;
      if (dst) {
        for (Size i = 0; i < n; i++) __builtin_memcpy(dst + i * stride, scratch + i * rowBytes, rowBytes);
        dst += n * stride;
      }
      rows -= n;
    }
    return true;
  }

  int readImage(Ref buffer) {
    if (api.CVPixelBufferGetPixelFormatType(buffer) != pixelFormat ||
        api.CVPixelBufferGetPlaneCount(buffer) != 2 || api.CVPixelBufferLockBaseAddress(buffer, 0))
      return kFailed;
    int rc = 0;
    if (surfaces) {
      Ref surface = api.CVPixelBufferGetIOSurface(buffer);
      int transfer = -1;
      auto y = reinterpret_cast<uint64_t>(api.CVPixelBufferGetBaseAddressOfPlane(buffer, 0));
      auto uv = reinterpret_cast<uint64_t>(api.CVPixelBufferGetBaseAddressOfPlane(buffer, 1));
      if (surface && y && uv && api.CVPixelBufferGetBytesPerRowOfPlane(buffer, 0) == rowBytes &&
          api.CVPixelBufferGetBytesPerRowOfPlane(buffer, 1) == rowBytes &&
          api.CVPixelBufferGetHeightOfPlane(buffer, 0) >= height &&
          api.CVPixelBufferGetHeightOfPlane(buffer, 1) >= height / 2) {
        VideoSurface range{y, uv, api.IOSurfaceGetID(surface), rowBytes * height};
        transfer = api.ioctl(fd, kVideoSurface, &range, nullptr, nullptr, nullptr, nullptr, nullptr, &range);
      }
      if (transfer >= 0) {
        // The ioctl owns the entire transfer, including cancellation. Only
        // a failure before sending the mode byte can use the socket fallback.
        if (transfer != 0 || cancelled()) rc = kFailed;
        if (api.CVPixelBufferUnlockBaseAddress(buffer, 0)) rc = kFailed;
        return rc;
      }
      uint8_t fallback = 0;
      if (!writeAll(&fallback, 1)) rc = kFailed;
    }
    // 管道使用紧凑 NV12 或 P010，两平面按客体返回的行距分别写入。
    for (int p = 0; !rc && p < 2; p++) {
      auto dst = api.CVPixelBufferGetBaseAddressOfPlane(buffer, p);
      Size stride = api.CVPixelBufferGetBytesPerRowOfPlane(buffer, p);
      Size rows = p ? height / 2 : height;
      if (!dst || stride < rowBytes || api.CVPixelBufferGetHeightOfPlane(buffer, p) < rows ||
          !readRows(dst, stride, rows)) {
        rc = kFailed;
        break;
      }
    }
    if (api.CVPixelBufferUnlockBaseAddress(buffer, 0)) rc = kFailed;
    return rc;
  }

  int emit(Pending p) {
    Ref buffer = nullptr;
    int rc = 0;
    if (!p.frame || (p.flags & kDoNotOutput)) {
      if (surfaces) {
        uint8_t discard = 2;
        if (!writeAll(&discard, 1)) rc = kFailed;
      } else if (!readRows(nullptr, 0, height * 3 / 2)) rc = kFailed;
      if (!p.frame) return rc;  // reference frame replayed after a preview drain
    } else {
      Ref pool = api.VTDecoderSessionGetPixelBufferPool(session);
      if (!pool || api.CVPixelBufferPoolCreatePixelBuffer(nullptr, pool, &buffer) || !buffer)
        rc = kFailed;
      else
        rc = readImage(buffer);
    }
    int sent = api.VTDecoderSessionEmitDecodedFrame(session, p.frame, rc, buffer && !rc ? 0u : kDropped,
                                                    rc ? nullptr : buffer);
    if (buffer) api.CFRelease(buffer);
    return rc ? rc : sent;
  }

  int receive() {
    uint32_t tag;
    while (get(tag)) {
      if (!tag) return 0;
      Pending p = pending[tag % kCapacity];
      if (p.tag != tag) return kFailed;
      pending[tag % kCapacity] = {};
      ++delivered;
      if (int rc = emit(p)) return rc;
    }
    return kFailed;
  }

  // The reply stream has no resynchronization marker. Complete previously
  // accepted tokens once and never reuse this session after a partial transfer.
  int fail(int rc, unsigned current = 0) {
    stop();
    for (auto& slot : pending) {
      Pending p = slot;
      slot = {};
      if (p.frame && p.tag != current)
        api.VTDecoderSessionEmitDecodedFrame(session, p.frame, rc, kDropped, nullptr);
    }
    return rc;
  }

  int submit(Ref frame, unsigned flags, const uint8_t* data, Size n, unsigned* info) {
    unsigned tag = ++submitted;
    Pending& p = pending[tag % kCapacity];
    if (p.tag || !tag) return fail(kFailed);
    p = {frame, tag, flags};
    if (!put(n) || !put(tag) || !writeAll(data, n)) return fail(kFailed, tag);
    if (int rc = receive()) {
      bool emitted = p.tag != tag;
      fail(rc, tag);
      return emitted ? 0 : rc;
    }
    if (info && p.tag == tag) *info = kAsynchronous;
    return 0;
  }
};

// VideoToolbox owns the object and the frame tokens. A token must follow its
// input sample even when MediaCodec returns images in presentation order.
Video* video(Ref obj) {
  auto storage = symbol<Video* (*)(Ref)>("CMBaseObjectGetDerivedStorage");
  return storage(obj);
}

// The tables of a decoder that iOS made: what Table, Base and Decoder below declare. A pointer in
// them can carry a signature, which is above the bits of an address.
template <class F>
F slot(Ref table, Size index) {
  uint64_t entry = static_cast<const uint64_t*>(table)[index] & ((1ull << 47) - 1);
  return reinterpret_cast<F>(entry);
}
Ref class_table(Ref decoder, Size index) {
  auto get = symbol<Ref (*)(Ref)>("CMBaseObjectGetVTable");
  Ref all = get ? get(decoder) : nullptr;
  return all ? slot<Ref>(all, index) : nullptr;
}
constexpr Size kBaseTable = 1, kDecoderTable = 2, kInvalidate = 3, kCopy = 6, kSet = 7, kStart = 1, kDecode = 2,
               kSupported = 3, kFinish = 7;

Ref inner_of(const Video& v) { return __atomic_load_n(&v.inner, __ATOMIC_ACQUIRE); }
void invalidate_inner(const Video& v, Ref inner) {
  Ref base = class_table(inner, kBaseTable);
  if (auto call = base ? slot<int (*)(Ref)>(base, kInvalidate) : nullptr) call(inner);
}

// What the owner said before iOS's decoder took over. Called once it is published, so a set_property
// at the same time finds it there or is seen here.
void tell_real_time(const Video& v, Ref inner);

// iOS's own decoder goes on with the session, behind the same object. Our decoder is registered as
// hardware, which is what a player asks iOS about: one that wants hardware has no second decoder to
// be given, so a refusal by the phone would leave it without a picture (bilibili asked again once a
// second). Only before a picture that depends on no other.
bool take_over(Video& v) {
  if (v.ended() || inner_of(v)) return false;
  auto factory = reinterpret_cast<Factory>(v.codec == kHevc ? active.hevc_factory
                                           : v.codec == kAvc ? active.factory : 0);
  Ref inner = nullptr;
  if (!factory || factory(v.type, v.allocator, &inner) || !inner) {
    log_choice(v.codec, ": iOS made no decoder of its own to go on with");
    return false;
  }
  Ref own = class_table(inner, kDecoderTable);
  auto begin = own ? slot<int (*)(Ref, Ref, Ref)>(own, kStart) : nullptr;
  int rc = begin ? begin(inner, v.session, v.format) : kUnsupported;
  if (rc) {
    log_choice(v.codec, ": iOS's own decoder refused the stream too, error -", rc < 0 ? -rc : rc);
    invalidate_inner(v, inner);
    v.api.CFRelease(inner);
    return false;
  }
  v.close();  // the phone's decoder is free for another video
  // The call this runs in is counted, so an end that comes meanwhile is left to leave().
  __atomic_store_n(&v.inner, inner, __ATOMIC_SEQ_CST);
  if (v.ended()) return false;
  tell_real_time(v, inner);
  log_choice(v.codec, ": goes on in iOS's own decoder");
  return true;
}

// A call of the session under way. iOS's decoder is ended once, by the last of them to leave or by
// invalidate() where there is none. Nobody waits and no lock is held, for a decoder can complete a
// frame, and its owner end the session, inside such a call.
struct Call {
  Video& v;
  const bool in;
  explicit Call(Video& video) : v(video), in(enter(video)) {}
  ~Call() {
    if (in && __atomic_sub_fetch(&v.calls, 1, __ATOMIC_ACQ_REL) == Video::kEnded) end(v);
  }
  static bool enter(Video& v) {
    unsigned now = __atomic_load_n(&v.calls, __ATOMIC_ACQUIRE);
    do
      if (now & Video::kEnded) return false;
    while (!__atomic_compare_exchange_n(&v.calls, &now, now + 1, true, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE));
    return true;
  }
  static void end(Video& v) {
    if (Ref inner = inner_of(v)) invalidate_inner(v, inner);
  }
};

int invalidate(Ref obj) {
  Video& v = *video(obj);
  const unsigned before = __atomic_fetch_or(&v.calls, Video::kEnded, __ATOMIC_ACQ_REL);
  v.stop();
  if (!before) Call::end(v);
  return 0;
}
void finalize(Ref obj) {
  Video& v = *video(obj);
  // VTIsHardwareDecodeSupported makes a decoder to answer and lets it go: not a video that hangs.
  if (!v.format) log_choice(v.codec, ": was only asked whether it is there, no stream came");
  if (Ref inner = inner_of(v)) v.api.CFRelease(inner);
  v.close();
  v.api.free(v.scratch);
  v.api.free(v.bytes);
  v.api.free(v.prime);
  if (v.format) v.api.CFRelease(v.format);
}

int start(Ref obj, Ref session, Ref format) {
  Video& v = *video(obj);
  Call call(v);
  if (!call.in || v.cancelled() || v.format) return kUnsupported;
  v.session = session;
  v.format = v.api.CFRetain(format);
  int rc = v.configure() ? v.attributes() : kUnsupported;
  log_choice(v.codec, rc ? ": the phone's decoder cannot take this stream, width" : ": the phone's decoder has started, width",
             static_cast<int>(v.width), static_cast<int>(v.height));
  if (!rc) return 0;
  v.fail(rc);
  return take_over(v) ? 0 : rc;
}

enum class Picture { Other, Idr, Cra, Rasl };

// Only the four-byte lengths advertised in the format description are accepted.
bool annexB(uint8_t* bytes, Size n, bool hevc, Picture& picture, unsigned& temporal) {
  bool seenVcl = false;
  for (Size pos = 0; pos < n;) {
    if (n - pos < 4) return false;
    uint32_t size;
    __builtin_memcpy(&size, bytes + pos, 4);
    size = __builtin_bswap32(size);
    if (!size || size > n - pos - 4) return false;
    if (hevc) {
      if (size < 2 || (bytes[pos + 4] & 0x80) || !(bytes[pos + 5] & 7)) return false;
      unsigned type = (bytes[pos + 4] >> 1) & 63;
      // AUD and SEI can precede the first slice. Classify the picture once.
      if (type < 32 && !seenVcl) {
        seenVcl = true;
        temporal = bytes[pos + 5] & 7;  // nuh_temporal_id_plus1
        if (type == 19 || type == 20) picture = Picture::Idr;
        if (type == 21) picture = Picture::Cra;
        if (type == 8 || type == 9) picture = Picture::Rasl;
      }
    } else if ((bytes[pos + 4] & 31) == 5) {
      picture = Picture::Idr;
    }
    uint32_t prefix = 0x01000000;
    __builtin_memcpy(bytes + pos, &prefix, 4);
    pos += 4 + size;
  }
  return true;
}

// CoreMedia's per-sample NotSync flag defaults to false. Consult it only
// at a packet-stream boundary, not on every frame. If a player supplies
// no attachments after draining a one-frame preview, keep replaying its
// saved reference so that an unmarked inter frame can follow it.
bool packetSync(Ref sample, bool havePreview) {
  auto attachments = symbol<Ref (*)(Ref, uint8_t)>("CMSampleBufferGetSampleAttachmentsArray");
  if (!attachments) return false;
  Ref array = attachments(sample, false);
  if (!array) return !havePreview;
  auto count = symbol<long (*)(Ref)>("CFArrayGetCount");
  auto item = symbol<Ref (*)(Ref, long)>("CFArrayGetValueAtIndex");
  auto get = symbol<Ref (*)(Ref, Ref)>("CFDictionaryGetValue");
  auto cfFalse = symbol<Ref*>("kCFBooleanFalse");
  if (!count || !item || !get || !cfFalse || !*cfFalse || count(array) != 1) return false;
  Ref dict = item(array, 0);
  if (!dict) return false;
  for (auto name : {"kCMSampleAttachmentKey_NotSync", "kCMSampleAttachmentKey_PartialSync",
                    "kCMSampleAttachmentKey_DependsOnOthers"}) {
    auto key = symbol<Ref*>(name);
    if (!key || !*key) return false;
    Ref value = get(dict, *key);
    if (value && value != *cfFalse) return false;
  }
  return true;
}

// `access`: whether the sample depends on no other, so that another decoder can begin with it.
int decode_on_phone(Video& v, Ref frame, Ref sample, unsigned flags, unsigned* info, bool& access) {
  Ref block = v.api.CMSampleBufferGetDataBuffer(sample);
  if (!block) return kBadData;
  Size n = v.api.CMBlockBufferGetDataLength(block);
  if (!n || n > kMaxBytes) return kBadData;
  if (n > v.capacity) {
    auto data = static_cast<uint8_t*>(v.api.malloc(n));
    if (!data) return kFailed;
    v.api.free(v.bytes);
    v.bytes = data;
    v.capacity = n;
  }
  Picture picture = Picture::Other;
  unsigned temporal = 0;
  if (v.api.CMBlockBufferCopyDataBytes(block, 0, n, v.bytes) ||
      (!packet_codec(v.codec) && !annexB(v.bytes, n, v.codec == kHevc, picture, temporal)))
    return kBadData;
  if (v.temporalLimit && temporal > v.temporalLimit)
    return v.api.VTDecoderSessionEmitDecodedFrame(v.session, frame, 0, kDropped, nullptr);

  // AVPlayer drains the initial preview before continuing the same session.
  // Re-prime the new codec without emitting the preview twice.
  access = picture == Picture::Idr || picture == Picture::Cra;
  if (v.cancelled()) return kFailed;  // the link broke off earlier
  if (packet_codec(v.codec) && (!v.submitted || v.fd < 0)) access = packetSync(sample, v.prime != nullptr);
  if (v.fd < 0) {
    if (!access && !v.prime) return v.fail(kFailed);
    if (!v.reconnect() || !v.configure()) return v.fail(kFailed);
    v.submitted = v.delivered = 0;
    if (!access) {
      v.skipRasl = v.primeIsCra;
      if (v.submit(nullptr, 0, v.prime, v.primingBytes, nullptr)) return kFailed;
    }
  }
  // 从 CRA 随机接入时，前导 RASL 可能依赖跳转前的参考帧。只在新链上跳过，
  // 顺播通过同一个 CRA 时仍须输出这些帧。跳过的帧不占用 Android 的待回传标签。
  if (access) v.skipRasl = picture == Picture::Cra && v.submitted == 0;
  if (v.skipRasl && picture == Picture::Rasl)
    return v.api.VTDecoderSessionEmitDecodedFrame(v.session, frame, 0, kDropped, nullptr);
  v.api.free(v.prime);
  v.prime = nullptr;
  if (access) {
    v.primeIsCra = picture == Picture::Cra;
    v.prime = static_cast<uint8_t*>(v.api.malloc(n));
    if (!v.prime) return v.fail(kFailed);
    __builtin_memcpy(v.prime, v.bytes, n);
    v.primingBytes = n;
  }
  return v.submit(frame, flags, v.bytes, n, info);
}

int decode_inner(Video& v, Ref inner, Ref frame, Ref sample, unsigned flags, unsigned* info) {
  Ref own = class_table(inner, kDecoderTable);
  auto call = own ? slot<int (*)(Ref, Ref, Ref, unsigned, unsigned*)>(own, kDecode) : nullptr;
  const int rc = call ? call(inner, frame, sample, flags, info) : kFailed;
  // Its start alone does not say that it decodes.
  if (rc && !v.innerFailed) {
    v.innerFailed = true;
    log_choice(v.codec, ": iOS's own decoder failed after pictures, error -", static_cast<int>(v.innerTook), rc < 0 ? -rc : rc);
  } else if (!rc && (++v.innerTook == 1 || v.innerTook == 60)) {
    log_choice(v.codec, ": pictures that iOS's own decoder took", static_cast<int>(v.innerTook));
  }
  return rc;
}

int decode(Ref obj, Ref frame, Ref sample, unsigned flags, unsigned* info) {
  Video& v = *video(obj);
  if (info) *info = 0;
  Call call(v);
  if (!call.in || !v.format) return kFailed;
  if (Ref inner = inner_of(v)) return decode_inner(v, inner, frame, sample, flags, info);
  bool access = false, before = v.cancelled();
  int rc = decode_on_phone(v, frame, sample, flags, info, access);
  if (!v.cancelled()) return rc;
  if (!before && !v.ended()) {
    broken_off.fetch_add(1, std::memory_order_relaxed);
    log_choice(v.codec, ": the phone's decoder broke off, pictures asked for and got",
               static_cast<int>(v.submitted), static_cast<int>(v.delivered));
  }
  if (!rc) return 0;  // broken off after this very picture
  // The frame of a sample that failed is still VideoToolbox's to complete, by the error or by the
  // decoder that takes it now.
  if (!access || !take_over(v)) return rc;
  if (info) *info = 0;
  return decode_inner(v, inner_of(v), frame, sample, flags, info);
}

int finish(Ref obj) {
  Video& v = *video(obj);
  Call call(v);
  if (!call.in) return kFailed;
  if (Ref inner = inner_of(v)) {
    Ref own = class_table(inner, kDecoderTable);
    auto drain = own ? slot<int (*)(Ref)>(own, kFinish) : nullptr;
    return drain ? drain(inner) : 0;
  }
  // A drain with no delayed frames must preserve the active reference chain.
  if (v.cancelled()) return kFailed;
  if (v.fd < 0 || v.delivered == v.submitted) return 0;
  int rc = v.put(0) ? v.receive() : kFailed;
  v.close();
  if (rc || v.submitted != v.delivered) return v.fail(rc ? rc : kFailed);
  return 0;
}

// The properties of a session. VideoToolbox answers for some itself and asks the decoder for the
// others, and only for those in the dictionary of supported ones. Whether the session is decoded by
// hardware is one of them (VideoToolbox/VTDecompressionProperties.h): without an answer a player
// that wants hardware takes this decoder for one in software, though iOS was told at its
// registration that it is not.
constexpr int kNoProperty = -12900;  // kVTPropertyNotSupportedErr
Ref constant(const char* name) {
  Ref* at = symbol<Ref*>(name);
  return at ? *at : nullptr;
}
bool is_key(Ref key, const char* name) {
  auto equal = symbol<uint8_t (*)(Ref, Ref)>("CFEqual");
  Ref other = constant(name);
  return key && other && equal && equal(key, other);
}
constexpr const char* kUsingHardware = "kVTDecompressionPropertyKey_UsingHardwareAcceleratedVideoDecoder";
constexpr const char* kRealTime = "kVTDecompressionPropertyKey_RealTime";

int supported(Ref obj, Ref* out) {
  Video& v = *video(obj);
  if (!out) return kFailed;
  *out = nullptr;
  Call call(v);
  if (!call.in) return kFailed;
  static std::atomic<bool> told{false};
  auto copy = symbol<Ref (*)(Ref, long, Ref)>("CFDictionaryCreateMutableCopy");
  auto put = symbol<void (*)(Ref, Ref, Ref)>("CFDictionarySetValue");
  Ref status = constant("kVTPropertyReadWriteStatusKey");
  if (!copy || !put || !status) {
    if (!told.exchange(true, std::memory_order_relaxed)) log_choice(v.codec, ": no table of properties can be made");
    return kFailed;
  }
  Ref theirs = nullptr;
  if (Ref inner = inner_of(v)) {
    Ref own = class_table(inner, kDecoderTable);
    auto ask = own ? slot<int (*)(Ref, Ref*)>(own, kSupported) : nullptr;
    if (ask && ask(inner, &theirs)) theirs = nullptr;
  }
  if (!theirs)
    theirs = v.api.CFDictionaryCreate(nullptr, nullptr, nullptr, 0, v.api.kCFTypeDictionaryKeyCallBacks,
                                      v.api.kCFTypeDictionaryValueCallBacks);
  Ref all = theirs ? copy(nullptr, 0, theirs) : nullptr;
  if (theirs) v.api.CFRelease(theirs);
  if (!all) return kFailed;
  const char* const ours[][2] = {{kUsingHardware, "kVTPropertyReadWriteStatus_ReadOnly"},
                                 {kRealTime, "kVTPropertyReadWriteStatus_ReadWrite"}};
  int made = 0;
  for (auto& one : ours) {
    Ref key = constant(one[0]), access = constant(one[1]);
    if (!key || !access) continue;
    Ref about = v.api.CFDictionaryCreate(nullptr, &status, &access, 1, v.api.kCFTypeDictionaryKeyCallBacks,
                                         v.api.kCFTypeDictionaryValueCallBacks);
    if (!about) continue;
    put(all, key, about);
    v.api.CFRelease(about);
    ++made;
  }
  if (!told.exchange(true, std::memory_order_relaxed)) log_choice(v.codec, ": its table of properties has, of 2,", made);
  *out = all;
  return 0;
}

void tell_real_time(const Video& v, Ref inner) {
  Ref own = class_table(inner, kBaseTable);
  auto tell = own ? slot<int (*)(Ref, Ref, Ref)>(own, kSet) : nullptr;
  Ref key = constant(kRealTime);
  if (!tell || !key) return;
  for (uint8_t told = Video::kUnsaid;;) {
    const uint8_t said = __atomic_load_n(&v.realTime, __ATOMIC_SEQ_CST);
    if (said == told) return;
    if (Ref value = constant(said == Video::kNotRealTime ? "kCFBooleanFalse" : "kCFBooleanTrue")) tell(inner, key, value);
    told = said;
  }
}

// Whether iOS's own decoder has gone on or not, hardware decodes it: for a test only, with
// video.on. Whether a player that is told the truth then gives up is not known yet.
int copy_property(Ref obj, Ref key, Ref allocator, Ref* out) {
  Video& v = *video(obj);
  if (!out) return kFailed;
  *out = nullptr;
  Call call(v);
  if (!call.in) return kFailed;
  Ref inner = inner_of(v);
  const bool hardware = is_key(key, kUsingHardware);
  if (hardware || is_key(key, kRealTime)) {
    const bool yes = hardware || __atomic_load_n(&v.realTime, __ATOMIC_SEQ_CST) != Video::kNotRealTime;
    Ref value = constant(yes ? "kCFBooleanTrue" : "kCFBooleanFalse");
    if (!value) return kFailed;
    *out = v.api.CFRetain(value);
    // Once a session, with its size: that tells the video of a player from its probes.
    if (hardware && !__atomic_exchange_n(&v.asked, true, __ATOMIC_RELAXED))
      log_choice(v.codec, inner ? ": in iOS's own decoder, asked whether hardware decodes it, told yes; width, height, pictures"
                                : ": in the phone's decoder, asked whether hardware decodes it, told yes; width, height, pictures",
                 static_cast<int>(v.width), static_cast<int>(v.height),
                 static_cast<int>(inner ? v.innerTook : v.submitted));
    return 0;
  }
  Ref own = inner ? class_table(inner, kBaseTable) : nullptr;
  auto ask = own ? slot<int (*)(Ref, Ref, Ref, Ref*)>(own, kCopy) : nullptr;
  return ask ? ask(inner, key, allocator, out) : kNoProperty;
}

int set_property(Ref obj, Ref key, Ref value) {
  Video& v = *video(obj);
  Call call(v);
  if (!call.in) return kFailed;
  if (is_key(key, kUsingHardware)) return -12901;  // kVTPropertyReadOnlyErr
  const bool real_time = is_key(key, kRealTime);
  if (real_time)
    __atomic_store_n(&v.realTime, value && value == constant("kCFBooleanFalse") ? Video::kNotRealTime : Video::kRealTime,
                     __ATOMIC_SEQ_CST);
  Ref inner = __atomic_load_n(&v.inner, __ATOMIC_SEQ_CST);
  Ref own = inner ? class_table(inner, kBaseTable) : nullptr;
  auto tell = own ? slot<int (*)(Ref, Ref, Ref)>(own, kSet) : nullptr;
  const int rc = tell ? tell(inner, key, value) : kNoProperty;
  // A hint: a decoder that does not know it is no failure. One that failed at it is.
  return real_time && rc == kNoProperty ? 0 : rc;
}

struct Base {
  Size version, size;
  Ref equal;
  int (*invalidate)(Ref);
  void (*finalize)(Ref);
  Ref description;
  decltype(&copy_property) copy;
  decltype(&set_property) set;
  Ref barrier, protocols;
};
struct Decoder {
  Size version;
  decltype(&start) startSession;
  decltype(&decode) decodeFrame;
  decltype(&supported) supportedProperties;
  Ref properties, serializable, accepts;
  decltype(&finish) finishDelayedFrames;
  Ref reserved[3];
};
struct Table {
  Ref reserved;
  const Base* base;
  const Decoder* video;
};
constexpr Base base = {1,       sizeof(Video), nullptr, invalidate, finalize,
                       nullptr, copy_property, set_property, nullptr, nullptr};
constexpr Decoder decoder = {3, start, decode, supported, nullptr, nullptr, nullptr, finish, {}};
constexpr Table table = {nullptr, &base, &decoder};
}  // namespace

static int create_decoder(unsigned type, Ref allocator, Ref* out, unsigned codec) {
  auto original = reinterpret_cast<Factory>(codec == kHevc ? active.hevc_factory : active.factory);
  auto fallback = [&]() -> int { return original ? original(type, allocator, out) : kUnsupported; };
  Api api{};
  if (!api.load(codec)) {
    log_choice(codec, ": an interface is missing, left to iOS");
    return fallback();
  }
  // A phone whose decoder broke off again and again is not asked for the rest of this process.
  if (broken_off.load(std::memory_order_relaxed) >= kMostBreaks) {
    log_choice(codec, ": the phone's decoder broke off too often, left to iOS");
    return fallback();
  }
  int fd = api.connect(codec);
  if (fd < 0) {
    int* err = api.error ? api.error() : nullptr;
    log_choice(codec, !err ? ": the phone's decoder declined, no error to read, left to iOS"
                      : *err == 13 ? ": not allowed to open the phone's decoder (EACCES), left to iOS"
                      : *err == 16 ? ": too many videos, or no answer in time (EBUSY), left to iOS"
                      : *err == 61 ? ": nobody listens (ECONNREFUSED), left to iOS"
                      : *err == 2  ? ": no socket of the phone's decoder (ENOENT), left to iOS"
                                   : ": the phone's decoder declined, left to iOS, error",
               !err || *err == 13 || *err == 16 || *err == 61 || *err == 2 ? -1 : *err);
    return fallback();
  }
  int rc = api.CMDerivedObjectCreate(allocator, &table, api.VTVideoDecoderGetClassID(), out);
  if (rc) {
    api.close(fd);
    log_choice(codec, ": no object for the phone's decoder, left to iOS");
    return fallback();
  }
  Video* v = api.CMBaseObjectGetDerivedStorage(*out);
  *v = {};
  v->api = api;
  v->codec = codec;
  v->type = type;
  v->allocator = allocator;
  v->fd = fd;
  log_choice(codec, ": connected to the phone's decoder");
  return 0;
}

int create(unsigned type, Ref allocator, Ref* out) { return create_decoder(type, allocator, out, kAvc); }
int create_hevc(unsigned type, Ref allocator, Ref* out) { return create_decoder(type, allocator, out, kHevc); }
static int create_vp9(unsigned type, Ref allocator, Ref* out) { return create_decoder(type, allocator, out, kVp9); }
static int create_av1(unsigned type, Ref allocator, Ref* out) { return create_decoder(type, allocator, out, kAv1); }

namespace {
bool register_rated_decoder(unsigned codec, Factory factory) {
  auto cfStr = symbol<Ref (*)(Ref, const char*, uint32_t)>("CFStringCreateWithCString");
  auto cfNum = symbol<Ref (*)(Ref, long, const void*)>("CFNumberCreate");
  auto cfDict = symbol<Ref (*)(Ref, Ref*, Ref*, long, Ref, Ref)>("CFDictionaryCreate");
  auto cfRel = symbol<void (*)(Ref)>("CFRelease");
  auto keyCb = symbol<Ref>("kCFTypeDictionaryKeyCallBacks");
  auto valCb = symbol<Ref>("kCFTypeDictionaryValueCallBacks");
  auto cfTrue = symbol<Ref*>("kCFBooleanTrue");
  if (!cfStr || !cfNum || !cfDict || !cfRel || !keyCb || !valCb || !cfTrue || !*cfTrue) return false;

  constexpr uint32_t kUtf8 = 0x08000100u;
  int32_t rating = 500;  // above AppleH264SW (200), VCPHEVC (default), and AppleVideoDecoder (400)
  Ref kRating = cfStr(nullptr, "VTRating", kUtf8);
  Ref kHw = cfStr(nullptr, "VTIsHardwareAccelerated", kUtf8);
  Ref kSandbox = cfStr(nullptr, "VTAllowSandboxedDecode", kUtf8);
  Ref vRating = cfNum(nullptr, 3 /*kCFNumberSInt32Type*/, &rating);
  Ref info = nullptr;
  if (kRating && kHw && kSandbox && vRating) {
    Ref keys[] = {kRating, kHw, kSandbox};
    Ref vals[] = {vRating, *cfTrue, *cfTrue};
    info = cfDict(nullptr, keys, vals, 3, keyCb, valCb);
  }
  if (kRating) cfRel(kRating);
  if (kHw) cfRel(kHw);
  if (kSandbox) cfRel(kSandbox);
  if (vRating) cfRel(vRating);
  if (!info) return false;

  auto reg = reinterpret_cast<int (*)(unsigned, Ref, Factory)>(active.registration);
  const bool ok = reg(codec, info, factory) == 0;
  cfRel(info);
  return ok;
}

void register_mac_decoders() {
  // macOS otherwise filters out VP9 before consulting our decoder factory.
  if (active.mac_codecs & kVp9) {
    auto enable = symbol<void (*)(unsigned)>("VTRegisterSupplementalVideoDecoderIfAvailable");
    if (enable) enable(0x76703039u /*vp09*/);
  }
  if ((active.mac_codecs & kAvc) && register_rated_decoder(0x61766331u /*avc1*/, create)) {
    registered.fetch_or(kAvc, std::memory_order_release);
    static constexpr char msg[] = "ikernel: registered Android AVC decoder for macOS\n";
    log_line(msg, sizeof(msg) - 1);
  }
  if ((active.mac_codecs & kHevc) && register_rated_decoder(0x68766331u /*hvc1*/, create_hevc)) {
    registered.fetch_or(kHevc, std::memory_order_release);
    static constexpr char msg[] = "ikernel: registered Android HEVC decoder for macOS\n";
    log_line(msg, sizeof(msg) - 1);
  }
  if ((active.mac_codecs & kVp9) && register_rated_decoder(0x76703039u /*vp09*/, create_vp9)) {
    registered.fetch_or(kVp9, std::memory_order_release);
    static constexpr char msg[] = "ikernel: registered Android VP9 decoder for macOS\n";
    log_line(msg, sizeof(msg) - 1);
  }
  if ((active.mac_codecs & kAv1) && register_rated_decoder(0x61763031u /*av01*/, create_av1)) {
    registered.fetch_or(kAv1, std::memory_order_release);
    static constexpr char msg[] = "ikernel: registered Android AV1 decoder for macOS\n";
    log_line(msg, sizeof(msg) - 1);
  }
}
}  // namespace

int register_ios_avc(unsigned type, Ref info, void* original_factory) {
  auto reg = reinterpret_cast<int (*)(unsigned, Ref, Factory)>(active.registration);
  int rc = reg(type, info, reinterpret_cast<Factory>(original_factory));
  if (rc != 0) {
    log_choice(kAvc, ": iOS declined its own decoder, the phone's was not registered");
    return rc;
  }
  if (!register_rated_decoder(0x61766331u /*avc1*/, create)) {
    log_choice(kAvc, ": the phone's decoder could not be registered");
  } else {
    if (!(registered.fetch_or(kAvc, std::memory_order_release) & kAvc)) {
      static constexpr char kMsg[] = "ikernel: registered Android AVC decoder\n";
      log_line(kMsg, sizeof(kMsg) - 1);
    }
  }
  return rc;
}

int register_ios_hevc(unsigned type, Ref info, void* original_factory) {
  auto reg = reinterpret_cast<int (*)(unsigned, Ref, Factory)>(active.registration);
  // Keep Apple's built-in VCPHEVCDecoder registered so ImageIO/CMPhoto HEIC still
  // images (including monochrome alpha channels and decoder property queries) fall
  // back to it instead of failing when create_hevc declines them.
  int rc = reg(type, info, reinterpret_cast<Factory>(original_factory));
  if (rc != 0) return rc;
  if (!register_rated_decoder(0x68766331u /*hvc1*/, create_hevc)) {
    log_choice(kHevc, ": the phone's decoder could not be registered");
  } else {
    if (!(registered.fetch_or(kHevc, std::memory_order_release) & kHevc)) {
      static constexpr char kMsg[] = "ikernel: registered Android HEVC decoder\n";
      log_line(kMsg, sizeof(kMsg) - 1);
    }
  }
  return rc;
}

int mac_create_session(void* a0, void* a1, void* a2, void* a3, void* a4, void* a5, void* a6) {
  int expected = 0;
  if (mac_reg_state.compare_exchange_strong(expected, 1, std::memory_order_acq_rel, std::memory_order_acquire)) {
    register_mac_decoders();
    mac_reg_state.store(2, std::memory_order_release);
  } else {
    while (mac_reg_state.load(std::memory_order_acquire) != 2) asm volatile("yield");
  }
  auto real_create =
      reinterpret_cast<int (*)(void*, void*, void*, void*, void*, void*, void*)>(active.create_session);
  return real_create(a0, a1, a2, a3, a4, a5, a6);
}
}  // namespace idroid::avc
