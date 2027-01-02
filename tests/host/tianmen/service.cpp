// SPDX-License-Identifier: GPL-3.0-or-later
// Standalone Android shell client. Only use with a disposable host and synthetic pages.
#include "../gpu_test_stubs.hpp"
#include <sys/stat.h>
#include <chrono>

using namespace idroid;
// Export TM_DIRECT=1 to BOTH the host (relay child) and the TM_TEXTURE_COPY
// client with TM_RELAY=1. Use a fresh working directory for each run.
static const bool direct = getenv("TM_DIRECT") != nullptr;
static const bool upright = direct || getenv("TM_UPRIGHT");
static void paint_frame(uint32_t* ram, unsigned i) {
  constexpr unsigned W = 1920, H = 1080, N = W * H;
  for (unsigned y = 0; y < H; ++y) {
    for (unsigned x = 0; x < W; ++x) {
      unsigned indices[] = {y*W+x, x*H+H-1-y, (N-1)-y*W-x, (W-1-x)*H+y};
      ram[indices[upright ? 0 : i%4]] = 0xff000000 | (i<<16) | ((y&255)<<8) | (x&255);
    }
  }
}
#if defined(TM_TEXTURE_COPY)
#define TM_BLIT 1
#include "texture_probe.hpp"
#endif
#ifdef TM_BLIT
#include "reims_graphics_wire.h"
static int fill(uint64_t context, uint64_t window, uint64_t offset, size_t length, uint8_t* data, bool relay, auto show) {
  std::vector<uint8_t> bytes;
  auto call = [&](unsigned op, std::initializer_list<uint64_t> in, const void* body = nullptr, size_t n = 0, bool result = true) {
    uint64_t out = 0;
    int rc = gpu::method(gpu::kBundleClient, op, in, n ? std::string((const char*)body,n) : "",
                         op == 0x105 ? 256 : 0, std::span<uint64_t>(&out, result ? 1 : 0), bytes);
    printf("method=%x rc=%x out=%llx bytes=%zu\n", op, unsigned(rc), (unsigned long long)out, bytes.size());
    if (rc) exit(21);
    return out;
  };
  constexpr size_t span = 131072;
  const uint64_t submit = call(0x101,{2*span,16384});
  auto* ring = reinterpret_cast<RgfxRingHeader*>(window+submit);
  memset(ring, 0, 2*span);
  auto* done = reinterpret_cast<RgfxRingHeader*>(window+submit+span);
  done->armed = 1;
  const uint64_t queue = (context << RGFX_CONTEXT_OBJ_ID_SHIFT) | 1;
  if (call(0x103,{queue,submit,submit+span,65536,65536,0})) return 22;
  RgfxBufferOverSurfacePages buffer{};
  buffer.header.type = RGFX_CMD_BUFFER_OVER_SURFACE_PAGES;
  buffer.header.size = sizeof buffer;
  buffer.obj_id = queue+1;
  printf("block=%llx size=%zu\n",(unsigned long long)offset,length);
  buffer.block_offset = offset;
  buffer.block_size = 16384;
  buffer.length = length;
  if (!call(0x105,{},&buffer,sizeof buffer)) return 23;
#ifdef TM_TEXTURE_COPY
  if (length != tmprobe::allocation) return 29;
  auto* source = data + length + 3 * tmprobe::block;
  for (size_t i = 0; i < length; ++i) source[i] = tmprobe::pattern(i);
  iosurface::texture_source = true;
  const uint64_t args[] = {length + 4 * tmprobe::block, length, tmprobe::block, 1, 15, 1};
  uint64_t pages[5]{};
  if (gpu::method(gpu::kBundleClient, 0x109, args, "", 0, pages, bytes) ||
      pages[1] != tmprobe::block || !pages[4] || pages[0] == offset) return 30;
  gpu::surface_publish(15);
  auto src = buffer;
  src.obj_id = queue + 2;
  src.block_offset = pages[0];
  if (!call(0x105,{},&src,sizeof src)) return 31;
  auto resource = call(0x106,{});
  if (!resource || resource >= RGFX_RESOURCE_ID_LIMIT) return 32;
  const auto from = tmprobe::texture(queue+3, resource, src.obj_id, 15);
  const auto to = tmprobe::texture(queue+4, resource+1, buffer.obj_id, 11);
  if (!call(0x105,{},&from,sizeof from) || !call(0x105,{},&to,sizeof to)) return 33;
  auto pkt = tmprobe::copy(queue, pages[0], offset);
  // RgfxSurfaceHeader::cpuGen is advanced by every read-write CPU lock.
  auto generation = [window](uint64_t page) {
    return __atomic_load_n(reinterpret_cast<const uint64_t*>(window + page + 16), __ATOMIC_ACQUIRE);
  };
  const unsigned rounds = direct && getenv("TM_LONG") ? 64 : relay ? 16 : 1;
#else
  struct Packet {
    RgfxCommandBuffer cb;
    RgfxOpHeader use;
    RgfxOpSurfaceUse surface;
    RgfxOpHeader begin, op;
    RgfxBlitOpFillBuffer fill;
    RgfxOpHeader end;
  } pkt{};
  pkt.cb.header = {RGFX_CMD_COMMAND_BUFFER,sizeof pkt,1};
  pkt.cb.queue_obj_id = queue;
  pkt.cb.cb_obj_id = queue+2;
  pkt.cb.op_bytes = sizeof pkt - sizeof pkt.cb;
  pkt.use = {RGFX_OP_SURFACE_USE,0,8+sizeof pkt.surface};
  pkt.surface = {offset,1,RGFX_SURFACE_USE_WRITES | RGFX_SURFACE_USE_REFILL,0};
  pkt.begin = {RGFX_OP_ENCODER_BEGIN_BLIT,0,8};
  pkt.op = {RGFX_OP_BLIT_FILL_BUFFER,0,8+sizeof pkt.fill};
  pkt.fill.buffer_obj_id = buffer.obj_id;
  pkt.fill.range_length = length;
  pkt.fill.value = 0x53;
  pkt.end = {RGFX_OP_ENCODER_END,0,8};
  const unsigned rounds = 1;
#endif
  bool rejected = false, valid = true;
  int display_error = 0;
  static_assert(sizeof pkt * 64 <= 65536);
  for (unsigned i=0; i<rounds && valid; ++i) {
    uint64_t seq = i+1;
    pkt.cb.header.seqno = seq;
    pkt.cb.cb_obj_id = queue + 5 + i;
#ifdef TM_TEXTURE_COPY
    if (relay) {
      gpu::surface_lock(15, false);
      paint_frame(reinterpret_cast<uint32_t*>(source), i);
      gpu::surface_publish(15);
    }
    pkt.source.body.cpu_gen = generation(pages[0]);
    pkt.dest.body.cpu_gen = generation(offset);
    printf("generations %llu %llu\n", (unsigned long long)pkt.source.body.cpu_gen,
           (unsigned long long)pkt.dest.body.cpu_gen);
#endif
    uint64_t writes[] = {queue,seq,1,offset,11};
    call(0x10c,{},writes,sizeof writes,false);
    memcpy((uint8_t*)ring+RGFX_RING_HEADER_SIZE+i*sizeof pkt,&pkt,sizeof pkt);
    __atomic_store_n(&ring->producer,seq*sizeof pkt,__ATOMIC_RELEASE);
    call(0,{submit},nullptr,0,false);
    // Require the completion record, even when completed_seqno has not changed.
    // Keep the failed completion distinguishable from any pixel validation.

    bool complete = false;
    for (int j=0; !complete; ++j) {
      if (j == 2000) return 25;
      auto produced = __atomic_load_n(&done->producer,__ATOMIC_ACQUIRE);
      while (done->consumer < produced) {
        if (produced > 65536 || produced-done->consumer < sizeof(RgfxMsgHeader)) return 26;
        auto* pos = reinterpret_cast<uint8_t*>(done)+RGFX_RING_HEADER_SIZE+done->consumer;
        RgfxMsgHeader h{};
        memcpy(&h,pos,sizeof h);
        if (h.size < sizeof h || h.size > produced-done->consumer) return 26;
        if (h.type == RGFX_EVT_CB_COMPLETE) {
          RgfxCbComplete event{};
          if (h.size < sizeof event) return 27;
          memcpy(&event,pos,sizeof event);
          printf("complete status=%u error=%u\n",event.status,event.error_code);
          if (event.cb_obj_id != pkt.cb.cb_obj_id) return 28;
          rejected = event.status != 0;
          complete = true;
        }
        __atomic_store_n(&done->consumer,done->consumer+h.size,__ATOMIC_RELEASE);
      }
      if (!complete) usleep(500);
    }
    call(9,{queue,seq},nullptr,0,false);
    if (rejected) break;
#ifdef TM_TEXTURE_COPY
    if (relay && (display_error = show(i))) break;
    // In stream mode the relay still checks every output pixel, but the client
    // reads the destination only after the last GPU write.
    if (relay && i + 1 < rounds && getenv("TM_STREAM")) continue;
#endif
    gpu::surface_lock(11,true);
    printf("consumed=%llu first=%u\n",(unsigned long long)__atomic_load_n(&ring->consumer,__ATOMIC_ACQUIRE),data[0]);

#ifdef TM_TEXTURE_COPY
    if (relay) {
      valid = !memcmp(data, source, tmprobe::visible);
      for (size_t k=tmprobe::visible; k<length; ++k)
        if (data[k] != 127 || source[k] != tmprobe::pattern(k)) valid = false;
    } else for (size_t i=0; i<length; ++i) {
      uint8_t expected = i < tmprobe::visible ? tmprobe::pattern(i) : 127;
      if (data[i] != expected || source[i] != tmprobe::pattern(i)) {
        fprintf(stderr, "texture mismatch at %zu: got %u expected %u\n", i, data[i], expected);
        valid = false;
        break;
      }
    }
#else
    for (size_t i=0; i<length; ++i) if (data[i] != pkt.fill.value) valid = false;
#endif
  }
  RgfxObjectDestroy destroy{};
  destroy.header.type = RGFX_CMD_OBJECT_DESTROY;
  destroy.header.size = sizeof destroy;
#ifdef TM_TEXTURE_COPY
  for (auto id : {to.texture.obj_id, from.texture.obj_id, src.obj_id}) {
    destroy.obj_id = id;
    call(0x105,{},&destroy,sizeof destroy);
  }
#endif
  destroy.obj_id = buffer.obj_id;
  call(0x105,{},&destroy,sizeof destroy);
  call(0x104,{queue},nullptr,0,false);
#ifdef TM_TEXTURE_COPY
  const uint32_t held[] = {15};
  call(8,{pages[0]},nullptr,0,false);
  for (unsigned n=0; !gpu::released_surfaces(held); ++n) {
    if (n >= 100) return 34;
    usleep(10000);
  }
#endif
  return rejected ? 28 : display_error ? display_error : valid ? 0 : 24;
}
#endif

