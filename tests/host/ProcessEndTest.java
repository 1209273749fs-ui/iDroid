// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import java.io.*; import java.nio.file.*; import java.util.*;
/** On Linux, with real processes: only what is seen to have ended has. */
public final class ProcessEndTest {
  static final File P=new File("/proc");
  static long born(long pid) throws Exception { String s=new String(Files.readAllBytes(Paths.get("/proc/"+pid+"/stat"))); return Long.parseLong(s.substring(s.lastIndexOf(')')+2).trim().split(" ")[19]); }
  static void ok(boolean b, String what) { if (!b) throw new AssertionError(what); }
  /** (Process.pid is not in Java 8: the shell says its own number before it becomes the program.) */
  static Process start(String... command) throws Exception {
    List<String> all = new ArrayList<>(Arrays.asList("sh", "-c", "echo $$; exec \"$@\"", "sh"));
    all.addAll(Arrays.asList(command));
    return new ProcessBuilder(all).start();
  }
  static int pid(Process p) throws Exception { return Integer.parseInt(new BufferedReader(new InputStreamReader(p.getInputStream())).readLine()); }
  public static void main(String[] a) throws Exception {
    Process p=start("sleep", "30"); int pid=pid(p); long b=born(pid);
    ok(!ProcessEnd.ended(P,pid,b),"a running one"); ok(ProcessEnd.ended(P,pid,b+1),"another with its number"); ok(!ProcessEnd.ended(P,pid,-1),"start time unknown: runs");
    p.destroyForcibly(); p.waitFor(); ok(ProcessEnd.ended(P,pid,b),"gone"); ok(ProcessEnd.ended(P,pid,-1),"gone, start unknown");
    Process l=start("python3", "-c", "import ctypes, platform, threading, time\n"
            + "threading.Thread(target=time.sleep, args=(20,)).start()\n"
            + "ctypes.CDLL(None).syscall(93 if platform.machine() == 'aarch64' else 60, 0)");  // exit, of the first thread alone
    int lp = pid(l);
    for (int i = 0; i < 100 && !new String(Files.readAllBytes(Paths.get("/proc/" + lp + "/stat"))).contains(") Z "); ++i) Thread.sleep(50);
    ok(new String(Files.readAllBytes(Paths.get("/proc/"+lp+"/stat"))).contains(") Z "),"(first thread is a zombie)"); ok(!ProcessEnd.ended(P,lp,born(lp)),"its other thread runs"); l.destroyForcibly(); l.waitFor();
    Process z=new ProcessBuilder("sh","-c","sleep 0.1 & echo $!; exec sleep 5").start(); int zp=Integer.parseInt(new BufferedReader(new InputStreamReader(z.getInputStream())).readLine()); Thread.sleep(400);
    ok(ProcessEnd.ended(P,zp,born(zp)),"a zombie"); z.destroy();
    File fake=Files.createTempDirectory("pe").toFile(); new File(fake,"7/stat").mkdirs(); ok(!ProcessEnd.ended(fake,7,5),"stat cannot be read: runs");
    Files.delete(new File(fake,"7/stat").toPath()); ok(!ProcessEnd.ended(fake,7,5),"no stat, but there: runs"); Files.delete(new File(fake,"7").toPath()); Files.delete(fake.toPath());
    ProcessEnd.Left f=new ProcessEnd.Left(); ok(!f.any(),"nothing left"); f.add(5,9); ok(f.any()&&!f.harmless(Collections.emptySet()),"first boot refused"); ok(f.harmless(f.killed),"the same: goes on");
    ProcessEnd.Left g=new ProcessEnd.Left(); g.add(6,9); ok(!g.harmless(f.killed),"others: refused"); g=new ProcessEnd.Left(); g.add(5,9); g.unknown=true; ok(!g.harmless(f.killed),"unknown: refused");
    System.out.println("ProcessEndTest passed");
  } }
