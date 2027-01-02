# SPDX-License-Identifier: GPL-3.0-or-later
"""Replay the actual synchronized DisplayLink setters with a recording JNI boundary."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
PANEL = ROOT / 'app/src/dev/idroid/panel'


def harness(source):
    start = source.index('    static synchronized void surface(PanelView view, SurfaceView target')
    end = source.index('    /** Hardware cursor', start)
    fields = source[source.index('    private static volatile PanelView owner;'):
                    source.index('    /** Whether this device has it.')]
    methods = source[start:end]
    return r"""
public class Replay {
    static class Surface { boolean valid=true; boolean isValid(){return valid;} }
    static class SurfaceControl { boolean isValid(){return true;} }
    static class SurfaceView { SurfaceControl getSurfaceControl(){return null;} }
    static class PanelView extends SurfaceView {}
    static class Build { static class VERSION { static int SDK_INT=34; } }
    static class WatchActivity { static boolean companion; }
    static final boolean LOADED=true;
    static int width, cases, errors;
    static float opacity;
    static boolean powered;
    static int attempts;
    static boolean fail;
    static boolean setSurface(Surface s, SurfaceControl p, boolean c){
        ++attempts;
        return s!=null && !fail;
    }
    static void setAlpha(float a){opacity=a;}
    static void setPanel(int l,int t,int w,int h,int q,boolean on){width=w; powered=on;}
""" + fields + methods + r"""
    static PanelView v=new PanelView();
    static void run(int[] path){
        surface(v,v,null);
        surface(v,v,new Surface());
        opacity=-1; width=-1; powered=false;
        for(int step:path){
            switch(step){
                case 0: alpha(v,1L,0f); break;
                case 1: panel(v,1L,0,0,0,0,0,false); break;
                case 2: alpha(v,2L,0.5f); break;
                case 3: panel(v,2L,0,0,2364,1672,0,true); break;
                case 4: alpha(v,3L,1f); break;
            }
        }
        ++cases;
        if(opacity!=1f || width!=2364 || !powered) ++errors;
    }
    static void visit(int[] path,int at,int used){
        if(at==path.length){run(path);return;}
        for(int i=0;i<path.length;i++){
            if((used&(1<<i))!=0) continue;
            if((i==1 || i==3) && (used&(1<<(i-1)))==0) continue;
            path[at]=i;
            visit(path,at+1,used|(1<<i));
        }
    }
    public static void main(String[] args){
        Surface s=new Surface();
        surface(v,v,s);
        retryLocal(v,s);
        if(attempts!=1) throw new AssertionError("healthy");
        fail=true;
        surface(v,v,s);
        retryLocal(new PanelView(),s);
        s.valid=false;
        retryLocal(v,s);
        if(attempts!=2) throw new AssertionError("invalid");
        s.valid=true;
        retryLocal(v,s);
        retryLocal(v,s);
        if(attempts!=3) throw new AssertionError("unbounded");
        surface(v,new SurfaceView(),s);
        retryLocal(v,s);
        surface(v,v,s);
        surface(v,v,null);
        retryLocal(v,s);
        if(attempts!=6) throw new AssertionError("external or detached");
        surface(v,v,s);
        fail=false;
        retryLocal(v,s);
        retryLocal(v,s);
        if(attempts!=8 || retryLocalAttach) throw new AssertionError("recovery");
        visit(new int[5],0,0);
        System.out.println("orders="+cases+" wrong="+errors);
        if(cases!=30 || errors!=0) throw new AssertionError("stale panel snapshot");
        PanelView next=new PanelView();
        surface(next,next,new Surface());
        alpha(next,1L,0.25f);
        panel(next,1L,0,0,17,17,0,false);
        surface(v,v,null);
        alpha(v,100L,1f);
        panel(v,100L,0,0,99,99,0,true);
        if(owner!=next || opacity!=0.25f || width!=17 || powered) throw new AssertionError("old owner");
    }
}
"""


class DisplayOrderTest(unittest.TestCase):
    @unittest.skipUnless(shutil.which("java") and shutil.which("javac"), "requires JDK")
    def test_snapshot_order(self):
        source = (PANEL / 'PanelView.java').read_text()
        self.assertIn('if (duo && width > 0 && height > 0) DisplayLink.retryLocal(this, holder.getSurface());', source)
        self.assertEqual(source.count('order = ++layerOrder;'), 2)
        self.assertEqual(source.count('DisplayLink.alpha(this, order,'), 2)
        self.assertIn('DisplayLink.panel(this, order,', source)
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'Replay.java'
            path.write_text(harness((PANEL / 'DisplayLink.java').read_text()))
            subprocess.run(['javac', str(path)], check=True, timeout=30)
            subprocess.run(['java', '-cp', tmp, 'Replay'], check=True, timeout=15)
