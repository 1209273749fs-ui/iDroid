// SPDX-License-Identifier: GPL-3.0-or-later
// NDK device test. Real DisplayOut in a child, no production socket or relay.
#ifdef NDEBUG
#error Build this device test with -UNDEBUG
#endif
#include <cassert>
#include <cstdio>
#include <sys/un.h>
#include "display_link.h"
static char endpoint[80];
#undef IDROID_DISPLAY_LINK_NAME
#undef IDROID_COMPANION_DISPLAY_NAME
#define IDROID_DISPLAY_LINK_NAME endpoint
#define IDROID_COMPANION_DISPLAY_NAME endpoint
#include "display_out.hpp"

// The test never replaces the Vulkan swapchain.
extern "C" bool rvg_android_replace_native_window(void*) { _exit(88); }
static void log_line(const char*, ...) {}
static std::atomic<unsigned> returned{0};
static std::atomic<bool> busy[2]{};
static void released(void* ctx, int fence, bool abandoned) {
    assert(fence == -1 && !abandoned);
    ++returned;
    assert(static_cast<std::atomic<bool>*>(ctx)->exchange(false));
}
constexpr unsigned count = 64;
static void producer() {
    alarm(12);
    setenv("IDROID_DISPLAY_DIRECT", "1", 1);
    DisplayOut display(log_line);
    assert(display.start(64, 32, "/unused/libidroidrelay.so"));
    for (int n = 0; n < 2000 && !display.showing(); ++n) usleep(1000);
    assert(display.showing());
    auto sink = display.ahb_sink();
    assert(sink.present);
    AHardwareBuffer* ring[2]{};
    AHardwareBuffer_Desc d{};
    d.width = 64; d.height = 32; d.layers = 1;
    d.format = AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM;
    d.usage = AHARDWAREBUFFER_USAGE_CPU_WRITE_OFTEN | AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN |
              AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE;
    for (auto& b : ring) assert(!AHardwareBuffer_allocate(&d, &b));
    for (unsigned i = 0; i < count; ++i) {
        auto& slot = busy[i % 2];
        while (slot.exchange(true)) usleep(100);
        auto b = ring[i % 2];
        AHardwareBuffer_describe(b, &d);
        void* ptr = nullptr;
        assert(!AHardwareBuffer_lock(b, AHARDWAREBUFFER_USAGE_CPU_WRITE_OFTEN, -1, nullptr, &ptr));
        for (unsigned y = 0; y < 32; ++y)
            for (unsigned x = 0; x < 64; ++x)
                static_cast<uint32_t*>(ptr)[y*d.stride+x] = 0xff000000 | (i<<16) | (y<<8) | x;
        assert(!AHardwareBuffer_unlock(b, nullptr));
        sink.present(sink.ctx, ring, b, -1, 0, released, &slot);
    }
    while (busy[0].load() || busy[1].load()) usleep(100);
    sink.retire_ring(sink.ctx, ring);
    for (auto b : ring) AHardwareBuffer_release(b);
    _exit(returned.load() == count ? 0 : 1);
}
static void tell(int fd, DisplayPacket p) {
    assert(send(fd, &p, sizeof p, MSG_NOSIGNAL) == sizeof p);
}
int main() {
    alarm(15);
    snprintf(endpoint, sizeof endpoint, "tianmen.test.%d", getpid());
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    memcpy(addr.sun_path + 1, endpoint, strlen(endpoint));
    int server = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    assert(server >= 0 && !bind(server, reinterpret_cast<sockaddr*>(&addr),
            offsetof(sockaddr_un, sun_path) + 1 + strlen(endpoint)) && !listen(server, 1));
    pid_t pid = fork();
    assert(pid >= 0);
    if (!pid) { close(server); producer(); _exit(2); }
    int fd = accept(server, nullptr, nullptr);
    close(server);
    ucred cred{};
    socklen_t len = sizeof cred;
    assert(fd >= 0 && !getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cred, &len));
    assert(cred.pid == pid && cred.uid == geteuid());
    tell(fd, {kDisplayShowing, 1, 1, kDisplayVersion, 0});
    std::map<uint64_t, AHardwareBuffer*> cache;
    for (unsigned i = 0; i < count;) {
        DisplayPacket p{};
        assert(recv(fd, &p, sizeof p, MSG_TRUNC) == sizeof p);
        uint64_t id = (uint64_t(p.b)<<32) | p.a;
        assert(id);
        if (p.magic == kDisplayBuffer) {
            assert(!cache.count(id) && cache.size() < 2 && p.c == 64 && p.d == 32);
            AHardwareBuffer* b = nullptr;
            assert(!AHardwareBuffer_recvHandleFromUnixSocket(fd, &b) && b);
            cache.emplace(id, b);
            continue;
        }
        assert(p.magic == kDisplayFrame && cache.count(id) && p.c == i+1 && p.d == kDisplayReleaseFences);
        auto b = cache.at(id);
        AHardwareBuffer_Desc d{};
        AHardwareBuffer_describe(b, &d);
        assert(d.width == 64 && d.height == 32 && d.layers == 1 && d.stride >= 64 &&
               d.format == AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM);
        void* ptr = nullptr;
        assert(!AHardwareBuffer_lock(b, AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN, -1, nullptr, &ptr));
        for (unsigned y = 0; y < 32; ++y)
            for (unsigned x = 0; x < 64; ++x)
                assert(static_cast<uint32_t*>(ptr)[y*d.stride+x] == (0xff000000 | (i<<16) | (y<<8) | x));
        assert(!AHardwareBuffer_unlock(b, nullptr));
        if (i == 0) tell(fd, {kDisplayReleased, 9999, 0, 0, 0}); // unknown
        if (i == 5) usleep(20000);
        if (i != 4) tell(fd, {kDisplayReleased, p.c, 0, 0, 0});
        if (i == 5) {
            tell(fd, {kDisplayReleased, p.c, 0, 0, 0}); // duplicate
            tell(fd, {kDisplayReleased, p.c - 1, 0, 0, 0}); // older slot last
        }
        ++i;
    }
    int status = 0;
    assert(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && !WEXITSTATUS(status));
    close(fd);
    assert(cache.size() == 2);
    for (auto& e : cache) AHardwareBuffer_release(e.second);
    puts("DisplayOut: 2 handles, 64 frames verified and released");
}
