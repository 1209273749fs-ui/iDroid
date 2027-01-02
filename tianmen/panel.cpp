// SPDX-License-Identifier: GPL-3.0-or-later
// Tianmen's private guest panel. Only the serial guest worker touches GL.
#include <android/native_window_jni.h>
#include <android/surface_control.h>
#include <dlfcn.h>
#include <android/hardware_buffer.h>
#include <reims_vgpu.h>
#include <jni.h>
#include <mutex>
#include <memory>
#include <future>
#include <algorithm>
#include <cstdio>
#include <unistd.h>
#include "swap_images.hpp"

namespace {
struct DisplayOut {
    RvgAndroidAhbSink sink{};
    RvgAndroidAhbSink ahb_sink() const { return sink; }
    bool showing() const { return true; }
    void note_presented(uint32_t, uint64_t, const DisplayColorState&) {}
    void note_drawn(uint32_t) {}
};
}
#include "guest_upload.hpp"
#define TIANMEN_LAB_INPUT 1
#include "plane_renderer.hpp"

namespace {
// Stable across surface generations. A late release only touches its own slot.
PlaneRenderer renderer, vkRenderer;
GuestUpload source;
std::mutex lock;
ASurfaceControl* panel;
jlong generation;
struct Counts { std::atomic<unsigned> returns{}, latched{}; };
std::shared_ptr<Counts> counts;
struct Image {
    AHardwareBuffer *buffer{};
    int ready{-1};
    RvgAndroidAhbReleaseFn release{};
    void* key{};
};
struct Presentation {
    std::shared_ptr<Counts> counts;
    std::promise<bool> latched;
};
struct Receipt { RvgAndroidAhbReleaseFn release; void* key; std::shared_ptr<Counts> stats; };

using Submit = void(*)(ASurfaceTransaction*, ASurfaceControl*, AHardwareBuffer*,
                       int, void*, ASurfaceTransaction_OnBufferRelease);
Submit submit = reinterpret_cast<Submit>(dlsym(RTLD_DEFAULT, "ASurfaceTransaction_setBufferWithRelease"));

void detach() {
    if (!panel) return;
    auto t = ASurfaceTransaction_create();
    ASurfaceTransaction_reparent(t, panel, nullptr);
    ASurfaceTransaction_apply(t);
    ASurfaceTransaction_delete(t);
    ASurfaceControl_release(panel);
    panel = nullptr;
}
}

extern "C" JNIEXPORT jlong JNICALL Java_dev_tianmen_duo_lab_Panel_open(
        JNIEnv* env, jclass, jobject surface) {
    if (!submit) return 0;
    ANativeWindow* win = ANativeWindow_fromSurface(env, surface);
    if (!win) return 0;
    std::lock_guard<std::mutex> hold(lock);
    detach();
    panel = ASurfaceControl_createFromWindow(win, "Tianmen.Guest");
    ANativeWindow_release(win);
    return panel ? ++generation : 0;
}

extern "C" JNIEXPORT void JNICALL Java_dev_tianmen_duo_lab_Panel_close(
        JNIEnv*, jclass, jlong id) {
    std::lock_guard<std::mutex> hold(lock);
    if (id == generation) detach();
}

