// SPDX-License-Identifier: GPL-3.0-or-later
// NDK device test. Real DisplayOut in a child, no production socket or relay.
#ifdef NDEBUG
#error Build this device test with -UNDEBUG
#endif
#include <cassert>
#include <thread>
#include <linux/sync_file.h>
#include <sys/ioctl.h>
#include <algorithm>
#include <cstdio>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <sys/un.h>
#include "display_link.h"
static char endpoint[80];
#undef IDROID_DISPLAY_LINK_NAME
#undef IDROID_COMPANION_DISPLAY_NAME
#define IDROID_DISPLAY_LINK_NAME endpoint
#define IDROID_COMPANION_DISPLAY_NAME endpoint
#include "display_out.hpp"
#define TIANMEN_LAB_INPUT 1
#include "plane_renderer.hpp"
#include "vulkan_input.hpp"

#ifdef TM_LARGE
constexpr unsigned W = 1920, H = 1080;
#else
constexpr unsigned W = 64, H = 32;
#endif
constexpr unsigned N = W * H;
static bool compose, vulkan;
static int cadence[2];

// DisplayOut replaces its real ImageReader. Only Vulkan reattachment is stubbed.
static std::atomic<unsigned> replacements{0}, discarded{0};
extern "C" bool rvg_android_replace_native_window(void* window) {
    assert(window && (compose || discarded.load() == 2) && ++replacements == 1);
    return true;
}
static void log_line(const char*, ...) {}
static std::atomic<unsigned> returned{0};
static std::atomic<bool> busy[2]{};
static EGLDisplay context() {
    static EGLDisplay d = EGL_NO_DISPLAY;
    static EGLSurface surface = EGL_NO_SURFACE;
    static EGLContext ctx = EGL_NO_CONTEXT;
    if (d == EGL_NO_DISPLAY) {
        d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        assert(eglInitialize(d, nullptr, nullptr));
        EGLConfig config;
        EGLint n;
        EGLint attrs[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_NONE};
        assert(eglChooseConfig(d, attrs, &config, 1, &n) && n);
        EGLint size[] = {EGL_WIDTH, 8, EGL_HEIGHT, 8, EGL_NONE};
        EGLint version[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
        surface = eglCreatePbufferSurface(d, config, size);
        ctx = eglCreateContext(d, config, EGL_NO_CONTEXT, version);
        assert(surface && ctx && eglMakeCurrent(d, surface, surface, ctx));
    }
    if (eglGetCurrentContext() != ctx) assert(eglMakeCurrent(d, surface, surface, ctx));
    return d;
}
static int native_fence() {
    EGLDisplay d = context();
    static auto create = (PFNEGLCREATESYNCKHRPROC)eglGetProcAddress("eglCreateSyncKHR");
    static auto duplicate = (PFNEGLDUPNATIVEFENCEFDANDROIDPROC)eglGetProcAddress("eglDupNativeFenceFDANDROID");
    static auto destroy = (PFNEGLDESTROYSYNCKHRPROC)eglGetProcAddress("eglDestroySyncKHR");
    assert(create && duplicate && destroy);

    EGLSyncKHR sync = create(d, EGL_SYNC_NATIVE_FENCE_ANDROID, nullptr);
    assert(sync);
    glFlush();
    int fd = duplicate(d, sync);
    assert(fd >= 0 && destroy(d, sync));
    return fd;
}
// Import once per slot. The acquire fence covers the actual GPU writes.
struct Target {
    GLuint texture{}, fbo{};
    void attach(AHardwareBuffer* buffer) {
        EGLDisplay d = context();
        auto client = (PFNEGLGETNATIVECLIENTBUFFERANDROIDPROC)eglGetProcAddress("eglGetNativeClientBufferANDROID");
        auto create = (PFNEGLCREATEIMAGEKHRPROC)eglGetProcAddress("eglCreateImageKHR");
        auto destroy = (PFNEGLDESTROYIMAGEKHRPROC)eglGetProcAddress("eglDestroyImageKHR");
        auto bind = (PFNGLEGLIMAGETARGETTEXTURE2DOESPROC)eglGetProcAddress("glEGLImageTargetTexture2DOES");
        assert(client && create && destroy && bind);
        EGLint attrs[] = {EGL_IMAGE_PRESERVED_KHR, EGL_TRUE, EGL_NONE};
        auto image = create(d, EGL_NO_CONTEXT, EGL_NATIVE_BUFFER_ANDROID, client(buffer), attrs);
        assert(image);
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        bind(GL_TEXTURE_2D, image);
        assert(destroy(d, image));
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
        assert(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE && !glGetError());
    }
    void drop() {
        glDeleteFramebuffers(1, &fbo);
        glDeleteTextures(1, &texture);
    }
};
static void draw(GLuint fbo, unsigned index, unsigned turn = 0) {
    static GLuint program;
    if (!program) {
        program = glCreateProgram();
        auto shader = [](GLenum type, const char* src) {
            GLuint id = glCreateShader(type);
            glShaderSource(id, 1, &src, nullptr);
            glCompileShader(id);
            glAttachShader(program, id);
            glDeleteShader(id);
        };
        shader(GL_VERTEX_SHADER, "attribute vec2 pos; void main(){gl_Position=vec4(pos,0.,1.);}");
        shader(GL_FRAGMENT_SHADER, "precision highp float; uniform float frame; uniform int turn; uniform vec2 edge;"
               "void main(){vec2 p=floor(gl_FragCoord.xy);"
               "if(turn==1)p=vec2(p.y,edge.y-p.x);else if(turn==2)p=edge-p;"
               "else if(turn==3)p=vec2(edge.x-p.y,p.x);gl_FragColor=vec4(mod(p,256.),frame,255.)/255.;}");
        glBindAttribLocation(program, 0, "pos");
        glLinkProgram(program);
        GLint ok;
        glGetProgramiv(program, GL_LINK_STATUS, &ok);
        assert(ok);
        glUseProgram(program);
        glDisable(GL_DITHER);
        glViewport(0, 0, W, H);
        static const GLfloat triangle[] = {-1,-1, 3,-1, -1,3};
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, triangle);
        glEnableVertexAttribArray(0);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, turn & 1 ? H : W, turn & 1 ? W : H);
    glUniform2f(glGetUniformLocation(program, "edge"), W-1, H-1);
    glUniform1i(glGetUniformLocation(program, "turn"), int(turn));
    glUniform1f(glGetUniformLocation(program, "frame"), float(index));
    glDrawArrays(GL_TRIANGLES, 0, 3);
    assert(!glGetError());
}
// Read only numeric completion times, after both waits, to distinguish
// delayed thread wakeups from late GPU signals. Zero means unavailable.
static int64_t signal_ns(int fd) {
    sync_fence_info fences[8]{};
    sync_file_info info{};
    info.num_fences = 8;
    info.sync_fence_info = reinterpret_cast<uintptr_t>(fences);
    if (fd < 0 || ioctl(fd, SYNC_IOC_FILE_INFO, &info) || info.num_fences > 8) return 0;
    assert(info.status == 1);
    int64_t latest = 0;
    for (unsigned i = 0; i < info.num_fences; ++i) {
        assert(fences[i].status == 1);
        latest = std::max(latest, static_cast<int64_t>(fences[i].timestamp_ns));
    }
    return latest;
}
static void wait_fence(int fd, bool consume = true) {
    pollfd event{fd, POLLIN, 0};
    assert(fd >= 0 && poll(&event, 1, 2000) == 1 && event.revents == POLLIN);
    if (consume) close(fd);
}
static bool async_path, gpu_only;
static void released(void* ctx, int fence, bool abandoned) {
    if (abandoned) {
        assert(fence == -1);
        ++discarded;
    } else wait_fence(fence);
    ++returned;
    assert(static_cast<std::atomic<bool>*>(ctx)->exchange(false));
}
constexpr unsigned count = 64;
static bool direct, bridge, paused;
static uint32_t expected(unsigned i, unsigned x, unsigned y) {
    if (direct && !bridge) return 0xff000000 | (i<<16) | ((y&255)<<8) | (x&255);
    if (compose && (!bridge || paused) && i >= 16 && i < 32) {
        if (x < 8 && y < 8) return 0xff000000 | (128+i);
        i = 15; // video paused, change only the first control
    }
    if (compose && y < 8 && x < 16) return 0xff000000 | (255u << (8*(x/8)));
    if (vulkan && i != 33) {
        unsigned turn = i >= 36 ? (i / 2) % 4 : i % 4;
        bool stripe[] = {y < H/4, x < W/4, y >= H-H/4, x >= W-W/4};
        unsigned green = stripe[turn] ? 64 : 0;
        if (y < 8 && x < 24)
            return 0xff000000 | ((128+(i*127+127)/255)<<16) | ((green/2)<<8);
        return 0xff000000 | (i<<16) | (green<<8);
    }
    if (compose && y < 8 && x < 24)
        return 0xff000000 | ((128+(i*127+127)/255)<<16) | (((y*127+127)/255)<<8) | ((x*127+127)/255);
    return 0xff000000 | (i<<16) | ((y&255)<<8) | (x&255);
}

