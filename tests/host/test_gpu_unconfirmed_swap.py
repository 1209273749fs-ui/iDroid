# SPDX-License-Identifier: GPL-3.0-or-later
"""Actual swap reply/IOKit ownership and Host hide-epoch negative controls."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
GPU = (ROOT / 'kernel/gpu.cpp').read_text()
IOKIT = (ROOT / 'kernel/iokit.cpp').read_text()
HOST = (ROOT / 'gpu/host/gpu-host.cpp').read_text()


def function(source, signature):
    start = source.index(signature)
    opening = source.index('{', start)
    depth, end = 1, opening + 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]


def kernel_program(iokit):
    return (KERNEL_SETUP + function(GPU, 'bool event_wait(uint64_t name,')
            + function(GPU, 'void event_signal(uint64_t name,')
            + function(GPU, 'gpulink::SwapResult swap_surface(') + KERNEL_END
            + function(iokit, 'bool front_lock(hostlink::Picture* out)')
            + function(iokit, 'void front_unlock()')
            + function(iokit, 'void retire_front()')
            + function(iokit, 'bool shared_front_lock(hostlink::Picture* out)')
            + function(iokit, 'bool present(uint32_t swap_id, uint32_t surface_id,')
            + KERNEL_TESTS)


KERNEL_SETUP = r"""
#include <atomic>
#include <cassert>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <map>
#include <mutex>
#include <utility>
#include <vector>
#include "kernel/gpu_link.h"
namespace gpulink=idroid::gpulink;
constexpr int32_t kIOReturnUnsupported=-1,kIOReturnBadArgument=-3;
#define logf(...) ((void)0)
bool frame_info_untold(){return false;}
void frame_info_tell(int,uint32_t,uint64_t,uint64_t){}
int swap_display_of(uint32_t){return 0;}
constexpr int kDisplays=2;
struct Displays{std::atomic<int> shown{0};};
Displays* g_displays=nullptr;
namespace identity {struct Device{unsigned panel2_width=0;}; Device device; Device get(){return device;}}
unsigned panel_width(int){return 2007;}
unsigned panel_height(int){return 2853;}
""" + next(line for line in IOKIT.splitlines() if line.startswith("constexpr uint32_t kSwapWaitMs =")) + r"""

