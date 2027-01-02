# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the empty-layer branch of the actual JNI setter without a compositor."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

SOURCE = Path(__file__).resolve().parents[2] / "app/jni/display.c"
CC = os.environ.get("CC", "cc")

C = r"""
#include <assert.h>
#include <stdatomic.h>
#include <stdlib.h>
typedef int ASurfaceControl, ANativeWindow, ASurfaceTransaction, JNIEnv, jobject, jboolean;
enum { JNI_FALSE, JNI_TRUE, ASURFACE_TRANSACTION_VISIBILITY_SHOW };
static int host, child, window, tx, fault, hosts, children, windows, cursors, posts;
static struct Layer { int *control; int holds; } *g_layer;
static int *g_parent, *g_window, g_parent_owned;
static atomic_int g_layer_number;
static int *from_view(JNIEnv *e, jobject p) {
    (void)e; assert(p); if (fault & 1) return NULL;
    hosts++; return &host;
}
#define dlsym(a,b) from_view
#define ANativeWindow_fromSurface(e,s) ((fault & 2) ? NULL : (windows++, &window))
#define ASurfaceControl_createFromWindow(w,n) ((fault & 4) ? NULL : (hosts++, &host))
#define ASurfaceControl_create(p,n) ((fault & 8) ? NULL : (children++, &child))
#define calloc(n,s) ((fault & 16) ? NULL : calloc(n,s))
static void ASurfaceControl_release(int *p) {
    if (p == &host) { assert(hosts == 1); hosts--; }
    else { assert(p == &child && children == 1); children--; }
}
static void ANativeWindow_release(int *p) { assert(p == &window && windows == 1); windows--; }
#define attach_cursor_image() (++cursors)
#define ASurfaceTransaction_create() (&tx)
#define ASurfaceTransaction_setVisibility(t,p,v) assert((t)==&tx && (p)==&host)
#define ASurfaceTransaction_setZOrder(t,p,z) assert((z)==1)
#define ASurfaceTransaction_apply(t) (++posts)
#define ASurfaceTransaction_delete(t) ((void)(t))
static int attach(int surface, int parent) {
    JNIEnv *env = NULL;
    /*PARENT*/
    /*CHILD*/
    /*RESULT*/
    return attached;
}
int main(void) {
    for (int p=0; p<2; ++p) for (int f=0; f<32; ++f) {
        fault=f;
        assert(!attach(0,p));
        int owned=!p || (f&1);
        int ok=!(f&24) && (!owned || !(f&6));
        assert(attach(1,p)==ok);
        if (!ok) {
            assert(!g_layer && !hosts && !children && !windows && !posts && !cursors);
            assert(!g_layer_number && !g_parent && !g_window);
            fault=0; owned=!p;
            assert(attach(1,p));
        }
        assert(g_parent==&host && g_layer->control==&child && g_layer->holds==1);
        assert(g_parent_owned==owned && windows==owned && posts==owned);
        assert(g_window==(owned ? &window : NULL));
        assert(hosts==1 && children==1 && g_layer_number==1 && cursors==1);
        ASurfaceControl_release(g_layer->control);
        ASurfaceControl_release(g_parent);
        if (g_window) ANativeWindow_release(g_window);
        free(g_layer); g_layer=NULL; g_window=g_parent=NULL;
        g_layer_number=posts=cursors=g_parent_owned=0;
    }
}
"""


def fixture(source):
    setter = source.split("Java_dev_idroid_panel_DisplayLink_setSurface(", 1)[1]
    parent = setter[setter.index("ANativeWindow* new_window"):setter.index("if (g_layer && new_parent)")]
    child = setter[setter.index("if (new_parent) {\n      ASurfaceControl* control"):setter.index("g_rate_set = 0;  // a new layer")]
    result = setter[setter.index("const jboolean attached"):setter.index("pthread_mutex_unlock(&g_lock);")]
    return C.replace("/*PARENT*/", parent).replace("/*CHILD*/", child).replace("/*RESULT*/", result)


class Attach(unittest.TestCase):
    @unittest.skipUnless(shutil.which(CC), "requires C compiler")
    def test_create_failures(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = str(Path(tmp) / "attach")
            subprocess.run([CC, "-std=c11", "-Wall", "-Wextra", "-Werror", "-x", "c",
                            "-", "-o", exe], input=fixture(SOURCE.read_text()), text=True,
                           check=True, timeout=45)
            subprocess.run([exe], check=True, timeout=10)