// Two slots per geometry. No producer write may touch the currently
// sampled layer, even if its last fence signalled while the video paused.
struct InputPool {
    VulkanInput vk;
    struct Slot {
        AHardwareBuffer* buffer = nullptr;
        Target target;
        int last = -1;
    } slots[4];
    Slot *current = nullptr, *candidate = nullptr;
    struct Ticket {
        InputPool* owner;
        unsigned generation, serial;
        Slot* slot;
    };
    unsigned generation = 1, serial = 0;
    bool pending = false;
    Ticket begin() {
        assert(!pending);
        pending = true;
        return {this, generation, ++serial, candidate};
    }
    bool writable(Slot* s) const {
        return !pending && s != current;
    }
    bool accept(const Ticket& t, int fd) {
        if (!pending || t.owner != this || t.generation != generation ||
            t.serial != serial || t.slot != candidate) {
            if (fd >= 0) close(fd);
            return false;
        }
        pending = false;
        return true;
    }
    unsigned allocations = 0, reuses = 0, draws = 0, fences = 0, waits = 0;

    static void sampled(void* ctx, int fence) {
        auto& ticket = *static_cast<Ticket*>(ctx);
        auto& pool = *ticket.owner;
        assert(pool.accept(ticket, fence));
        pool.current = pool.candidate;
        ++pool.draws;
        if (!pool.current) {
            if (fence >= 0) close(fence);
            return;
        }
        // One ordered compositor context. The newest fence covers all its
        // preceding draws, including repeated reads of a paused frame.
        if (pool.current->last >= 0) close(pool.current->last);
        pool.current->last = fence;
        if (fence >= 0) ++pool.fences;
    }
    void order_write(int fd) {
        if (fd < 0) return;
        auto d = context();
        auto create = (PFNEGLCREATESYNCKHRPROC)eglGetProcAddress("eglCreateSyncKHR");
        auto destroy = (PFNEGLDESTROYSYNCKHRPROC)eglGetProcAddress("eglDestroySyncKHR");
        auto wait = (PFNEGLWAITSYNCKHRPROC)eglGetProcAddress("eglWaitSyncKHR");
        assert(create && destroy && wait);
        EGLint attrs[] = {EGL_SYNC_NATIVE_FENCE_FD_ANDROID, fd, EGL_NONE};
        auto sync = create(d, EGL_SYNC_NATIVE_FENCE_ANDROID, attrs);
        assert(sync && wait(d, sync, 0) && destroy(d, sync));
        ++waits;
    }
    AHardwareBuffer* produce(unsigned turn, unsigned index, int& ready) {
        Slot* s = slots + 2*(turn & 1);
        if (!writable(s)) ++s;
        assert(writable(s));
        candidate = s;
        if (!s->buffer) {
            AHardwareBuffer_Desc d{};
            d.width = turn & 1 ? H : W;
            d.height = N / d.width;
            d.layers = 1;
            d.format = AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM;
            d.usage = AHARDWAREBUFFER_USAGE_GPU_FRAMEBUFFER | AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE;
            assert(!AHardwareBuffer_allocate(&d, &s->buffer));
            if (vulkan) vk.attach(s - slots, s->buffer);
            else s->target.attach(s->buffer);
            ++allocations;
        } else {
            if (!vulkan) {
                order_write(s->last);
                s->last = -1;
            }
            ++reuses;
        }
        if (vulkan) {
            ready = vk.submit(s - slots, index, s->last);
            if (s->last >= 0) ++waits;
            s->last = -1;
            return s->buffer;
        }
        context();
        draw(s->target.fbo, index, turn);
        ready = native_fence();
        return s->buffer;
    }
    void finish() {
        context();
        for (auto& s : slots) {
            if (!s.buffer) continue;
            if (s.last >= 0) wait_fence(s.last);
            if (!vulkan) s.target.drop();
            AHardwareBuffer_release(s.buffer);
        }
        if (vulkan) vk.finish();
        assert(draws == count && allocations <= 4 && reuses + allocations == 47);
        assert(fences == 63 && waits == reuses);
        printf("pool: %u allocated %u reused %u fences %u GPU waits\n",
               allocations, reuses, fences, waits);
        fflush(stdout);
    }
};