static int32_t answer_status=0;
static uint64_t answer_value=0,answer_out1=0;
static unsigned waits=0,hides=0,view_posts=0,scans=0,scanouts=0;
static bool wait_ok=true,hide_ok=true;
static bool separate_ok=false,separate_drawn=false;
static std::vector<uint64_t> releases;
static std::function<void()> recovery_probe;
namespace hostlink {
struct Picture { unsigned surface=0; };
int g_refresh_hz=120;
void changed(){++scans;}
template<class A,class B> void set_scanout(A,B){++scanouts;}
}
namespace iosurface {
struct Props{};
std::map<unsigned,int> holds;
bool hold(unsigned id,Props*,void** base){++holds[id];*base=nullptr;return true;}
void unhold(unsigned id){assert(holds[id]>0);--holds[id];}
void cpu_reads(unsigned){}
}
namespace gpu {
int32_t display_call(uint32_t op,std::initializer_list<uint64_t> args,uint64_t* out=nullptr,uint64_t* out1=nullptr){
 if(op==gpulink::kEventWait){
  assert(args.size()==3 && args.begin()[2]==kSwapWaitMs);
  ++waits;if(recovery_probe)recovery_probe();return wait_ok?0:-1;
 }
 if(op==gpulink::kEventSignal){
  assert(args.size()==2);
  releases.push_back(args.begin()[1]);return 0;
 }
 assert(args.size()==(identity::device.panel2_width?11u:10u) && args.begin()[8]==17 && args.begin()[9]==123456);
 assert(op==gpulink::kSwap);*out=answer_value;if(out1)*out1=answer_out1;return answer_status;
}
bool present_surface(uint32_t surface,bool* copied=nullptr,uint64_t=0,uint64_t=0,uint32_t=0,uint64_t=0,uint64_t=0,bool* hidden=nullptr,bool=false){
 if(copied)*copied=false;
 if(hidden)*hidden=false;
 if(surface){
  ++view_posts;
  if(copied)*copied=separate_drawn;
  return separate_ok;
 }
 ++hides;if(recovery_probe)recovery_probe();return hide_ok;
}
"""
KERNEL_END = r"""
}
struct SwapEvent{uint64_t name,value;};
struct Swap { uint32_t id=17,surface=7; int display=0; uint64_t queued_ns=0; std::vector<SwapEvent> waits{{1,2}},signals{{3,4}}; };
struct Front{ std::mutex lock; unsigned id=0; hostlink::Picture picture; bool retired=false,missed_scan=false; }g_front;
std::atomic<bool> g_front_on_host{false};
std::atomic<uint32_t> shared_front{0};
auto* g_shared_front=&shared_front;
static bool retire_while_mapping=false;
thread_local uint32_t t_front_read=0;
bool prepare_picture(uint32_t,uint32_t surface,hostlink::Picture* picture){
 if(retire_while_mapping)shared_front=0;
 ++iosurface::holds[surface];picture->surface=surface;return true;
}
void wait_failed(uint32_t,const SwapEvent&){}
#define ILOG(...) ((void)0)
"""
KERNEL_TESTS = r"""
int main(){
 using Result=gpulink::SwapResult;
 unsigned cases=0;
 for(unsigned old:{0u,7u,8u}) for(unsigned kind=0;kind<3;++kind)
 for(bool producer_ok:{false,true}) for(bool hidden:{false,true}){
  g_front.id=old;g_front.picture.surface=old;g_front.retired=g_front.missed_scan=false;
  shared_front=old;
  iosurface::holds.clear();if(old)iosurface::holds[old]=1;
  auto pinned=iosurface::holds;if(old!=7)++pinned[7];
  waits=hides=view_posts=scans=scanouts=0;
  wait_ok=producer_ok;hide_ok=hidden;
  answer_status=kind==0 ? -2 : 0;
  answer_value=kind==0 ? static_cast<uint64_t>(Result::Released) : kind==1 ? 0 : 999;
  unsigned probes=0;
  recovery_probe=[&]{
    ++probes;
    hostlink::Picture picture{};
    const bool exposed=front_lock(&picture);
    if(exposed)front_unlock();
    assert(!exposed && !picture.surface && t_front_read==0 && shared_front==0 &&
           "front must be retired before every recovery RPC");
    assert(iosurface::holds==pinned && "source holds must remain live through recovery RPCs");
    assert(scans==0 && scanouts==0 && view_posts==0);
  };
  Swap swap;
  const bool copied=present(17,7,&swap,true,123456);
  assert(!copied);
  assert(g_front.id==0 && g_front.picture.surface==0 && scans==0 && scanouts==0 &&
         "an unconfirmed source must not become panel scanout");
  assert(waits==1 && hides==1 && probes==2 && view_posts==0);
  for(auto [id,holds]:iosurface::holds){(void)id;assert(holds==0);}
  assert(swap.signals.size()==1);
  recovery_probe={};
  ++cases;
 }
 for(uint64_t value=1;value<=static_cast<uint64_t>(Result::Released);++value){
  answer_status=0;answer_value=value;answer_out1=0;waits=hides=0;
  bool hidden=true;
  assert(gpu::swap_surface(7,0,0,1,2,100,3,4,17,123456,0,&hidden)==static_cast<Result>(value));
  assert(!hidden && waits==0 && hides==0);
 }
 // Combined kSwap Panel with kPresentHidden marks hidden while keeping hostlink::changed() for panel clients.
 {
  g_front.id=8;g_front.picture.surface=8;g_front.retired=g_front.missed_scan=false;
  g_front_on_host.store(true);
  iosurface::holds.clear();iosurface::holds[8]=1;
  waits=hides=view_posts=scans=scanouts=0;
  answer_status=0;answer_value=static_cast<uint64_t>(Result::Panel);answer_out1=gpulink::kPresentHidden;
  Swap swap;
  bool hidden=false;
  assert(!present(17,7,&swap,true,123456,&hidden));
  assert(hidden && !g_front_on_host.load() && scans==1 && view_posts==0);
  // Plain Panel decline (no kPresentHidden) keeps hidden=false and notifies panel link.
  answer_out1=0;
  Swap fallback_swap;
  hidden=true;
  assert(!present(17,7,&fallback_swap,true,123456,&hidden));
  assert(!hidden && !g_front_on_host.load() && scans==2 && view_posts==0);
 }
 answer_status=kIOReturnUnsupported;answer_value=0;answer_out1=0;waits=hides=0;
 assert(gpu::swap_surface(7,0,0,1,2,100,3,4,17,123456,0,nullptr)==Result::Separate);
 assert(waits==0 && hides==0);
 assert(cases==36);
 // A split panel maps its own copy of the front and drops that hold on
 // unlock, including when the compositor retires it during the mapping.
 retire_front();
 hostlink::Picture picture{};
 assert(!shared_front_lock(&picture));
 present(17,9);
 assert(shared_front==9 && iosurface::holds[9]==1);
 assert(shared_front_lock(&picture) && picture.surface==9 && iosurface::holds[9]==2);
 front_unlock();
 assert(iosurface::holds[9]==1);
 retire_while_mapping=true;
 assert(!shared_front_lock(&picture) && !t_front_read && iosurface::holds[9]==1);
 retire_while_mapping=false;
 // A screenshot reader attaches after the GPU has already shown the frame.
 // Its first read must work without the compositor sending a fallback frame.
 for(auto result:{Result::Held,Result::Copied,Result::Released}){
  Swap swap;
  answer_status=0;answer_value=static_cast<uint64_t>(result);
  const auto before=scans;
  present(17,7,&swap,true,123456);
  assert(g_front_on_host && scans==before && "direct display must not request an ordinary copy");
  assert(shared_front_lock(&picture) && picture.surface==7 && "host-presented screenshot missing");
  retire_front();
  assert(iosurface::holds[7]==1 && "screenshot reader keeps its own mapping");
  front_unlock();
  assert(!shared_front_lock(&picture) && iosurface::holds[7]==0);
 }
}
"""
HOST_SETUP = r"""
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <mutex>
#include "kernel/gpu_link.h"
namespace gpulink=idroid::gpulink;
constexpr int32_t kIOReturnUnsupported=-1,kIOReturnSuccess=0;
constexpr unsigned kHiddenPresentWaitMs=100,kHiddenSteadyWaitMs=500;
static unsigned posts=0,shows=0;
struct FrameTrace{};
struct PresentStage{
 explicit PresentStage(FrameTrace*){}
 void locked(){}
 uint64_t posted(uint64_t n){return n;}
};
struct DisplayColorState{};
bool g_frame_hint=false;
struct FrameHint{void notify_resume(){}};
struct Out{
 void resize(uint32_t,uint32_t){}
 bool visible=true;
 bool keep_hidden=false;
 int64_t last_wait_ms=0;
 void hide(){visible=false;}
 bool showing(){return visible;}
 bool wait_until_showing(std::chrono::milliseconds d,bool* still_hidden=nullptr){
  last_wait_ms=d.count();
  if(keep_hidden){if(still_hidden)*still_hidden=true;return false;}
  if(still_hidden)*still_hidden=false;
  visible=true;return true;
 }
 uint64_t display_period_ns(){return 8333333;}
 void note_presented(uint32_t swap,uint64_t target,const DisplayColorState& = {}){assert(swap==17 && target==123456);++shows;}
};
int64_t display_clamp_period_ns(int64_t a,uint64_t){return a;}
struct RgfxPresentSurfaceWait;
struct Host{
 FrameHint frame_hint_;
 Out out;
 Out* display_out_=&out;
 std::mutex present_lock_;
 std::atomic<uint64_t> hide_epoch_{0};
 uint32_t shown_surface_=7,refused_surface_=0;
 DisplayColorState sync_display_color_locked(){return {};}
 void present_none(const char*,uint64_t,FrameTrace*){shown_surface_=0;}
 uint64_t post_present(uint32_t surface){shown_surface_=surface;++posts;return posts;}
"""
HOST_TESTS = r"""
};
int main(){
 Host h;
 const uint64_t old=h.hide_epoch_.load();
 uint64_t copied=0;
 assert(h.present(0,&copied,1,8333333,old,17,123456)==kIOReturnSuccess);
 const unsigned after_hide=posts;
 assert(after_hide==1 && !h.out.visible);
 const auto stale=h.present(7,&copied,1,8333333,old,17,123456);
 assert(stale==kIOReturnUnsupported && posts==after_hide && shows==0 &&
        "pre-hide requests must never re-show the old source");
 assert(h.present(8,&copied,1,8333333,h.hide_epoch_.load(),17,123456)==kIOReturnSuccess);
 assert(posts==after_hide+1 && shows==1);
 // Explicit hidden state reports kPresentHidden; stays at 100 ms unless caller opts in with pace_hidden=true.
 h.out.visible=false; h.out.keep_hidden=true;
 assert(h.present(8,&copied,1,8333333,h.hide_epoch_.load(),17,123456)==kIOReturnUnsupported);
 assert(copied==gpulink::kPresentHidden && h.out.last_wait_ms==kHiddenPresentWaitMs);
 assert(h.present(8,&copied,1,8333333,h.hide_epoch_.load(),17,123456)==kIOReturnUnsupported);
 assert(copied==gpulink::kPresentHidden && h.out.last_wait_ms==kHiddenPresentWaitMs);
 assert(h.present(8,&copied,1,8333333,h.hide_epoch_.load(),17,123456,nullptr,0,nullptr,0,true)==kIOReturnUnsupported);
 assert(copied==gpulink::kPresentHidden && h.out.last_wait_ms==kHiddenSteadyWaitMs);
 h.out.keep_hidden=false;
 assert(h.present(8,&copied,1,8333333,h.hide_epoch_.load(),17,123456,nullptr,0,nullptr,0,true)==kIOReturnSuccess);
}
"""


def host_program(source):
    method = function(source, '  int32_t present(uint32_t surface,')
    # Real lifecycle/pacing/publishing prefix, before copy-wait/reporting machinery.
    end = method.index('    const uint64_t seqno = stage.posted(post_present(surface, signal));')
    prefix = method[:end]
    prefix += ('    stage.posted(post_present(surface));\n    (void)since_ns;\n    (void)render_ms;\n'
               '    (void)signal;\n    return kIOReturnSuccess;\n  }\n')
    return HOST_SETUP + prefix + HOST_TESTS


def held_program(source):
    # Extract the real direct caller and deferred signal handoff, including the
    # decision to combine the next swap. No rendering, clocks or device needed.
    start = source.index('      copied = present(swap.id, swap.surface,')
    call = source[start:source.index('\n    }', start)]
    start = source.index('    // The surfaces of the swap before are off the glass.')
    release = source[start:source.index('    mark_done(swap.seq);', start)]
    return kernel_program(source)[:-len(KERNEL_TESTS)] + r'''
std::atomic<bool> g_display_hidden{false};
std::vector<SwapEvent> shown;
bool rejected[kDisplays]{};
constexpr int disp=0;
void send(unsigned value) {
  Swap swap;
  swap.signals.front().value=value;
  swap.surface=value;
  uint64_t not_before_ns=123456;
  bool hidden=false,copied=false,delivered=true;
''' + call + '\n' + release + r'''
}
int main() {
  assert(kSwapWaitMs==1000);
  g_front_on_host=true;
  separate_ok=true;
  answer_value=static_cast<uint64_t>(gpulink::SwapResult::Held);
  send(7);
  assert(waits==0 && view_posts==0 && releases.empty() && shown.size()==1);
  for(unsigned i=8;i<=9;++i) {
    recovery_probe=[&]{assert(releases.size()==i-8 && "released before producer wait");};
    send(i);
    assert(waits==i-7 && view_posts==i-7 && "held frame requires separate wait");
    assert(releases.size()==i-7 && releases.back()==i-1);
    assert(shown.size()==1 && shown.front().value==i);
  }
  recovery_probe={};
  separate_drawn=true;
  send(10);
  assert(waits==3 && view_posts==3 && shown.empty());
  assert((releases==std::vector<uint64_t>{7,8,9,10}));
  answer_value=static_cast<uint64_t>(gpulink::SwapResult::Released);
  send(11);
  assert(waits==3 && view_posts==3 && releases.size()==4 && shown.empty());
}
'''


def failed_program(source):
    return held_program(source).split('int main()')[0] + r'''
int main() {
  using R=gpulink::SwapResult;
  identity::device.panel2_width=1;
  for(bool combine:{false,true}) for(unsigned prior:{0u,7u,8u}) {
    g_front_on_host=true;
    answer_status=combine?0:kIOReturnUnsupported;
    g_front.id=prior; g_front.picture.surface=prior; shared_front=prior;
    iosurface::holds.clear();
    if(prior) iosurface::holds[prior]=1;
    waits=hides=view_posts=scans=scanouts=0;
    wait_ok=false; separate_ok=true; separate_drawn=true;
    answer_value=static_cast<uint64_t>(R::WaitFailed);
    releases.clear();
    send(7);
    assert(!view_posts && !hides && !scanouts && !scans && !shared_front && !g_front.id &&
           "failed producer must not publish without an earlier pending release");
    assert(waits==unsigned(!combine) && shown.size()==1 && releases.empty());
    assert(!iosurface::holds[7] && !iosurface::holds[8]);
    hostlink::Picture picture{};
    assert(!front_lock(&picture) && !shared_front_lock(&picture));
    wait_ok=true;
    send(8);
    assert(shared_front==8 && view_posts==1 && shown.empty());
    assert((releases==std::vector<uint64_t>{7,8}));
    retire_front();
  }
  g_front_on_host=true;
  wait_ok=false; releases.clear(); view_posts=0;
  for (unsigned i=10;i<310;++i) {
    send(i);
    assert(!view_posts && !shared_front && !iosurface::holds[i]);
    assert(shown.size()==1 && shown.front().value==i && releases.size()==i-10);
    if(i>10) assert(releases.back()==i-1);
  }
  wait_ok=true;
  send(310);
  assert(shown.empty() && releases.size()==301 && releases.back()==310 && !rejected[0]);
  retire_front();
  Swap multi;
  multi.waits.push_back({9,10});
  bool delivered=true; waits=view_posts=0; wait_ok=false;
  assert(!present(17,7,&multi,true,123456,nullptr,false,false,&delivered));
  assert(!delivered && waits==2 && !view_posts && !shared_front && !iosurface::holds[7]);
  for(bool duo:{false,true}) {
    identity::device.panel2_width=duo;
    g_front_on_host=!duo;
    separate_ok=false; separate_drawn=false; view_posts=0;
    delivered=true;
    assert(!present(17,7,&multi,false,123456,nullptr,false,false,&delivered));
    assert(delivered && view_posts==1 && shared_front==7 && !g_front_on_host.load());
    retire_front();
  }
}
'''


def wait_program(source):
    # Replay actual deadline arithmetic without sleeping. The clock starts
    # before the function; the timeout starts only after initial import.
    method = (function(source, 'int32_t traced_display_wait(') + '\n'
              + function(source, 'int32_t display_wait('))
    method = method.replace('std::chrono::steady_clock::now()', 'clock_now()')
    return r'''
#include <algorithm>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <vector>
using namespace std::chrono_literals;
#include "gpu/host/frame_trace.hpp"
using Time = std::chrono::steady_clock::time_point;
constexpr int32_t kIOReturnSuccess=0,kIOReturnAborted=-1,kIOReturnTimeout=-2,kIOReturnNotReady=-3;
struct PeerWatcher { struct Watch { std::atomic<bool> fallback{false},gone{false}; }; };
#include <cstdarg>
#include <cstdio>
#include <string>
bool g_trace_frames=false;
static unsigned clocks=0;
static uint64_t record_now_ns(){return ++clocks;}
static std::string last;
static void say(const char* format,...) {
  char line[256];
  va_list ap;
  va_start(ap,format);
  vsnprintf(line,sizeof line,format,ap);
  va_end(ap);
  last=line;
}
struct Host {
  Time t{};
  Time clock_now() const {return t;}
  std::mutex lock_;
  struct Event { uint64_t value=0; bool display_ready=true; };
  std::map<uint64_t,Event> events_{{1,Event{}}};
  std::vector<int> checks;
  bool disconnected=false;
  bool peer_gone(int) {
    checks.push_back(int(std::chrono::duration_cast<std::chrono::milliseconds>(t.time_since_epoch()).count()));
    return disconnected;
  }
  bool display_event(uint64_t name) {
    if (!events_.count(name)) return false;
    t+=73ms;
    events_.at(name).display_ready=true;
    return true;
  }
  struct Cv {
    std::function<void(Time)> step;
    void wait_until(std::unique_lock<std::mutex>& hold, Time end) {
      assert(hold.owns_lock());
      hold.unlock();
      step(end);
      hold.lock();
    }
  } events_changed_;
''' + method + r'''
};
int main() {
  uint64_t now=0;
  {
    Host probe;
    assert(probe.traced_display_wait(7,nullptr,99,1,1000,&now,false)==kIOReturnNotReady);
    assert(clocks==0 && last.empty());
    g_trace_frames=true;
    assert(probe.traced_display_wait(7,nullptr,99,1,1000,&now,true)==kIOReturnNotReady);
    assert(last=="display-wait: recovery=1 budget_ms=1000 status=-3 ns=1,2,3,4");
    last.clear();
    assert(probe.traced_display_wait(7,nullptr,1,0,1000,&now,false)==kIOReturnSuccess);
    assert(last.empty() && clocks==7);
    assert(probe.traced_display_wait(7,nullptr,1,5,0,&now,false)==kIOReturnTimeout);
    assert(last=="display-wait: recovery=0 budget_ms=0 status=-2 ns=8,9,0,10");
  }
  for(bool fallback:{false,true}) {
    Host h;
    PeerWatcher::Watch peer;
    peer.fallback=fallback;
    h.events_.at(1).display_ready=false;
    h.events_changed_.step=[&](Time until){assert(until>h.t);h.t=until;};
    assert(h.display_wait(7,&peer,1,5,1000,&now)==kIOReturnTimeout);
    assert(h.t==Time{}+1073ms && now==0);
    if (fallback) assert((h.checks==std::vector<int>{273,473,673,873,1073}));
    else assert(h.checks.empty());
    h.events_changed_.step=[&](Time until){
      h.t=until;
      peer.gone=true;
      h.disconnected=true;
    };
    assert(h.display_wait(7,&peer,1,5,1000,&now)==kIOReturnAborted);
    assert(h.t==Time{}+1073ms+(fallback?200ms:1000ms));
  }
  Host h;
  int wakes=0;
  PeerWatcher::Watch peer;
  h.events_changed_.step=[&](Time until){
    assert(until==Time{}+1000ms && ++wakes<=3);
    h.t+=300ms;
    if(wakes==3) h.events_.at(1).value=5;
  };
  assert(h.display_wait(7,&peer,1,5,1000,&now)==kIOReturnSuccess);
  assert(now==5 && h.t==Time{}+900ms);
  assert(h.display_wait(7,&peer,2,1,1000,&now)==kIOReturnNotReady);
  h.events_changed_.step=[&](Time until){h.t=until;h.events_.at(1).value=6;};
  assert(h.display_wait(7,&peer,1,6,1000,&now)==kIOReturnSuccess && now==6);
  h.events_changed_.step=[&](Time until){h.t=until;h.events_.erase(1);};
  assert(h.display_wait(7,&peer,1,7,1000,&now)==kIOReturnAborted);
}
'''


def late_program(source):
    # The completion branch and the timeout bookkeeping are production code.
    # Inject a ring message while the next wait has released the event mutex.
    start = source.index('    const CopyState state = pending->second;')
    end = source.index('    copies_.erase(pending);', start) + len('    copies_.erase(pending);')
    completion = function(source, 'if (h.type == kPresentCopied)')
    prefix = wait_program(source).split('int main()')[0]
    return prefix + r"""
