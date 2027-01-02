# SPDX-License-Identifier: GPL-3.0-or-later
"""Frame handoff: old or unlatched transactions must not retire the panel bitmap."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


def fixture(source):
    start = source.index("struct Shown {")
    end = source.index("\n}", source.index("static void on_complete(", start)) + 2
    callback = source[start:end]
    hide = source.index("++g_visibility_epoch;" if "++g_visibility_epoch;" in source else "g_hidden = 1;")
    reset = source[hide:source.index("g_color_applied = 0;", hide)]
    stamp = ""
    if "shown->visibility_epoch" in callback:
        stamp = "s.visibility_epoch = g_visibility_epoch;"
        assert source.count("shown->visibility_epoch = g_visibility_epoch;") == 2
        assert "if (!g_layer_shown || timed)" in source
    return r"""
typedef unsigned int uint32_t;
typedef unsigned long long uint64_t;
typedef long long int64_t;
struct Timing { int submitted, acquire; };
struct Layer { int control; };
typedef struct { int64_t latch; } ASurfaceTransactionStats;
static uint32_t g_generation;
static uint64_t g_visibility_epoch;
static int g_on_screen, g_hidden, g_layer_shown, g_lock, g_on_layer_shown;
static int notifications, drops, releases, waits, closed, errors;
static struct Layer *g_layer;
static int ASurfaceTransactionStats_getPreviousReleaseFenceFd(ASurfaceTransactionStats* s,int c){
  (void)s; (void)c; return 42;
}
static int ASurfaceTransactionStats_getPresentFenceFd(ASurfaceTransactionStats* s){ (void)s; return 43; }
static int64_t ASurfaceTransactionStats_getLatchTime(ASurfaceTransactionStats* s){ return s->latch; }
#define pthread_mutex_lock(p) (++*(p))
#define pthread_mutex_unlock(p) (--*(p))
#define free(p) ((void)(p))
static void close(int fd){ if(fd!=43 && fd!=44) ++errors; ++closed; }
static void release_frame(uint32_t gen,uint32_t seq,int fd,int flags){
  if(gen!=7 || seq!=8 || fd!=42 || flags) ++errors;
  ++releases;
}
static void glass_wait(uint32_t gen,uint32_t seq,int64_t latch,int fd,struct Timing timing){
  if(gen!=7 || seq!=9 || latch<=0 || fd!=43 || timing.acquire!=44) ++errors;
  ++waits;
}
static void layer_drop(struct Layer* l){ if(!l || !g_lock) ++errors; ++drops; }
static void tell_java(int method){ (void)method; if(g_lock) ++errors; ++notifications; }
""" + callback + r"""
int run(void){
  int failed=0;
  static struct Layer a={1}, b={2};
  for(unsigned mask=0;mask<256;mask++){
    g_generation=7; g_visibility_epoch=13; g_layer=&a;
    g_on_screen=1; g_layer_shown=g_hidden=0;
    notifications=drops=releases=waits=closed=errors=0;
    struct Shown s={.generation=7,.layer=&a,.replaced_seq=8,.seq=9,.timing={1,44},
                    .timed=!!(mask&64),.replaced=!!(mask&128)};
    """ + stamp + r"""
    if(mask&1){ """ + reset + r""" g_hidden=0; }
    if(mask&2) ++g_generation;
    if(mask&4) g_layer=&b;
    if(mask&8) g_on_screen=0;
    if(mask&16) g_hidden=1;
    ASurfaceTransactionStats stats={mask&32 ? 0 : 100};
    on_complete(&s,&stats);
    if(notifications!=!(mask&63) || g_layer_shown!=!(mask&63) ||
       releases!=!!(mask&128) || drops!=1 || waits!=((mask&96)==64) ||
       closed!=2*((mask&96)==96) || errors || g_lock) ++failed;
  }
  // An old completion after re-show and a replaced first submission
  // cannot clear the fallback; the first real latch notifies exactly once.
  g_generation=7; g_visibility_epoch=13; g_layer=&a;
  g_on_screen=1; g_layer_shown=g_hidden=0;
  notifications=drops=errors=0;
  for(int i=0;i<4;i++){
    struct Shown s={.generation=7,.layer=&a};
    """ + stamp + r"""
    if(i==0){ """ + reset + r""" g_hidden=0; }
    ASurfaceTransactionStats stats={i==1 ? 0 : 100};
    on_complete(&s,&stats);
    if(notifications!=(i>=2) || g_layer_shown!=(i>=2) || drops!=i+1 || errors) ++failed;
  }
  return failed;
}
int main(void){return run()!=0;}
"""


class DisplayVisibility(unittest.TestCase):
    @unittest.skipUnless(shutil.which(os.environ.get("CC", "cc")), "requires C compiler")
    def test_completion(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "visibility"
            subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
                            "-x", "c", "-", "-o", str(exe)], input=fixture((ROOT / "app/jni/display.c").read_text()),
                           text=True, check=True, timeout=60)
            subprocess.run([str(exe)], check=True, timeout=10)


if __name__ == "__main__":
    unittest.main()