// Limit the fixture to two submissions at a time without changing the actual
// release protocol. Only DisplayOut releases PlaneRenderer slots.
static void compose_frames(DisplayOut& display) {
    PlaneRenderer renderer;
    std::vector<long long> submit_us;
    InputPool pool;
    bool pooled = getenv("TM_POOL") && getenv("TM_IMPORT");
    if (pooled) {
        renderer.sampled = InputPool::sampled;
        renderer.sampled_ctx = nullptr;
    }
    AHardwareBuffer* previous = nullptr;
    idroid::planes::Frame f{};
    f.width = W; f.height = H; f.count = 4;
    static uint32_t ram[N+3]{};
    f.layers[0] = {{0,W,H,W*4},{},{0,0,W,H},{0,0,W,H},0,0,0x52474241,0,1};
    for (unsigned j = 1; j < 4; ++j) {
        f.layers[j] = {{((N-1)+j)*4,1,1,4},{},{0,0,1,1},{8*(j-1),0,8,8},j,0,0x52474241,0,j+1};
        ram[(N-1)+j] = 0xff000000 | (255u << (8*(j-1)));
        if (j == 3) ram[N+2] = 0x80800000; // premultiplied blue
        f.versions[j] = 1;
    }
    for (unsigned i = 0; i < count; ++i) {
        if (i == 32 || i == 48) {
            while (!display.showing()) usleep(100);
            assert(replacements.load() == unsigned(i == 48));
            ++pool.generation;
        }
        // Encode the same expected output into all four input orientations.
        unsigned turn = i == 33 ? 0 : (i >= 36 ? (i / 2) % 4 : i % 4), w = turn & 1 ? H : W, h = N/w;
        f.layers[0] = {{0,w,h,w*4},{},{0,0,w,h},{0,0,W,H},0,turn,0x52474241,0,1};
        for (unsigned y = 0; y < H; ++y) {
            for (unsigned x = 0; x < W; ++x) {
                unsigned offsets[] = {y*W+x, x*H+H-1-y, (N-1)-y*W-x, (W-1-x)*H+y};
                ram[offsets[turn]] = 0xff000000 | (i<<16) | ((y&255)<<8) | (x&255);
            }
        }
        f.previous = f.serial++;
        f.versions[0] = i + 1;
        f.changed = i ? 1 : 15;
        if (i >= 16 && i < 32) {
            f.layers[0] = {{0,H,W,H*4},{},{0,0,H,W},{0,0,W,H},0,3,0x52474241,0,1};
            f.versions[0] = 16;
            f.changed = 2;
            f.versions[1] = i+1;
            std::fill_n(ram, N, 0xff000000);
            ram[N] = 0xff000000 | (128+i);
        } else if (i == 32) {
            f.changed = 3;
            f.versions[1] = 33;
            ram[N] = 0xff0000ff;
        }
        pool.candidate = (f.changed & 1) ? nullptr : pool.current;
        int ready = -1;
        AHardwareBuffer* input = nullptr;
        if (getenv("TM_IMPORT") && (f.changed & 1) && i != 33) {
            if (pooled) input = pool.produce(turn, i, ready);
            else {
                AHardwareBuffer_Desc desc{};
                desc.width = w; desc.height = h; desc.layers = 1;
                desc.format = AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM;
                desc.usage = AHARDWAREBUFFER_USAGE_GPU_FRAMEBUFFER | AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE;
                assert(!AHardwareBuffer_allocate(&desc, &input));
                Target target;
                target.attach(input);
                draw(target.fbo, i, turn);
                wait_fence(native_fence());
                target.drop();
            }
            std::fill_n(ram, N, 0xff000000);
        }
        bool blocked = false;
        if (input && !i) {
            auto bad = f;
            bad.layers[0].format = 0x42475241;
            assert(!renderer.render_immutable(bad, ram, sizeof ram, display, &blocked, input));
            bad = f;
            bad.layers[0].y.width = bad.layers[0].src[2] = 63;
            assert(!renderer.render_immutable(bad, ram, sizeof ram, display, &blocked, input));
            bad = f;
            bad.changed &= ~1u;
            assert(!renderer.render_immutable(bad, ram, sizeof ram, display, &blocked, input));
            assert(!renderer.render_immutable(f, ram, sizeof ram, display, &blocked, input, -2));
            assert(!renderer.active(0));
        }
        InputPool::Ticket ticket{};
        if (pooled) {
            if (pool.current) assert(!pool.writable(pool.current));
            ticket = pool.begin();
            renderer.sampled_ctx = &ticket;
            assert(!pool.writable(ticket.slot));
            if (i == 32 || i == 48) {
                auto stale = ticket;
                --stale.generation; // same address and serial, old connection
                int duplicate = dup(ready);
                assert(duplicate >= 0 && !pool.accept(stale, duplicate));
                auto older = ticket;
                --older.serial;
                assert(!pool.accept(older, -1));
                auto wrong = ticket;
                wrong.slot = nullptr;
                assert(!pool.accept(wrong, -1));
                assert(pool.pending && !pool.writable(ticket.slot));
            }
        }
        auto start = std::chrono::steady_clock::now();
        do {
            if (input) assert(renderer.render_immutable(f, ram, sizeof ram, display, &blocked, input, ready));
            else assert(renderer.render(f, ram, sizeof ram, display, &blocked));
            assert(!renderer.resets() && !renderer.allocation_failed());
            if (blocked) usleep(500);
        } while (blocked);
        if (i >= 4 && (f.changed & 1) && i != 33) {
            auto elapsed = std::chrono::steady_clock::now() - start;
            submit_us.push_back(std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count());
        }
        if (pooled) {
            assert(!pool.pending && !pool.accept(ticket, -1));
            renderer.sampled_ctx = nullptr;
        }
        if (ready >= 0) assert(!close(ready));
        if (i == 32) previous = input;
        else if (input && !pooled) AHardwareBuffer_release(input);
        if (i == 33 && previous) {
            // Same geometry, now a CPU upload. It must not overwrite frame 32.
            Target check;
            check.attach(previous);
            uint32_t pixel = 0;
            glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, &pixel);
            assert(!glGetError() && pixel == (vulkan ? 0xff204000u : 0xff200000u));
            check.drop();
            if (!pooled) AHardwareBuffer_release(previous);
            previous = nullptr;
        }
        // Any later use of the producer's expired overlays would paint black.
        ram[N] = ram[N+1] = ram[N+2] = 0xff000000;
        if (i & 1) {
            unsigned char done = 0;
            assert(read(cadence[0], &done, 1) == 1 && done == i+1);
            // Returning the output (or retiring both) cannot release the input.
            if (pooled && i != 33) assert(pool.current && !pool.writable(pool.current));
        }
    }
    std::sort(submit_us.begin(), submit_us.end());
    assert(submit_us.size() == 43);
    printf("submit_us %ux%u n=43 median=%lld p95=%lld max=%lld\n", W, H,
           submit_us[21], submit_us[40], submit_us.back());
    fflush(stdout);
    if (pooled) pool.finish();
    while (display.showing()) usleep(100);
    _exit(0);
}
static void producer() {
    alarm(12);
    setenv("IDROID_DISPLAY_DIRECT", "1", 1);
    DisplayOut display(log_line);
    assert(display.start(W, H, "/unused/libidroidrelay.so"));
    for (int n = 0; n < 2000 && !display.showing(); ++n) usleep(1000);
    assert(display.showing());
    if (compose) compose_frames(display);
    auto sink = display.ahb_sink();
    assert(sink.present);
    AHardwareBuffer* ring[2]{};
    AHardwareBuffer_Desc d{};
    d.width = W; d.height = H; d.layers = 1;
    d.format = AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM;
    d.usage = AHARDWAREBUFFER_USAGE_GPU_FRAMEBUFFER | (gpu_only ? 0ULL : AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN) |
              AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE;
    for (auto& b : ring) assert(!AHardwareBuffer_allocate(&d, &b));
    Target targets[2];
    for (unsigned i = 0; i < 2; ++i) targets[i].attach(ring[i]);
    for (unsigned i = 0; i < count; ++i) {
        if (i == 32) {
            while (returned.load() != i || display.showing()) usleep(100);
            while (!display.showing()) usleep(100);
        }
        if (i == 48) {
            while (!replacements.load() || !display.showing()) usleep(100);
            assert(discarded.load() == 2);
            sink.retire_ring(sink.ctx, ring);
            for (unsigned j = 0; j < 2; ++j) {
                targets[j].drop();
                AHardwareBuffer_release(ring[j]);
                assert(!AHardwareBuffer_allocate(&d, &ring[j]));
                targets[j].attach(ring[j]);
            }
        }
        auto& slot = busy[i % 2];
        while (slot.exchange(true)) usleep(100);
        auto b = ring[i % 2];
        draw(targets[i % 2].fbo, i);
        sink.present(sink.ctx, ring, b, native_fence(), 0, released, &slot);
    }
    while (busy[0].load() || busy[1].load()) usleep(100);
    sink.retire_ring(sink.ctx, ring);
    for (auto& t : targets) t.drop();
    for (auto b : ring) AHardwareBuffer_release(b);
    _exit(returned.load() == count ? 0 : 1);
}
static void tell(int fd, DisplayPacket p) {
    assert(send(fd, &p, sizeof p, MSG_NOSIGNAL) == sizeof p);
}
static void return_frame(int fd, uint32_t seq) {
    DisplayPacket p{kDisplayReleased, seq, kDisplayReleaseFence, 0, 0};
    context();
    glClear(GL_COLOR_BUFFER_BIT);
    int fence = native_fence();
    alignas(cmsghdr) char bytes[CMSG_SPACE(sizeof(int))]{};
    iovec iov{&p, sizeof p};
    msghdr m{};
    m.msg_iov = &iov; m.msg_iovlen = 1;
    m.msg_control = bytes; m.msg_controllen = sizeof bytes;
    auto h = CMSG_FIRSTHDR(&m);
    h->cmsg_level = SOL_SOCKET; h->cmsg_type = SCM_RIGHTS; h->cmsg_len = CMSG_LEN(sizeof(int));
    memcpy(CMSG_DATA(h), &fence, sizeof fence);
    assert(sendmsg(fd, &m, MSG_NOSIGNAL) == sizeof p);
    close(fence);
}