int main(int argc, char** argv) {
  if (argc != 2 || strncmp(argv[1], "@tm345.", 7)) return 1;
  alarm(12);
  if (!gpu::use_host(argv[1])) return 2;
  int fd = -1;
  uint64_t size = 0;
  bool polling = false;
  if (!gpu::surface_ram(&fd, &size, &polling) || fd < 0 || size < 32768 || !polling) return 3;
  constexpr size_t length = 1920 * 1088 * 4;  // padded to whole 16 KiB pages
  size_t mapped = length + 3 * 16384;
#ifdef TM_TEXTURE_COPY
  mapped += length;
#endif
  if (size < mapped + 16384) return 12;
  iosurface::mock_page_bytes = length;
  auto* data = static_cast<uint8_t*>(mmap(nullptr, mapped, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 16384));
  if (data == MAP_FAILED) return 4;
  if (gpu::open(gpu::kBundleClient)) return 5;
  std::vector<uint64_t> out(5);
  std::vector<uint8_t> bytes;
  if (gpu::method(gpu::kBundleClient, 0x100, {}, "", 0, out, bytes)) return 6;
#ifdef TM_BLIT
  auto context = out[0], window = out[3];
#endif
  printf("context=%llu ram=%llu\n", (unsigned long long)out[0], (unsigned long long)size);
  const uint64_t in[] = {0x4000, length, 16384, 1, 11, 1};
  memset(data, 42, length);
  int rc = gpu::method(gpu::kBundleClient, 0x109, in, "", 0, out, bytes);
  if (!rc && (out[1] != 16384 || out[4] != 1)) return 13;
  if (rc) { printf("block=%x\n", unsigned(rc)); return 7; }
  for (unsigned i = 0; i < 128; ++i) {
    gpu::surface_lock(11, false);
    memset(data, i, length);
    gpu::surface_publish(11);
    gpu::surface_lock(11, true);
    for (unsigned j = 0; j < length; ++j) if (data[j] != i) return 8;
  }
  printf("128 CPU patterns intact\n");
  const bool relay = getenv("TM_RELAY") != nullptr;
  uint64_t offsets[] = {out[0], 0, 0, 0};
  constexpr unsigned W = 1920, H = 1080, N = W * H, control = length / 4;
  idroid::planes::Frame f{};
  auto* ram = reinterpret_cast<uint32_t*>(data);
  if (relay && access("ack", F_OK) == 0) return 38;
  if (direct && !relay) return 35;
#ifndef TM_TEXTURE_COPY
  if (direct) return 35;
#endif
  if (relay && !direct) {
    iosurface::separate_controls = true;
    f.width = W; f.height = H; f.count = 4;
    for (unsigned j = 1; j < 4; ++j) {
        unsigned word = control + (j-1) * 4096;
        unsigned at = 16384 + word * 4;
        const uint64_t block[] = {at, 16384, 16384, 1, 11+j, 1};
        ram[word] = j == 3 ? 0x80800000 : 0xff000000 | (255u << (8*(j-1)));
        if (gpu::method(gpu::kBundleClient, 0x109, block, "", 0, out, bytes)) return 16;
        offsets[j] = out[0];
        f.layers[j] = {{at,1,1,4},{},{0,0,1,1},{8*(j-1),0,8,8},j,0,0x52474241,0,11+j};
        gpu::surface_publish(11+j);
        f.versions[j] = 1;
    }
  }
  auto show = [&](unsigned i) -> int {
    if (direct) {
        bool copied = false;
        auto begin = std::chrono::steady_clock::now();
        if (!gpu::present_surface(11, &copied, 0, 0, i+1)) return 36;
        auto elapsed = std::chrono::steady_clock::now() - begin;
        printf("present us=%lld copied=%d\n",
               (long long)std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count(), copied);
        // A pending copy still owns the source. Only the relay's checked
        // acknowledgement permits reuse, even after the host wait expires.
    } else {
        const unsigned turn = upright ? 0 : i < 16 ? i%4 : 3;
        const unsigned w = turn & 1 ? H : W, h = N/w;
        f.layers[0] = {{16384,w,h,w*4},{},{0,0,w,h},{0,0,W,H},0,turn,0x52474241,0,11};
        f.previous = f.serial++;
        f.versions[0] = i < 16 ? i+1 : 16;
        f.changed = !i ? 15 : i < 16 ? 1 : 2;
        if (i >= 16) f.versions[1] = i+1;
        f.swap = i+1;
        bool hidden = false, skip = false;
        unsigned cooling = 0;
        if (!gpu::compose(f, &hidden, &skip, &cooling) || hidden || skip) {
            fprintf(stderr, "compose failed frame=%u hidden=%d skip=%d cooling=%u\n", i, hidden, skip, cooling);
            return 14;
        }
    }
    for (int j = 0; ; ++j) {
        struct stat st{};
        if (!stat("ack", &st) && st.st_size == i+1) break;
        if (j >= 2000) return 15;
        usleep(1000);
    }
    return 0;
  };
  int err = 0;
  unsigned first = 0;
#ifdef TM_BLIT
  err = fill(context, window, offsets[0], length, data, relay, show);
#ifdef TM_TEXTURE_COPY
  if (relay) first = 16; // Already verified through the display before CPU readback.
#endif
#endif
  if (direct && !err && !gpu::present_surface(0)) return 37;
  if (relay && !direct && !err) {
    for (unsigned i = first; i < 32; ++i) {
      gpu::surface_lock(11, false);
      if (i < 16) {
        paint_frame(ram, i);
        gpu::surface_publish(11);
      } else {
        std::fill_n(ram, N, 0xff000000);
        gpu::surface_lock(12, false);
        ram[control] = 0xff000000 | (128+i);
        gpu::surface_publish(12);
      }
      if ((err = show(i))) break;
    }
  }
  const uint32_t ids[] = {11, 12, 13, 14};
  unsigned count = relay && !direct ? 4 : 1;
  std::span<const uint32_t> held(ids, count);
  if (gpu::released_surfaces(held)) return 9;
  std::vector<uint64_t> none;
  for (unsigned j = 0; j < count; ++j) {
    const uint64_t release[] = {offsets[j]};
    if (gpu::method(gpu::kBundleClient, 8, release, "", 0, none, bytes)) return 10;
  }
  int polls = 0;
  while (gpu::released_surfaces(held) != (1u << count) - 1) {
    if (++polls > 100) return 11;
    usleep(10000);
  }
  printf("%u released after %d retries\n", count, polls);
  gpu::close(gpu::kBundleClient);
  munmap(data, mapped);
  return err;
}
