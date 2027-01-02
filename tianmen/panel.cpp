// SPDX-License-Identifier: GPL-3.0-or-later
// Tianmen's private guest panel. Only the serial guest worker touches GL.
#include <android/native_window_jni.h>
#include <android/surface_control.h>
#include <dlfcn.h>
#include <android/hardware_buffer.h>
#include <reims_vgpu.h>
#include <jni.h>
#include <mutex>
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
#include "plane_renderer.hpp"

namespace {
// Stable across surface generations. A late release only touches its own slot.
PlaneRenderer renderer;
std::mutex lock;
ASurfaceControl* panel;
jlong generation;
std::atomic<unsigned> returns{}, latched{};
struct Image {
    AHardwareBuffer *buffer{};
    int ready{-1};
    RvgAndroidAhbReleaseFn release{};
    void* key{};
};
struct Receipt { RvgAndroidAhbReleaseFn release; void* key; };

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
        JNIEnv* env, jclass, jlong id, jintArray atlas, jint frame, jint w, jint h) {
    if (!atlas || frame < 0 || frame >= 16 || env->GetArrayLength(atlas) != 4096 ||
        w <= 0 || h <= 0 || w > 16384 || h > 16384) return false;
    uint32_t ram[259];
    env->GetIntArrayRegion(atlas, frame*256, 256, reinterpret_cast<jint*>(ram));
    if (env->ExceptionCheck()) return false;
    for (int i=0; i<256; ++i) {
        auto x = ram[i];
        ram[i] = (x & 0xff00ff00) | ((x & 255)<<16) | ((x>>16)&255);
    }
    ram[256] = 0xff090503;
    ram[257] = 0xff423120;
    ram[258] = 0xffcfe280;
    idroid::planes::Frame f{};
    f.width=512; f.height=160; f.count=4; f.changed=15;
    f.serial=f.swap=frame+1;
    f.layers[0]={{1024,1,1,4},{},{0,0,1,1},{0,0,512,160},0,0,0x52474241,0,1};
    f.layers[1]={{0,32,8,128},{},{0,0,32,8},{0,0,512,128},1,0,0x52474241,0,2};
    f.layers[2]={{1028,1,1,4},{},{0,0,1,1},{0,144,512,8},2,0,0x52474241,0,3};
    f.layers[3]={{1032,1,1,4},{},{0,0,1,1},{0,144,32u*unsigned(frame+1),8},3,0,0x52474241,0,4};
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
    bool busy=false;
    for (int n=0; n<12; ++n) {
        if (renderer.render(f,ram,sizeof ram,out,&busy)) break;
        if (!busy) return false;
        usleep(1000);
    }
    if (!image.buffer) return false;
    std::lock_guard<std::mutex> hold(lock);
    if (!panel || generation != id) {
        image.release(image.key,image.ready,false);
        return false;
    }
    auto t=ASurfaceTransaction_create();
    float unit=std::min(w/360.f,h/480.f);
    ASurfaceTransaction_setPosition(t,panel,w*.5f-64*unit,h*.5f+51*unit);
    ASurfaceTransaction_setScale(t,panel,unit/4,unit/4);
    ASurfaceTransaction_setZOrder(t,panel,1);
    ASurfaceTransaction_setEnableBackPressure(t,panel,true);
    ASurfaceTransaction_setVisibility(t,panel,ASURFACE_TRANSACTION_VISIBILITY_SHOW);
    submit(t,panel,image.buffer,image.ready,
        new Receipt{image.release,image.key}, [](void* ctx,int fence) {
            auto r=static_cast<Receipt*>(ctx);
            r->release(r->key,fence,false);
            delete r;
            ++returns;
        });
    ASurfaceTransaction_setOnComplete(t,nullptr,[](void*,ASurfaceTransactionStats* stats) {
        if (ASurfaceTransactionStats_getLatchTime(stats)>0) ++latched;
    });
    ASurfaceTransaction_apply(t);
    ASurfaceTransaction_delete(t);
    return true;
}
extern "C" JNIEXPORT jlong JNICALL Java_dev_tianmen_duo_lab_Panel_stats(JNIEnv*,jclass) {
    return (jlong(latched.load())<<32) | returns.load();
}
