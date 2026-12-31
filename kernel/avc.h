// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <atomic>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace idroid::avc {
// Bit 5 was the unfenced surface protocol. Reject it on mixed-version boots.
inline constexpr unsigned kAvc = 1, kHevc = 2, kAerial = 4, kVp9 = 8, kAv1 = 16, kSurfaces = 64;
inline constexpr unsigned kVideo = kAvc | kHevc | kVp9 | kAv1;
// Reject the old unqualified acknowledgement (1) on a mixed-version reattach.
constexpr bool admitted(uint8_t reply, unsigned codec) {
  return (codec & kVideo) && (reply & ~(kVideo | kAerial | kSurfaces)) == 0x80 &&
         (reply & codec) == codec;
}
inline unsigned requested = 0;
inline bool surfaces_requested = false;  // --video-surfaces: pictures straight into surface RAM on iOS too
inline std::atomic<unsigned> registered{0};
inline std::atomic<int> mac_reg_state{0};  // 0 = uninit, 1 = registering, 2 = done
inline std::atomic<bool> ios_avc_hooked{false}, ios_hevc_hooked{false};
inline constexpr char kService[] = "/usr/libexec/videocodecd";
inline constexpr char kMacWebKitGpuSuffix[] =
    "/WebKit.framework/Versions/A/XPCServices/com.apple.WebKit.GPU.xpc/Contents/MacOS/com.apple.WebKit.GPU";
inline constexpr char kMacAerial[] =
    "/System/Library/ExtensionKit/Extensions/WallpaperAerialsExtension.appex/Contents/MacOS/WallpaperAerialsExtension";
inline constexpr char kDevice[] = "/dev/idroid-avc";
inline constexpr char kHevcDevice[] = "/dev/idroid-hevc";
inline constexpr char kVp9Device[] = "/dev/idroid-vp9";
inline constexpr char kAv1Device[] = "/dev/idroid-av1";

inline unsigned device_codec(const char* path) {
  if (!strcmp(path, kDevice)) return kAvc;
  if (!strcmp(path, kHevcDevice)) return kHevc;
  if (!strcmp(path, kVp9Device)) return kVp9;
  if (!strcmp(path, kAv1Device)) return kAv1;
  return 0;
}

// The name for a call of the guest's open(2), which has to be in guest memory: ikernel refuses a pointer
// into its own image, such as one of the names above, with EFAULT. `out` is on the guest's stack.
inline const char* device_name(unsigned codec, char (&out)[24]) {
  const char* name = codec == kVp9 ? kVp9Device : codec == kAv1 ? kAv1Device : codec == kHevc ? kHevcDevice : kDevice;
  static_assert(sizeof kDevice <= sizeof out && sizeof kHevcDevice <= sizeof out && sizeof kVp9Device <= sizeof out &&
                sizeof kAv1Device <= sizeof out);
  char* to = out;
  do *to++ = *name; while (*name++);
  return out;
}

// Private request on the decoder device. Translate a locked, contiguous
// pool buffer to a range of the GPU's surface RAM. No host pointer or
// file descriptor is returned to the guest.
struct VideoSurface {
  uint64_t y, uv;
  uint32_t id, luma;
};
inline constexpr uint32_t kVideoSurface = 0x80185601;  // _IOW('V', 1, VideoSurface)

inline unsigned mac_codecs(const char* exe) {
  if (!exe) return 0;
  std::string_view path(exe);
  if (path == kMacAerial) return kHevc;
  // VideoToolbox selects a factory in the client before it creates a
  // remote decoder. Keep the hook out of unrelated system processes.
  if (path.ends_with(kMacWebKitGpuSuffix) ||
      path == "/System/Applications/QuickTime Player.app/Contents/MacOS/QuickTime Player" ||
      path == "/System/Applications/Photos.app/Contents/MacOS/Photos" ||
      path == "/System/Library/Frameworks/QuickLookUI.framework/Versions/A/XPCServices/"
              "QuickLookUIService.xpc/Contents/MacOS/QuickLookUIService")
    return kVideo;
  return 0;
}

inline bool is_service(const char* exe) {
  return exe && (!strcmp(exe, kService) || mac_codecs(exe));
}

struct Target {
  bool mac;
  uint64_t cache_fingerprint;  // FNV-1a of the release cache UUID
  uintptr_t registration;      // VTRegisterVideoDecoderWithInfo
  uintptr_t resolve;           // dlsym
  uintptr_t factory;           // iOS built-in avc1 factory (0 on macOS: bundle fallback)
  uintptr_t hevc_factory;      // iOS built-in hvc1 factory (0 on macOS: bundle fallback)
  uintptr_t create_session;    // macOS VTDecompressionSessionCreateWithOptions (0 on iOS)
  unsigned mac_codecs = 0;
  bool aerial = false;
  bool direct = false;  // the app writes a picture into the IOSurface itself, not through the socket
  unsigned panel_width = 0, panel_height = 0;
};

// iPhone14,7 24B156, MacBookAir10,1 26B131 and iPhone19,4 24B91034. VTRegisterVideoDecoderWithInfo,
// VTDecompressionSessionCreateWithOptions and dlsym are guest exports.
// Never assume the same entry points or decoder ABI on another release or device.
// The iPhone Duo's: exports of VideoToolbox and libdyld, and the factories that its H264SW
// (_VCPAVCRegisterDecoder's block) and VCPHEVC (_HEVCVideoDecoder_CreateInstance) register.
inline constexpr Target kTargets[] = {
    {false, 0x8f9fb4f80a791a26ull, 0x18e93db08, 0x18046058c, 0x245fc5234, 0x246181c98, 0},
    {true, 0x26908b8edcb12448ull, 0x196e24f9c, 0x180461bcc, 0, 0, 0x196c23444},
    {false, 0xdc1364855c52a92dull, 0x18e69daf4, 0x18045b448, 0x243b7c234, 0x243d37c98, 0},
};

// Active target selected by signals.cpp once the release cache UUID and code ranges match.
inline Target active{};

// Called in guest context, with the VideoToolbox decoder factory ABI.
int create(unsigned codec, void* allocator, void** decoder);
int create_hevc(unsigned codec, void* allocator, void** decoder);
// Called in guest context once each when iOS videocodecd registers its built-in avc1 and hvc1
// factories: keep the built-in decoder (for HEIC/alpha/still-image fallback) and add ours alongside
// it at a higher VTRating, marked as hardware. In the place of H264SW ours had its description,
// without that mark, and a player that requires hardware was told that there is none.
int register_ios_avc(unsigned codec, void* info, void* original_factory);
int register_ios_hevc(unsigned codec, void* info, void* original_factory);
// Called in guest context once on the first VTDecompressionSessionCreateWithOptions in macOS.
int mac_create_session(void* a0, void* a1, void* a2, void* a3, void* a4, void* a5, void* a6);
}  // namespace idroid::avc