struct CopyHost : Host {
  enum class CopyState { kPending, kDrawn, kRefused };
  std::map<uint64_t,CopyState> copies_;
  std::mutex present_lock_;
  LateCopyTrace late_copies_;
  unsigned wakes=0;
  void finish(uint64_t seqno, FrameTrace* frame) {
    std::lock_guard<std::mutex> hold(present_lock_);
    auto pending=copies_.find(seqno);
    assert(pending!=copies_.end());
""" + source[start:end] + r"""
  }
  void ack(uint64_t seq) {
    constexpr int kPresentCopied=1;
    struct {int type; uint64_t seqno;} h{kPresentCopied,seq};
    bool copied=false;
    auto flush_control=[&]{++wakes;};
    do {
""" + completion + r"""
    } while(false);
  }
};
int main() {
  using State=CopyHost::CopyState;
  constexpr uint64_t old=UINT64_MAX;
  for(bool trace:{false,true}) for(int mode=0;mode<4;++mode) {
    CopyHost h;
    PeerWatcher::Watch peer;
    last.clear(); clocks=0;
    g_trace_frames=trace;
    FrameTrace ledger(say,record_now_ns,"swap",7,0);
    h.copies_[old]=State::kPending;
    h.finish(old,trace?&ledger:nullptr);
    h.copies_[1]=State::kPending;
    const auto before=clocks;
    auto late=[&]{
      h.ack(old);
      assert(h.copies_.at(1)==State::kPending && !h.wakes && h.events_.at(1).value==0);
      assert(trace ? last.find("late-copy: ns=")==0 && clocks==before+1 :
                     last.empty() && clocks==before);
      last.clear();
      h.ack(old);
      assert(last.empty());
    };
    if(mode==0) late();
    h.events_changed_.step=[&](Time end){
      if(mode==1 || mode==2) late();
      if(mode==2) peer.gone=true;
      if(mode==0) h.events_.at(1).value=5;
      h.t=end;
    };
    uint64_t now=0;
    const auto status=h.display_wait(7,&peer,1,5,1000,&now);
    assert(status==(mode==0?kIOReturnSuccess:mode==2?kIOReturnAborted:kIOReturnTimeout));
    if(mode==3) late();
    assert(h.t==Time{}+1000ms);
    h.ack(1);
    assert(h.copies_.at(1)==State::kDrawn && h.wakes==1);
    h.finish(1,trace?&ledger:nullptr);
    h.ack(1);
    assert(last.empty() && h.wakes==1);
  }
  // New host, new ring. Sequence numbers can recur; no old trace may survive.
  {
    CopyHost previous;
    FrameTrace ledger(say,record_now_ns,"swap",7,0);
    previous.copies_[old]=State::kPending;
    previous.finish(old,&ledger);
  }
  CopyHost fresh;
  fresh.ack(old);
  assert(last.empty() && !fresh.wakes);
}
"""


class UnconfirmedSwap(unittest.TestCase):
    def test_late_copy_does_not_complete_next_wait(self):
        self.run_fixture(late_program(HOST))

    def test_display_deadline_after_import_and_peer_loss(self):
        self.run_fixture(wait_program(HOST))

    def test_failed_producer_without_pending_release(self):
        self.run_fixture(failed_program(IOKIT))

    def test_held_swaps_wait_separately_until_copy_recovers(self):
        self.run_fixture(held_program(IOKIT))

    def run_fixture(self, code, negative=None):
        with tempfile.TemporaryDirectory() as temporary:
            binary = str(Path(temporary) / 'swap-ownership')
            subprocess.run([os.environ.get('CXX', 'c++'), '-x', 'c++', '-std=c++17',
                            '-O1', '-g', '-UNDEBUG', '-pthread', '-Wall', '-Wextra', '-Werror',
                            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
                            '-I', str(ROOT), '-', '-o', binary], input=code, text=True,
                           check=True, timeout=90)
            result = subprocess.run([binary], text=True, stdout=subprocess.PIPE,
                                    stderr=subprocess.STDOUT, timeout=15)
            if negative:
                self.assertNotEqual(result.returncode, 0, result.stdout)
                self.assertIn(negative, result.stdout)
            else:
                self.assertEqual(result.returncode, 0, result.stdout)

    def test_restore_uses_private_surface_for_both_planes(self):
        self.run_fixture(r'''
#include "kernel/display_planes.h"
#include <cassert>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
using namespace idroid;
namespace iosurface {
struct Props {
  struct Plane { uint64_t offset; } planes[2]{};
  uint64_t offset = 0, alloc_size = 0;
  unsigned plane_count = 0;
};
uint8_t storage[48];
int refs;
bool allow = true;
int method(int, int, std::string, Props*, std::vector<uint64_t>&, std::vector<uint8_t>& reply) {
  assert(!refs);
  ++refs;
  uint32_t id = 73;
  reply.resize(28);
  memcpy(reply.data()+24, &id, 4);
  return 0;
}
bool hold(uint32_t id, Props* p, void** base) {
  assert(id == 73);
  ++refs;
  p->alloc_size = sizeof storage;
  *base = storage;
  return true;
}
void unhold(uint32_t id) { assert(id == 73 && refs > 0); --refs; }
bool ram_pixels(uint32_t id, uint64_t base, uint64_t n, uint64_t* at) {
  assert(id == 73 && base == reinterpret_cast<uint64_t>(storage) && n == sizeof storage);
  *at = 4096;
  return allow;
}
void cpu_writes(uint32_t id) { assert(id == 73); }
}
struct SwapLayer {
  std::shared_ptr<iosurface::Props> layout;
  std::shared_ptr<std::vector<uint8_t>> snapshot;
};
''' + function(IOKIT, '  static bool restore(const SwapLayer&') + r'''
int main() {
  SwapLayer l{std::make_shared<iosurface::Props>(),
              std::make_shared<std::vector<uint8_t>>(48, 97)};
  l.layout->offset = 3;
  l.layout->planes[0].offset = 4;
  l.layout->planes[1].offset = 32;
  for (unsigned n : {0u, 2u}) {
    l.layout->plane_count = n;
    planes::Layer wire{};
    wire.surface = 11;
    wire.y.at = 777;
    wire.uv.at = 900;
    std::shared_ptr<void> hold;
    assert(restore(l, wire, hold));
    assert(iosurface::refs == 1 && hold.get() == iosurface::storage);
    assert(wire.surface == 73 && wire.y.at == (n ? 4100u : 4099u));
    if (n) assert(wire.uv.at == 4128);
    assert(!memcmp(hold.get(), l.snapshot->data(), 48));
  }
  assert(!iosurface::refs);
  iosurface::allow = false;
  planes::Layer wire{};
  std::shared_ptr<void> hold;
  assert(!restore(l, wire, hold));
  hold.reset();
  assert(!iosurface::refs);
}
''')

    def test_compose_timeout_hidden_and_lost_ack(self):
        self.run_fixture(r'''
#include "kernel/display_planes.h"
#include "kernel/gpu_link.h"
#include <cassert>
#include <vector>
#include <string>
#include <unistd.h>
using namespace idroid;
std::string g_host = "mock";
int g_display_pid, g_display_fd = -1, mode;
int dial() { return dup(1); }
bool exchange(int, gpulink::Request& rq, const void*, gpulink::Reply& rp, std::vector<uint8_t>&) {
  assert(rq.op == gpulink::kCompose);
  if (!mode) return false;
  rp.scalars_out = 3;
  rp.out[0] = mode == 1 ? gpulink::kPresentHidden : mode == 2 ? gpulink::kComposeSkip : 0;
  rp.out[1] = mode == 3 ? 8 : 9;
  rp.out[2] = mode == 4 ? 0 : 1;
  if (mode == 5) rp.scalars_out = 0;
  if (mode >= 8) {
    rp.result = 1;
    rp.scalars_out = 2;
    rp.out[0] = gpulink::kComposeCooling;
    rp.out[1] = mode == 8 ? 16000 : 16001;
  }
  if (mode == 6) { rp.result = 1; rp.scalars_out = 1; rp.out[0] = gpulink::kComposeSkip; }
  return true;
}
''' + function(GPU, 'bool compose(const planes::Frame&') + r'''
int main() {
  planes::Frame f{};
  f.serial = 9;
  f.count = 1;
  for (mode = 0; mode <= 9; ++mode) {
    unsigned cooling = 0;
    bool hidden = false, skip = false;
    assert(compose(f, &hidden, &skip, &cooling) == (mode == 1 || mode == 2 || mode == 7));
    assert(hidden == (mode == 1));
    assert(skip == (mode != 7 && mode != 8));
    assert(cooling == (mode == 8 ? 16000u : 0u));
    if (!mode) assert(g_display_fd == -1);
  }
}
''')

    def test_lost_missing_invalid_reply_never_exposes_source(self):
        self.run_fixture(kernel_program(IOKIT))

    def test_ignoring_unconfirmed_result_exposes_source(self):
        needle = '    if (result == Result::Unconfirmed) {'
        self.assertEqual(IOKIT.count(needle), 1)
        self.run_fixture(kernel_program(IOKIT.replace(needle, '    if (false) {', 1)),
                         negative='an unconfirmed source must not become panel scanout')

    def test_recovery_before_front_retirement_is_detected(self):
        original = function(IOKIT, 'bool present(uint32_t swap_id, uint32_t surface_id,')
        calls = '      gpu::event_wait(w.name, w.value, kSwapWaitMs);\n      gpu::present_surface(0);\n'
        self.assertEqual(original.count(calls), 1)
        late = original.replace(calls, '', 1)
        marker = '      uint32_t old;\n'
        self.assertEqual(late.count(marker), 1)
        late = late.replace(marker, calls + marker, 1)
        self.run_fixture(kernel_program(IOKIT.replace(original, late, 1)),
                         negative='front must be retired before every recovery RPC')

    def test_source_unheld_before_recovery_is_detected(self):
        original = function(IOKIT, 'bool present(uint32_t swap_id, uint32_t surface_id,')
        releases = '      if (old) iosurface::unhold(old);\n      if (changed) iosurface::unhold(surface_id);\n'
        self.assertEqual(original.count(releases), 1)
        early = original.replace(releases, '', 1)
        marker = '      gpu::event_wait(w.name, w.value, kSwapWaitMs);\n'
        self.assertEqual(early.count(marker), 1)
        early = early.replace(marker, releases + marker, 1)
        self.run_fixture(kernel_program(IOKIT.replace(original, early, 1)),
                         negative='source holds must remain live through recovery RPCs')

    def test_host_hides_and_rejects_pre_hide_requests(self):
        self.run_fixture(host_program(HOST))

    def test_missing_epoch_check_re_shows_the_old_source(self):
        needle = 'epoch != hide_epoch_.load(std::memory_order_relaxed) || '
        method = function(HOST, '  int32_t present(uint32_t surface,')
        self.assertEqual(method.count(needle), 1)
        mutant = HOST.replace(method, method.replace(needle, '((void)epoch, false) || ', 1), 1)
        self.run_fixture(host_program(mutant), negative='pre-hide requests must never re-show')


if __name__ == '__main__':
    unittest.main()
