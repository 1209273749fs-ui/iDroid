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
static void paint(uint32_t* dest,size_t count,const void* ctx) {
    const unsigned i=*static_cast<const unsigned*>(ctx);
    std::fill_n(dest,count,0xff224400u+i);
    dest[count-1]=0xffab1200u+i;
}
int main(int argc,char**) {
    using namespace std::chrono;
    using Clock=steady_clock;
    auto start=Clock::now();
    std::vector<long> times;
    unsigned width=argc==1?1182:2364, height=argc==1?836:1672;
    for (unsigned i=0;i<256;++i) {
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
#ifdef TM_DIRECT
        auto input=pool.produce(&i,fd,paint);
#else
        auto input=pool.prepare(pixels,fd);
#endif
        if(!input) {printf("prepare failed %u\n",i);return 2;}
        vkRenderer.sampled=decltype(pool)::complete;
        vkRenderer.sampled_ctx=&pool;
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
        for(unsigned y: {0u,32u,47u,48u,64u,96u,112u,H/2,H-1}) {
            for(unsigned x: {0u,W/2,W-1}) {
                auto actual=static_cast<uint32_t*>(data)[d.stride*y+x];
                auto expected=(y==H-1 && x==W-1 ? 0xffab1200u : 0xff224400u)+i;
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
        times.push_back(duration_cast<microseconds>(Clock::now()-tick).count());
        std::this_thread::sleep_until(start+microseconds((i+1)*16667));
    }
    auto cold=times.front();
    std::sort(times.begin()+1,times.end());
    printf("width=%u cold=%ld median=%ld p95=%ld max=%ld late=%td\n",width,cold,times[128],times[243],times.back(),
        std::count_if(times.begin()+1,times.end(),[](long t){return t>16667;}));
}