int main(int argc, char** argv) {
    const bool relay = argc == 2;
    const char* driver = getenv("IDROID_VULKAN_DRIVER_NAME");
    async_path = driver && !strcmp(driver, "libvulkan_panfrost.so");
    direct = relay && getenv("TM_DIRECT");
    bridge = direct && getenv("TM_BRIDGE");
    if (bridge && getenv("TM_STRIP")) fprintf(stderr, "verification=strip32x2\n");
    const unsigned relay_count = direct ? (getenv("TM_LONG") ? count : 16u) : 32u;
    compose = relay || getenv("TM_COMPOSE") != nullptr;
    vulkan = compose && getenv("TM_IMPORT") && getenv("TM_POOL") && getenv("TM_VULKAN");
    if (compose) assert(!pipe(cadence));
    gpu_only = compose || getenv("TM_GPU_ONLY") != nullptr;
    alarm(15);
    int server = -1;
    pid_t pid = -1;
    if (!relay) {
        snprintf(endpoint, sizeof endpoint, "tianmen.test.%d", getpid());
        sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        memcpy(addr.sun_path + 1, endpoint, strlen(endpoint));
        server = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
        assert(server >= 0 && !bind(server, reinterpret_cast<sockaddr*>(&addr),
                offsetof(sockaddr_un, sun_path) + 1 + strlen(endpoint)) && !listen(server, 1));
        pid = fork();
        assert(pid >= 0);
        if (!pid) { close(server); if (compose) close(cadence[1]); producer(); _exit(2); }
        if (compose) close(cadence[0]);
    }
    auto done = [](unsigned char n) {
        if (compose && !(n & 1)) assert(write(cadence[1], &n, 1) == 1);
    };
    auto connect_session = [&] {
        int client = accept(server, nullptr, nullptr);
        ucred cred{};
        socklen_t len = sizeof cred;
        assert(client >= 0 && !getsockopt(client, SOL_SOCKET, SO_PEERCRED, &cred, &len));
        assert(cred.pid == pid && cred.uid == geteuid());
        tell(client, {kDisplayShowing, 1, 1, kDisplayVersion, 0});
        return client;
    };
    int fd = relay ? atoi(argv[1]) : connect_session();
    const auto relay_started = std::chrono::steady_clock::now();
    if (relay) tell(fd, {kDisplayShowing, 1, 1, kDisplayVersion, 0});
    std::map<uint64_t, AHardwareBuffer*> cache;
    std::map<unsigned, AHardwareBuffer*> retained;
    std::map<AHardwareBuffer*, Target> imports;
    std::map<uint64_t, unsigned> slot_ids;
    std::map<AHardwareBuffer*, unsigned> output_ids;
    const bool rollover = bridge && getenv("TM_CYCLE_TEST");
    constexpr unsigned panel_capacity = 16; // app/jni/display.c kBuffers
    unsigned slot_uses[panel_capacity]{};
    uint64_t panel_ids[panel_capacity]{};
    unsigned received = 0, evicted = 0, dropped_imports = 0;
    auto verify = [&](AHardwareBuffer* b, unsigned index, bool raw = false, AHardwareBuffer* source = nullptr) {
        auto& input = imports[b];
        if (!input.fbo) input.attach(b);
        glBindFramebuffer(GL_FRAMEBUFFER, input.fbo);
        static uint32_t pixels[N];
        // A 32x2 strip includes three controls and the moving base. Keep
        // full-frame validation as the default and label sparse runs.
        const bool strip = bridge && getenv("TM_STRIP");
        const unsigned width = strip ? 32 : W, height = strip ? 2 : H;
        glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        assert(!glGetError());
        for (unsigned y = 0; y < height; ++y) {
            for (unsigned x = 0; x < width; ++x) {
                uint32_t want = raw ? (0xff000000u | (index<<16) | ((y&255)<<8) | (x&255))
                                    : expected(index, x, y);
                if (pixels[y*width+x] != want) {
                    fprintf(stderr,"mismatch x24=%08x\n",pixels[24]);
                    fprintf(stderr, "mismatch input=%d frame=%u xy=%u,%u got=%08x want=%08x strip=%d\n",
                            raw,index,x,y,pixels[y*width+x],want,strip);
                    if (source) {
                        // No acknowledgement yet: the producer still owes us this input.
                        auto& origin = imports[source];
                        if (!origin.fbo) origin.attach(source);
                        glBindFramebuffer(GL_FRAMEBUFFER, origin.fbo);
                        glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
                        assert(!glGetError());
                        unsigned bad = 0;
                        for (unsigned row = 0; row < H; ++row)
                            for (unsigned col = 0; col < W; ++col)
                                bad += pixels[row*W+col] != (0xff000000u | (index<<16) | ((row&255)<<8) | (col&255));
                        fprintf(stderr, "mismatch source_bad=%u/%u\n", bad, N);
                    }
                    abort();
                }
            }
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    };
    struct Output {
        AHardwareBuffer* buffer{};
        int fence{-1};
        RvgAndroidAhbReleaseFn release{};
        void* ctx{};
    } output, held;
    RvgAndroidAhbSink capture{};
    capture.struct_size = sizeof capture;
    capture.width = W; capture.height = H;
    capture.usage = AHARDWAREBUFFER_USAGE_GPU_FRAMEBUFFER | AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE;
    capture.max_images = 4;
    capture.ctx = &output;
    capture.present = [](void* opaque, const void*, void* buffer, int fence, int64_t,
                         RvgAndroidAhbReleaseFn release, void* ctx) {
        auto& result = *static_cast<Output*>(opaque);
        assert(!result.buffer);
        result = {static_cast<AHardwareBuffer*>(buffer), fence, release, ctx};
    };
    static PlaneRenderer compositor;
    static DisplayOut unused(log_line);
    compositor.capture = &capture;
    compositor.mark_input = getenv("TM_MARK") != nullptr;
    compositor.stage_input = getenv("TM_STAGE") != nullptr;
    // Map external /proc/uptime samples to the host trace. Reject suspend
    // across a run in the analyzer rather than assuming a constant offset.
    auto anchor = [] {
        if (!getenv("TM_CLOCKS")) return;
        timespec a{}, b{}, c{};
        assert(!clock_gettime(CLOCK_MONOTONIC, &a));
        assert(!clock_gettime(CLOCK_BOOTTIME, &b));
        assert(!clock_gettime(CLOCK_MONOTONIC, &c));
        auto ns = [](timespec t) { return t.tv_sec * 1000000000LL + t.tv_nsec; };
        fprintf(stderr, "tmclock %lld %lld %lld\n", ns(a), ns(b), ns(c));
    };
    anchor();
    std::thread warm;
    if (bridge && getenv("TM_WARM")) {
        // Compile and exercise one draw concurrently with the producer.
        // This private output is never sent to the display or counted as a frame.
        warm = std::thread([&] {
            auto begin = std::chrono::steady_clock::now();
            uint32_t pixel = 0xff00ff00;
            idroid::planes::Frame f{};
            // Separate context/shader warm-up from panel-sized allocation.
            const bool tiny = getenv("TM_WARM_TINY") != nullptr;
            f.width = tiny ? 1 : W;
            f.height = tiny ? 1 : H;
            f.count = f.changed = 1;
            f.serial = f.versions[0] = 1;
            f.layers[0] = {{0,1,1,4},{},{0,0,1,1},{0,0,f.width,f.height},0,0,0x52474241,0,1};
            bool busy = false;
            assert(compositor.render(f,&pixel,sizeof pixel,unused,&busy) && !busy);
            assert(output.buffer && output.release);
            if (output.fence >= 0) wait_fence(output.fence);
            output.release(output.ctx, -1, false);
            output = {};
            auto elapsed = std::chrono::steady_clock::now()-begin;
            fprintf(stderr,"warm_us=%lld\n",(long long)std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count());
        });
    }
    auto clear_cache = [&] {
        for (auto& e : cache) {
            if (imports.count(e.second)) imports.at(e.second).drop();
            imports.erase(e.second);
            AHardwareBuffer_release(e.second);
        }
        cache.clear();
    };
    for (unsigned i = 0; i < count;) {
        DisplayPacket p{};
        alignas(cmsghdr) char bytes[CMSG_SPACE(sizeof(int))]{};
        iovec iov{&p, sizeof p};
        msghdr m{};
        m.msg_iov = &iov; m.msg_iovlen = 1;
        m.msg_control = bytes; m.msg_controllen = sizeof bytes;
        assert(recvmsg(fd, &m, MSG_CMSG_CLOEXEC) == sizeof p && !(m.msg_flags & (MSG_TRUNC | MSG_CTRUNC)));
        auto h = CMSG_FIRSTHDR(&m);
        int ready = -1;
        if (p.magic == kDisplayFrame && !async_path) {
            assert(h && h->cmsg_level == SOL_SOCKET && h->cmsg_type == SCM_RIGHTS &&
                   h->cmsg_len == CMSG_LEN(sizeof(int)));
            int acquire;
            memcpy(&acquire, CMSG_DATA(h), sizeof acquire);
            if (bridge && !getenv("TM_WAIT")) ready = acquire; else wait_fence(acquire);
        } else assert(!h);
        uint64_t id = (uint64_t(p.b)<<32) | p.a;
        assert(id);
        if (p.magic == kDisplayBuffer) {
            assert(!cache.count(id) && p.c == W && p.d == H);
            unsigned pos = cache.size();
            if (rollover) {
                // This serialized fixture has already acknowledged every old
                // input. Keep the panel's id % kBuffers replacement policy.
                if (pos == panel_capacity) {
                    pos = id % panel_capacity;
                    auto old = panel_ids[pos];
                    auto b = cache.at(old);
                    if (imports.count(b)) {
                        imports.at(b).drop();
                        imports.erase(b);
                        ++dropped_imports;
                    }
                    AHardwareBuffer_release(b);
                    cache.erase(old);
                    slot_ids.erase(old);
                    slot_uses[pos] = 0;
                    ++evicted;
                }
                assert(pos < panel_capacity);
                panel_ids[pos] = id;
                ++received;
            } else assert(cache.size() < (compose ? 8 : 2));
            AHardwareBuffer* b = nullptr;
            assert(!AHardwareBuffer_recvHandleFromUnixSocket(fd, &b) && b);
            cache.emplace(id, b);
            if (bridge) slot_ids.emplace(id, pos);
            continue;
        }
        assert(p.magic == kDisplayFrame && cache.count(id) && p.c == i+1 && p.d == (kDisplayReleaseFences | (async_path ? 0u : kDisplayAcquireFence)));
        auto b = cache.at(id);
        AHardwareBuffer_Desc d{};
        AHardwareBuffer_describe(b, &d);
        assert(d.width == W && d.height == H && d.layers == 1 && (gpu_only || d.stride >= W) &&
               d.format == AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM);
        if (i == 0) printf("stride=%u cpu_map=%d\n", d.stride, !gpu_only);
        if (!gpu_only) {
            void* ptr = nullptr;
            assert(!AHardwareBuffer_lock(b, AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN, -1, nullptr, &ptr));
            for (unsigned y = 0; y < H; ++y)
                for (unsigned x = 0; x < W; ++x)
                    assert(static_cast<uint32_t*>(ptr)[y*d.stride+x] == (0xff000000 | (i<<16) | ((y&255)<<8) | (x&255)));
            assert(!AHardwareBuffer_unlock(b, nullptr));
        }
        if (bridge) {
            if (getenv("TM_DELAY")) usleep(3000);
            if (getenv("TM_PIXEL") || getenv("TM_BEFORE")) {
                if (ready >= 0) wait_fence(ready);
                ready = -1;
                context();
                if (getenv("TM_PIXEL")) {
                    auto& input = imports[b];
                    if (!input.fbo) input.attach(b);
                    glBindFramebuffer(GL_FRAMEBUFFER, input.fbo);
                    uint32_t pixel = 0;
                    glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, &pixel);
                    assert(!glGetError() && pixel == (0xff000000u | i<<16));
                    glBindFramebuffer(GL_FRAMEBUFFER, 0);
                } else verify(b, i, true);
            }
            // Only overlay pixels live in RAM. A fallback to the black base
            // would fail the independent readback on the first frame.
            static uint32_t ram[N+3]{};
            static idroid::planes::Frame f{};
            f.width = W; f.height = H; f.count = 4;
            f.layers[0] = {{0,W,H,W*4},{},{0,0,W,H},{0,0,W,H},0,0,0x52474241,0,1};
            for (unsigned j=1; j<4; ++j) {
                f.layers[j] = {{(N-1+j)*4,1,1,4},{},{0,0,1,1},{8*(j-1),0,8,8},j,0,0x52474241,0,j+1};
                ram[N-1+j] = j == 3 ? 0x80800000 : 0xff000000 | (255u << (8*(j-1)));
                f.versions[j] = 1;
            }
            f.previous = f.serial++;
            f.swap = f.versions[0] = i+1;
            f.changed = i ? 1 : 15;
            bool busy = false;
            auto start = std::chrono::steady_clock::now();
            if (warm.joinable()) warm.join(); // Include any remaining warm-up in first-frame time.
            auto joined = std::chrono::steady_clock::now();
            // Before acknowledging the first frame, neither producer can recycle it.
            // Repeat the same import with every layer marked dirty.
            if (!i && (getenv("TM_CPU_FIXED") || getenv("TM_VK_FIXED"))) {
                if (ready >= 0) wait_fence(ready);
                ready = -1;
                bool cpu = getenv("TM_CPU_FIXED") != nullptr;
                AHardwareBuffer* fixed = b;
                if (cpu) {
                    auto desc = d;
                    desc.stride = 0;
                    desc.usage |= AHARDWAREBUFFER_USAGE_CPU_WRITE_OFTEN;
                    fixed = nullptr;
                    assert(!AHardwareBuffer_allocate(&desc, &fixed));
                    AHardwareBuffer_describe(fixed, &desc);
                    void* data = nullptr;
                    assert(!AHardwareBuffer_lock(fixed, AHARDWAREBUFFER_USAGE_CPU_WRITE_OFTEN, -1, nullptr, &data));
                    for (unsigned row = 0; row < H; ++row)
                        for (unsigned col = 0; col < W; ++col)
                            static_cast<uint32_t*>(data)[row*desc.stride+col] =
                                0xff000000u | ((row&255)<<8) | (col&255);
                    assert(!AHardwareBuffer_unlock(fixed,nullptr));
                }
                auto frozen = f;
                for (unsigned k = 0; k < 64; ++k) {
                    frozen.previous = k;
                    frozen.serial = frozen.swap = k+1;
                    assert(compositor.render_immutable(frozen,ram,sizeof ram,unused,&busy,fixed) && !busy);
                    assert(output.buffer && output.release);
                    if (output.fence >= 0) wait_fence(output.fence);
                    context();
                    verify(output.buffer,0,false,fixed);
                    output.release(output.ctx,native_fence(),false);
                    output = {};
                }
                fprintf(stderr,"fixed_%s=64 source_usage=%llx\n",cpu ? "cpu" : "vk",(unsigned long long)d.usage);
                if (cpu) AHardwareBuffer_release(fixed);
                start = joined = std::chrono::steady_clock::now();
            }
            assert(compositor.render_immutable(f,ram,sizeof ram,unused,&busy,b,ready) && !busy);
            auto check = [&](unsigned index) {
                auto submitted = std::chrono::steady_clock::now();
                assert(output.buffer && output.release);
                // The GPU wait was queued by render_immutable. Observe the
                // original fence only after submission; do not serialize import.
                if (ready >= 0) wait_fence(ready, false);
                auto acquired = std::chrono::steady_clock::now();
                if (output.fence >= 0) wait_fence(output.fence, false);
                auto finished = std::chrono::steady_clock::now();
                if (getenv("TM_SIGNALS")) {
                    auto in = signal_ns(ready), out = signal_ns(output.fence);
                    auto ns = [](auto t) {
                        return std::chrono::duration_cast<std::chrono::nanoseconds>(t.time_since_epoch()).count();
                    };
                    const unsigned slot = slot_ids.at(id);
                    assert(slot < (rollover ? panel_capacity : 8));
                    const unsigned dst = output_ids.emplace(output.buffer,output_ids.size()).first->second;
                    fprintf(stderr,"slots %u %u %u %u\n", index, slot, ++slot_uses[slot], dst);
                    fprintf(stderr, "signals %u %lld %lld %lld %lld %lld\n", index,
                            (long long)ns(submitted), (long long)in, (long long)ns(acquired),
                            (long long)out, (long long)ns(finished));
                }
                if (ready >= 0) close(ready);
                ready = -1;
                if (output.fence >= 0) close(output.fence);
                output.fence = -1;
                auto dt = finished-start;
                fprintf(stderr,"%s_us=%lld\n",paused ? "paused" : "bridge",(long long)std::chrono::duration_cast<std::chrono::microseconds>(dt).count());
                if (!index) {
                    auto elapsed = std::chrono::steady_clock::now()-relay_started;
                    fprintf(stderr,"startup_us=%lld\n",(long long)std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count());
                }
                std::chrono::steady_clock::duration release_time{};
                context();
                if (!paused && getenv("TM_TWIN")) {
                    // Keep the first output alive. No source readback or producer
                    // acknowledgement before a second import of the same input.
                    Output first = output;
                    output = {};
                    auto again = f;
                    again.changed = 15;
                    assert(compositor.render_immutable(again,ram,sizeof ram,unused,&busy,b) && !busy);
                    assert(output.buffer && output.buffer != first.buffer && output.release);
                    if (output.fence >= 0) wait_fence(output.fence);
                    context();
                    auto sample = [&](AHardwareBuffer* image) {
                        auto& target = imports[image];
                        if (!target.fbo) target.attach(image);
                        glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
                        uint32_t pixel = 0;
                        glReadPixels(24,0,1,1,GL_RGBA,GL_UNSIGNED_BYTE,&pixel);
                        assert(!glGetError());
                        glBindFramebuffer(GL_FRAMEBUFFER, 0);
                        return pixel;
                    };
                    auto one = sample(first.buffer), two = sample(output.buffer);
                    if (one != two || one != expected(index,24,0))
                        fprintf(stderr,"mismatch twin=%u first=%08x second=%08x want=%08x\n",
                                index,one,two,expected(index,24,0));
                    verify(output.buffer,index,false,b);
                    output.release(output.ctx,native_fence(),false);
                    output = first;
                }
                if (!paused && getenv("TM_RAW")) verify(b, index, true);
                if (held.buffer) {
                    assert(held.buffer != output.buffer);
                    verify(held.buffer, index-1);
                    auto before = std::chrono::steady_clock::now();
                    held.release(held.ctx, native_fence(), false);
                    release_time += std::chrono::steady_clock::now()-before;
                    held = {};
                }
                verify(output.buffer, index, false, paused ? nullptr : b);
                if (getenv("TM_HOLD") && index+1 < (relay_count == 16 ? 32u : relay_count))
                    held = output;
                else {
                    auto before = std::chrono::steady_clock::now();
                    output.release(output.ctx, native_fence(), false);
                    release_time += std::chrono::steady_clock::now()-before;
                }
                auto us = [](auto d) { return (long long)std::chrono::duration_cast<std::chrono::microseconds>(d).count(); };
                fprintf(stderr,"parts %u %lld %lld %lld %lld %lld %lld\n", index,
                        us(joined-start), us(submitted-joined), us(acquired-submitted), us(finished-acquired),
                        us(release_time), us(std::chrono::steady_clock::now()-finished-release_time));
                output = {};
            };
            check(i);
            // Keep ownership of the last video buffer through every paused draw.
            if (i == 15 && relay_count == 16) {
                paused = true;
                for (unsigned j = 16; j < 32; ++j) {
                    f.previous = f.serial++;
                    f.swap = f.versions[1] = j+1;
                    f.changed = 2;
                    ram[N] = 0xff000000 | (128+j);
                    joined = start = std::chrono::steady_clock::now();
                    assert(compositor.render(f,ram,sizeof ram,unused,&busy) && !busy);
                    check(j);
                }
                paused = false;
            }
        } else verify(b, i);
        if (relay) {
            return_frame(fd, p.c);
            ++i;
            // Only space initial submissions, after returning the input to the host.
            if (i < 9 && getenv("TM_SPACED")) usleep(50000);
            int ack = open("ack", O_WRONLY | O_APPEND | O_CREAT, 0600);
            assert(ack >= 0 && write(ack, "x", 1) == 1);
            close(ack);
            fprintf(stderr, "verified=%u\n", i);
            if (i == relay_count) {
                anchor();
                if (rollover) {
                    fprintf(stderr, "tmcache %u %u %u %zu\n", received, evicted, dropped_imports, cache.size());
                    assert(received == evicted + cache.size() && cache.size() <= panel_capacity);
                }
                clear_cache();
                pollfd end{fd, POLLIN, 0};
                poll(&end, 1, 5000);
                return 0;
            }
            continue;
        }
        if (i == 46 || i == 47) {
            AHardwareBuffer_acquire(b);
            retained.emplace(i, b);
            if (++i == 48) {
                close(fd); // both images still owned by the receiver
                clear_cache();
                fd = connect_session();
                done(i);
            }
            continue;
        }
        if (i == 0) tell(fd, {kDisplayReleased, 9999, 0, 0, 0}); // unknown
        if (i == 5) usleep(20000);
        if (i != 4) return_frame(fd, p.c);
        if (i == 5) {
            return_frame(fd, p.c); // duplicate
            return_frame(fd, p.c - 1); // older slot last
        }
        if (++i == 32) {
            // Deliberately omit the descriptor promised in this invalid packet.
            tell(fd, {kDisplayReleased, 9999, kDisplayReleaseFence, 0, 0});
            char byte;
            assert(recv(fd, &byte, 1, 0) == 0);
            close(fd);
            assert(cache.size() >= 2);
            clear_cache();
            fd = connect_session();
        }
        if (compose && i == count) tell(fd, {kDisplayShowing, 0, 1, kDisplayVersion, kDisplayShowingHidden});
        done(i);
    }
    close(server);
    int status = 0;
    assert(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && !WEXITSTATUS(status));
    close(fd);
    assert(cache.size() >= 2);
    clear_cache();
    assert(retained.size() == 2);
    for (auto& e : retained) {
        verify(e.second, e.first); // no writes to abandoned images after reconnect
        imports.at(e.second).drop();
        imports.erase(e.second);
        AHardwareBuffer_release(e.second);
    }
    assert(imports.empty());
    puts("DisplayOut: 3 sessions, 64 GPU frames, 62 released, 2 abandoned and intact");
}
