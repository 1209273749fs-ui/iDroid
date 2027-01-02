# SPDX-License-Identifier: GPL-3.0-or-later
"""Emit a standalone direct-display fault probe. Compile with -I. -std=c++17.
Run without arguments for Held followed by failed wait, or with combined
for a failed kSwap wait. Counters describe publication, not GPU execution.
"""
import test_gpu_unconfirmed_swap as fixture

source = fixture.held_program(fixture.IOKIT).split('int main()')[0]
stub = 'void wait_failed(uint32_t,const SwapEvent&){}'
assert source.count(stub) == 1
print(source.replace(stub, 'unsigned failed=0; void wait_failed(uint32_t,const SwapEvent&){++failed;}'))
print(r"""
#include <cstdio>
int main(int argc,char**){
 identity::device.panel2_width=1; g_front_on_host=true; separate_ok=true;
 wait_ok=false;
 if(argc==1){
   answer_value=static_cast<uint64_t>(gpulink::SwapResult::Held);
   send(7); assert(shown.size()==1 && view_posts==0);
 }else answer_value=static_cast<uint64_t>(gpulink::SwapResult::WaitFailed);
 send(8);
 assert(failed==1);
 printf("combined=%d wait_calls=%u view_posts=%u published=%d old_signal=%zu pending=%zu holds8=%d\n",argc>1,waits,view_posts,shared_front==8,releases.size(),shown.size(),iosurface::holds[8]);
 wait_ok=true;separate_drawn=true;
 send(9);
 assert(shared_front==9 && iosurface::holds[8]==0 && shown.empty());
 assert(releases.size()==(argc==1?3u:2u));
}
""")