extern "C" JNIEXPORT jboolean JNICALL Java_dev_tianmen_duo_lab_Panel_draw(
        JNIEnv* env, jclass, jlong id, jobject page, jint frame, jint w, jint h, jboolean vulkan, jboolean full) {
    if (full && (!vulkan || w<64 || h<64 || w>4096 || h>4096 ||
                 int64_t(w)*h>5000000)) return false;
    if (!page || frame < 0 || frame >= 16 || env->GetDirectBufferCapacity(page) != 16384 ||
        w <= 0 || h <= 0 || w > 16384 || h > 16384) return false;
    auto ram = static_cast<const uint8_t*>(env->GetDirectBufferAddress(page));
    if (!ram) return false;
    // Guest owns two alternating slots. GL uploads the signalled one before
    // Java returns its receipt. No GL pixel unpack buffer is bound.
    const uint32_t offset = (frame & 1) * 1024u;
    idroid::planes::Frame f{};
    f.width=512; f.height=160; f.count=4; f.changed=frame ? 2 : 15;
    f.previous=frame;
    f.versions[0]=f.versions[2]=f.versions[3]=1;
    f.versions[1]=frame+1;
    f.serial=f.swap=frame+1;
    f.layers[0]={{2048,1,1,4},{},{0,0,1,1},{0,0,512,160},0,0,0x52474241,0,1};
    f.layers[1]={{offset,32,8,128},{},{0,0,32,8},{0,0,512,128},1,0,0x52474241,0,2};
    f.layers[2]={{2052,1,1,4},{},{0,0,1,1},{0,144,512,8},2,0,0x52474241,0,3};
    f.layers[3]={{2056,1,1,4},{},{0,0,1,1},{0,144,32u*unsigned(frame+1),8},3,0,0x52474241,0,4};
    Image image;
    DisplayOut out;
    auto& sink=out.sink;
    sink.struct_size=sizeof sink; sink.width=f.width; sink.height=f.height; sink.max_images=4;
    sink.usage=AHARDWAREBUFFER_USAGE_GPU_FRAMEBUFFER | AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE |
               AHARDWAREBUFFER_USAGE_COMPOSER_OVERLAY;
    sink.ctx=&image;
    sink.present=[](void* ctx,const void*,void* buf,int fence,int64_t,RvgAndroidAhbReleaseFn cb,void* key) {
        *static_cast<Image*>(ctx)={static_cast<AHardwareBuffer*>(buf),fence,cb,key};
    };
    // A separate cache keeps the ordinary upload path usable even if a
    // foreign image cannot be imported. Always replace the sampled base.
    int ready = -1;
    AHardwareBuffer* input = nullptr;
    if (vulkan) {
        input = source.prepare(ram + offset, ready);
        if (!input) return false;
        f.layers[0]={{offset,32,8,128},{},{0,0,32,8},{0,0,512,128},0,0,0x52474241,0,2};
        f.layers[1]={{2048,1,1,4},{},{0,0,1,1},{0,128,512,32},1,0,0x52474241,0,1};
        f.changed = frame ? 1 : 15;
        f.versions[0]=frame+1;
        f.versions[1]=1;
        if (full) {
            // Scale the guest pattern on GPU. Only the output is panel-sized.
            const unsigned width=w, height=h;
            const unsigned band=std::max(4u,height/32);
            f.width=sink.width=width;
            f.height=sink.height=height;
            for(auto& layer:f.layers) layer.dst[2]=width;
            f.layers[0].dst[3]=height-3*band;
            f.layers[1].dst[1]=height-3*band;
            f.layers[1].dst[3]=3*band;
            for(unsigned j=2;j<4;++j) {
                f.layers[j].dst[1]=height-2*band;
                f.layers[j].dst[3]=band;
            }
            f.layers[3].dst[2]=width*unsigned(frame+1)/16;
        }
        vkRenderer.sampled = GuestUpload::complete;
        vkRenderer.sampled_ctx = &source;
    }
    bool busy=false;
    for (int n=0; n<12; ++n) {
        bool ok = vulkan
            ? vkRenderer.render_immutable(f,ram,16384,out,&busy,input,ready)
            : renderer.render(f,ram,16384,out,&busy);
        if (ok || !busy) break;
        usleep(1000);
    }
    if (ready >= 0) close(ready);
    if (!image.buffer) return false;
    std::unique_lock<std::mutex> hold(lock);
    if (!panel || generation != id) {
        image.release(image.key,image.ready,false);
        return false;
    }
    if (frame == 0 || !counts) counts = std::make_shared<Counts>();
    auto t=ASurfaceTransaction_create();
    float unit=std::min(w/360.f,h/480.f);
    ASurfaceTransaction_setPosition(t,panel,full ? 0 : w*.5f-64*unit,full ? 0 : h*.5f+51*unit);
    ASurfaceTransaction_setScale(t,panel,full ? 1 : unit/4,full ? 1 : unit/4);
    ASurfaceTransaction_setZOrder(t,panel,1);
    ASurfaceTransaction_setEnableBackPressure(t,panel,true);
    ASurfaceTransaction_setVisibility(t,panel,ASURFACE_TRANSACTION_VISIBILITY_SHOW);
    submit(t,panel,image.buffer,image.ready,
        new Receipt{image.release,image.key,counts}, [](void* ctx,int fence) {
            auto r=static_cast<Receipt*>(ctx);
            r->release(r->key,fence,false);
            ++r->stats->returns;
            delete r;
        });
    // Never wait on the UI thread or with the surface lock held. A late
    // callback owns its own promise and cannot satisfy another frame.
    auto completion = new Presentation{counts, {}};
    auto result = completion->latched.get_future();
    ASurfaceTransaction_setOnComplete(t,completion,[](void* ctx,ASurfaceTransactionStats* stats) {
        std::unique_ptr<Presentation> pending(static_cast<Presentation*>(ctx));
        bool accepted = ASurfaceTransactionStats_getLatchTime(stats) > 0;
        if (accepted) ++pending->counts->latched;
        pending->latched.set_value(accepted);
    });
    ASurfaceTransaction_apply(t);
    ASurfaceTransaction_delete(t);
    hold.unlock();
    if (result.wait_for(std::chrono::milliseconds(150)) != std::future_status::ready ||
        !result.get()) return false;
    hold.lock();
    return panel && generation == id;
}
extern "C" JNIEXPORT jlong JNICALL Java_dev_tianmen_duo_lab_Panel_stats(JNIEnv*,jclass) {
    std::lock_guard<std::mutex> hold(lock);
    return counts ? (jlong(counts->latched.load())<<32) | counts->returns.load() : 0;
}
