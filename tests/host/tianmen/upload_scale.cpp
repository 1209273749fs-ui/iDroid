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
#ifdef TM_MAPPED
static SizedUpload<W,H,true> pool;
#else
static SizedUpload<W,H> pool;
#endif
static uint32_t pixels[N+3];
int main(int argc,char**) {
    using namespace std::chrono;
    using Clock=steady_clock;
    auto start=Clock::now();
    std::vector<long> times;
    unsigned width=argc==1?1182:2364, height=argc==1?836:1672;
    for (unsigned i=0;i<256;++i) {
        auto tick=Clock::now();
        std::fill_n(pixels,N,0xff224400u+i);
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
        sink.ctx=&image;
        sink.present=[](void* ctx,const void*,void* buf,int fence,int64_t,RvgAndroidAhbReleaseFn cb,void* key) {
            *static_cast<Image*>(ctx)={static_cast<AHardwareBuffer*>(buf),fence,cb,key};
        };
        int fd=-1;
        auto input=pool.prepare(pixels,fd);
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
        image.release(image.key,-1,false);
        times.push_back(duration_cast<microseconds>(Clock::now()-tick).count());
        std::this_thread::sleep_until(start+microseconds((i+1)*16667));
    }
    auto cold=times.front();
    std::sort(times.begin()+1,times.end());
    printf("width=%u cold=%ld median=%ld p95=%ld max=%ld late=%td\n",width,cold,times[128],times[243],times.back(),
        std::count_if(times.begin()+1,times.end(),[](long t){return t>16667;}));
}
