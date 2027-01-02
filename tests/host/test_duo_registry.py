# SPDX-License-Identifier: GPL-3.0-or-later
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
JAVA = r"""
package dev.idroid.panel;
import java.io.*;
import java.nio.file.*;
import java.util.function.BooleanSupplier;
class TestRegistry implements DuoRegistry.Service {
    static File regular, system;
    int calls, probes;
    boolean busy, lose, live=true, replace, expire, baseChanged;
    public boolean idle() throws IOException {
        ++probes;
        if (expire) live=false;
        if (baseChanged) stamp(system,10288460,14000);
        if (replace) stamp(regular, 12500992, 4000);
        return !busy;
    }
    public void refresh() throws IOException {
        ++calls;
        if (lose) throw new IOException();
    }
    static void stamp(File f, long size, long t) throws IOException {
        try(RandomAccessFile out=new RandomAccessFile(f,"rw")) {out.setLength(size);}
        if (!f.setLastModified(t)) throw new IOException();
    }
    static void require(boolean ok) { if (!ok) throw new AssertionError(); }
    void run(File root, int mode) throws IOException {
        stamp(regular,12500992,10000);
        stamp(system,10288460,10000);
        DuoRegistry r=DuoRegistry.find(root);
        BooleanSupplier current=()->live;
        require(r.poll(current,this));
        stamp(regular,12402688,11000);
        require(r.poll(current,this) && r.poll(current,this)); // ordinary shrink
        stamp(system,10288460,12000);
        require(r.poll(current,this) && r.poll(current,this)); // stale app store
        stamp(regular,0,13000);
        require(r.poll(current,this) && r.poll(current,this)); // partial write
        stamp(regular,12402688,14000);
        require(r.poll(current,this));
        stamp(regular,12402688,15000);
        require(r.poll(current,this) && calls==0);
        busy=true;
        require(r.poll(current,this) && calls==0);
        busy=mode==5;
        lose=mode==1;
        replace=mode==2;
        expire=mode==6;
        baseChanged=mode==7;
        if(mode==3) live=false;
        if(mode==4) stamp(regular,12500992,16000);
        try { r.poll(current,this); require(!lose); }
        catch(IOException e) { require(lose); }
        if(mode==7) {
            require(calls==0);
            baseChanged=false;
            require(!r.poll(current,this) && calls==1);
            return;
        }
        for(int i=0;i<5;i++) r.poll(current,this);
        require(calls==(mode<=1 ? 1 : 0));
        if(mode==5) require(probes==3);
    }
    public static void main(String[] args) throws Exception {
        File root=new File(args[0]).getCanonicalFile();
        File dir=new File(root,"private/var/mobile/Containers/Data/InternalDaemon/A/Library/Caches");
        require(dir.mkdirs());
        regular=new File(dir,"com.apple.LaunchServices-1.csstore");
        system=new File(dir,"SystemDataOnly-"+regular.getName());
        require(DuoRegistry.find(root)==null);
        for(int i=0;i<8;i++) new TestRegistry().run(root,i);
        stamp(new File(dir,"com.apple.LaunchServices-2.csstore"),100,10000);
        stamp(new File(dir,"SystemDataOnly-com.apple.LaunchServices-2.csstore"),100,10000);
        require(DuoRegistry.find(root)==null);
    }
}
"""


class RegistryTest(unittest.TestCase):
    @unittest.skipUnless(shutil.which("javac") and shutil.which("java"), "requires JDK")
    def test_rebuild(self):
        src = (ROOT / "app/src/dev/idroid/panel/DuoRegistry.java").read_text()
        policy = src[:src.index("    static void watch(")] + "}\n"
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            (path / "DuoRegistry.java").write_text(policy)
            (path / "TestRegistry.java").write_text(JAVA)
            subprocess.run(["javac", "-d", tmp, "DuoRegistry.java", "TestRegistry.java"],
                           check=True, cwd=tmp, timeout=45)
            subprocess.run(["java", "-cp", tmp, "dev.idroid.panel.TestRegistry", tmp],
                           check=True, timeout=20)
