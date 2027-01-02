// SPDX-License-Identifier: GPL-3.0-or-later
// Android standalone. Synthetic base with three cached overlays, no display.
#include "../../../tianmen/panel.cpp"
#include <thread>
#include <chrono>


#ifdef TM_NATIVE_INPUT
constexpr unsigned W=2364, H=1672;
#else
constexpr unsigned W=513, H=256;
#endif
constexpr unsigned N=W*H;
#if defined(TM_MAPPED) || defined(TM_DIRECT)
static SizedUpload<W,H,true> pool;
#else
static SizedUpload<W,H> pool;
#endif
static uint32_t pixels[N+3];
#ifdef TM_STALL
static unsigned writes;
#endif
static void paint(uint32_t* dest,size_t count,const void* ctx) {
#ifdef TM_STALL
    ++writes;
#endif
    const unsigned i=*static_cast<const unsigned*>(ctx);
#ifdef TM_VERIFY
    for (size_t k=0;k<count;++k)
        dest[k]=0xff000000u | ((k*7919u + i*104729u) & 0xffffffu);
#else
    std::fill_n(dest,count,0xff224400u+i);
    dest[count-1]=0xffab1200u+i;
#endif
}
#ifdef TM_PEER
#if !defined(TM_DIRECT)
#error TM_PEER requires TM_DIRECT
#endif
#include "upload_peer.hpp"
#endif
int main(int argc,char**) {
    using namespace std::chrono;
    using Clock=steady_clock;
#ifdef TM_STALL
    // No GPU consumer. A silent pipe models a release that never signals
    // at the poll gate. It must never reach the Vulkan semaphore import.
    int ends[2];
    if(pipe(ends)) return 9;
    for(unsigned i=0;i<6;++i) {
        int fd=-1;
        auto buf=pool.produce(&i,fd,paint);
        if(fd>=0) close(fd);
        if(i<4) {
            if(!buf) return 10;
            decltype(pool)::complete(&pool,i==0?ends[0]:-1);
        } else if(buf || writes!=4) return 11;
    }
    close(ends[1]);
    puts("blocked reuse and retry, writes=4");
    return 0;
#endif
    auto start=Clock::now();
    std::vector<long> times;
    unsigned width=argc==1?1182:2364, height=argc==1?836:1672;
#ifdef TM_VERIFY
    width=W; height=H;
    constexpr unsigned frames=64;
#elif defined(TM_LONG)
    constexpr unsigned frames=1536;
#else
    constexpr unsigned frames=256;
#endif
#ifdef TM_PEER
    Peer peer;
    // Standalone argv: full [early | drop receiver | stale release tag].
    bool early=argc==3;
    if(!peer.start(frames,early)) return 12;
#endif
    for (unsigned i=0;i<frames;++i) {
        auto tick=Clock::now();
#ifndef TM_DIRECT
        paint(pixels,N,&i);
#endif
        pixels[N]=0xff112233; pixels[N+1]=0xff334455; pixels[N+2]=0xff556677;
        idroid::planes::Frame f{};
        f.width=width; f.height=height; f.count=4; f.changed=i?1:15;
        f.previous=i; f.serial=f.swap=i+1;
        f.layers[0]={{0,W,H,W*4},{},{0,0,W,H},{0,0,width,height},0,0,0x52474241,0,2};
        f.versions[0]=i+1;
        for(unsigned j=1;j<4;++j) {
            f.versions[j]=1;
            f.layers[j]={{(N+j-1)*4,1,1,4},{},{0,0,1,1},{0,32*j,width,16},j,0,0x52474241,0,j+2};
        }
        Image image;
        DisplayOut out;
        auto& sink=out.sink;
        sink.struct_size=sizeof sink; sink.width=width; sink.height=height; sink.max_images=4;
        sink.usage=AHARDWAREBUFFER_USAGE_GPU_FRAMEBUFFER|AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE;
#ifdef TM_VERIFY
        sink.usage|=AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN;
#endif
        sink.ctx=&image;
        sink.present=[](void* ctx,const void*,void* buf,int fence,int64_t,RvgAndroidAhbReleaseFn cb,void* key) {
            *static_cast<Image*>(ctx)={static_cast<AHardwareBuffer*>(buf),fence,cb,key};
        };
        int fd=-1;
#ifdef TM_PEER
        if(!peer.transfer(true,i,fd)) return 20;
        peer.frame=i;
        peer.returned=false;
        auto input=peer.receive(i);
        if(!input) return 13;
        if(!peer.transfer(false,i,fd)) { AHardwareBuffer_release(input); return 13; }
        if(early && i==8 && !peer.finish()) return 14;
        if(argc==4 && i==8) {
            if(fd>=0) close(fd);
            AHardwareBuffer_release(input);
            close(peer.sock);
            peer.sock=-1;
            if(!peer.finish(22)) return 18;
            puts("consumer disconnected; producer rejected missing release");
            return 0;
        }
        peer.stale=argc==5 && i==8;
        vkRenderer.sampled=Peer::release;
        vkRenderer.sampled_ctx=&peer;
#else
#ifdef TM_DIRECT
        auto input=pool.produce(&i,fd,paint);
#else
        auto input=pool.prepare(pixels,fd);
#endif
        if(!input) {printf("prepare failed %u\n",i);return 2;}
        vkRenderer.sampled=decltype(pool)::complete;
        vkRenderer.sampled_ctx=&pool;
#endif
        bool busy=false;
        bool ok=vkRenderer.render_immutable(f,reinterpret_cast<uint8_t*>(pixels),sizeof pixels,out,&busy,input,fd);
        if(fd>=0) close(fd);
        if(!ok || !image.buffer) {printf("render failed %u busy=%d\n",i,busy);return 3;}
        if(image.ready>=0) {
            pollfd p{image.ready,POLLIN,0};
            if (poll(&p,1,500)<=0 || p.revents!=POLLIN) return 4;
            close(image.ready);
        }
#ifdef TM_VERIFY
        if(width!=W || height!=H) return 5;
        AHardwareBuffer_Desc d{};
        AHardwareBuffer_describe(image.buffer,&d);
        void* data=nullptr;
        if(AHardwareBuffer_lock(image.buffer,AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN,-1,nullptr,&data)) return 6;
        for(unsigned y=0;y<H;++y) {
            for(unsigned x=0;x<W;++x) {
                auto actual=static_cast<uint32_t*>(data)[d.stride*y+x];
                auto expected=0xff000000u | (((y*W+x)*7919u+i*104729u)&0xffffffu);
                if(y>=32 && y<112 && y%32<16) expected=pixels[N+y/32-1];
                if(actual!=expected) {
                    printf("frame=%u xy=%u,%u got=%08x want=%08x\n",i,x,y,actual,expected);
                    AHardwareBuffer_unlock(image.buffer,nullptr);
                    return 7;
                }
            }
        }
        if(AHardwareBuffer_unlock(image.buffer,nullptr)) return 8;
#endif
        image.release(image.key,-1,false);
#ifdef TM_PEER
        AHardwareBuffer_release(input);
        if(early && i==8) {
            if(peer.returned) return 15;
            puts("verified final frame after producer exit; release rejected");
            return 0;
        }
        if(!peer.returned) return 16;
        if(peer.stale) {
            if(!peer.finish(22)) return 19;
            puts("producer rejected stale release");
            return 0;
        }
#endif
        times.push_back(duration_cast<microseconds>(Clock::now()-tick).count());
#if defined(TM_LONG) && defined(TM_PEER)
        if(i==63 || (i+1)%256==0) {
            Peer::stats("rx",getpid(),i+1);
            if(i+1<frames) Peer::stats("tx",peer.child,i+1);
        }
#endif
        std::this_thread::sleep_until(start+microseconds((i+1)*16667));
    }
#ifdef TM_PEER
    if(!peer.finish()) return 17;
    peer.clear();
#ifdef TM_LONG
    Peer::stats("clear",getpid(),frames);
#endif
#endif
#ifdef TM_VERIFY
    printf("verified %u x %u frames=%u pixels=%u\n",W,H,frames,N*frames);
#else
    auto cold=times.front();
    std::sort(times.begin()+1,times.end());
    printf("width=%u cold=%ld median=%ld p95=%ld max=%ld late=%td\n",width,cold,times[frames/2],times[((frames-1)*95+99)/100],times.back(),
        std::count_if(times.begin()+1,times.end(),[](long t){return t>16667;}));
#endif
}
