// SPDX-License-Identifier: GPL-3.0-or-later
package dev.tianmen.duo.lab;

import android.app.Activity;
import android.graphics.*;
import android.os.Bundle;
import android.util.Log;
import android.view.*;
import java.io.File;

public final class Gate extends Activity implements SurfaceHolder.Callback, Choreographer.FrameCallback {
    static { System.loadLibrary("tianmen"); }
    private static native int claim(String root);
    private static native void release(int fd);
    private static native long extent(Surface surface);
    private static native boolean checkKernel(int lock, String root, String binary);
    private static final TrialQueue trials = new TrialQueue();
    private final Object ticket = new Object();
    private String kernelStatus;
    private Bitmap tile;
    private java.util.concurrent.CountDownLatch pending;
    private int posted;

    // Worker waits only for submission to the surface, never for physical scanout.
    private boolean present(int[] atlas, int index) {
        Bitmap next = Bitmap.createBitmap(atlas, index * 256, 32, 32, 8, Bitmap.Config.ARGB_8888);
        java.util.concurrent.CountDownLatch receipt = new java.util.concurrent.CountDownLatch(1);
        runOnUiThread(() -> {
            if (!trials.current(ticket) || isFinishing() || isDestroyed()) return;
            pending = receipt;
            tile = next;
            kernelStatus = "共享缓冲  " + (index + 1) + " / 16";
            schedule();
        });
        try { return receipt.await(2, java.util.concurrent.TimeUnit.SECONDS); }
        catch (InterruptedException ex) {
            Thread.currentThread().interrupt();
            return false;
        }
    }
    private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
    private SurfaceHolder holder;
    private int fd = -1;
    private boolean resumed, busy;
    private long start;

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        File root = new File(getNoBackupFilesDir(), "lab");
        if ("dev.tianmen.duo.lab".equals(getPackageName()) && (root.mkdir() || root.isDirectory())) {
            fd = claim(root.getPath());
            if (fd >= 0) {
                int other = claim(root.getPath());
                if (other >= 0) { release(other); release(fd); fd = -1; }
            }
        }
        SurfaceView screen = new SurfaceView(this);
        screen.getHolder().addCallback(this);
        screen.setOnClickListener(v -> {
            if (resumed && !busy && !isFinishing() && !isDestroyed()) beginTrial();
        });
        setContentView(screen);
        beginTrial();
    }

    private void beginTrial() {
        File kernel = new File(getApplicationInfo().nativeLibraryDir, "libtmkernel.so");
        if (fd >= 0 && android.os.Build.VERSION.SDK_INT >= 33 && kernel.isFile()) {
            busy = true;
            posted = 0;
            tile = null;
            kernelStatus = "正在核对内核目录锁";
            schedule();
            File test = new File(getNoBackupFilesDir(), "handoff");
            boolean queued = trials.submit(ticket, () -> {
                runOnUiThread(() -> {
                    if (!trials.current(ticket) || isFinishing() || isDestroyed()) return;
                    kernelStatus = "正在核对内核目录锁";
                    schedule();
                });
                int[] pixels = null;
                try {
                    File trusted = new File(test.getParentFile().getCanonicalFile(), "handoff");
                    String dir = trusted.getAbsolutePath();
                    if (test.mkdir() || test.isDirectory()) {
                        int lock = claim(dir);
                        if (lock >= 0) {
                            try {
                                if (trials.current(ticket) && checkKernel(lock, dir, kernel.getAbsolutePath()) &&
                                        trials.current(ticket))
                                    pixels = GuestTrial.run(trusted, kernel, new File(getApplicationInfo().sourceDir), this::present);
                            } finally {
                                release(lock);
                            }
                        }
                    }
                } catch (java.io.IOException | RuntimeException e) {
                    pixels = null;
                }
                final boolean accepted = pixels != null;
                runOnUiThread(() -> {
                    if (!trials.current(ticket) || isFinishing() || isDestroyed()) return;
                    busy = false;
                    pending = null;
                    if (!accepted) tile = null;
                    kernelStatus = accepted ? "已提交 16 帧，轻触重测" : "检查失败，轻触重试";
                    Log.i("TianmenGate", "kernel=" + accepted + " posted=" + posted);
                    schedule();
                });
            });
            if (queued) kernelStatus = "等待上次任务退出";
        }
    }

    private void schedule() {
        Choreographer clock = Choreographer.getInstance();
        clock.removeFrameCallback(this);
        if (resumed && holder != null) clock.postFrameCallback(this);
    }
    @Override public void onResume() { super.onResume(); resumed = true; start = 0; schedule(); }
    @Override public void onPause() { resumed = false; schedule(); super.onPause(); }
    @Override public void onDestroy() { trials.cancel(ticket); release(fd); fd = -1; super.onDestroy(); }
    public void surfaceCreated(SurfaceHolder h) { holder = h; }
    public void surfaceChanged(SurfaceHolder h, int format, int width, int height) {
        start = 0;
        schedule();
    }
    public void surfaceDestroyed(SurfaceHolder h) { holder = null; schedule(); }

    private void line(Canvas canvas, String text, float y, float size, int color) {
        p.setTextSize(size);
        p.setTextAlign(Paint.Align.CENTER);
        p.setColor(color);
        canvas.drawText(text, 0, y, p);
    }

    public void doFrame(long now) {
        if (!resumed || holder == null || !holder.getSurface().isValid()) return;
        if (start == 0) start = now;
        float t = Math.min(1f, (now-start)/950000000f);
        long size = extent(holder.getSurface());
        Canvas c = holder.lockHardwareCanvas();
        boolean match = (size >>> 32) == c.getWidth() && (int)size == c.getHeight();
        try {
            c.drawColor(0xff030509);
            float unit = Math.min(c.getWidth()/360f, c.getHeight()/480f);
            c.translate(c.getWidth()/2f, c.getHeight()/2f);
            c.scale(unit, unit);
            float open = t*t*(3-2*t);
            for (int sign : new int[]{-1, 1}) {
                c.save();
                c.scale(sign, 1);
                c.translate(open*12, -90);
                p.setShader(new LinearGradient(0,0,64,0,sign>0 ? 0xff75e1d4 : 0xff6abafa,
                        0x00080f18,Shader.TileMode.CLAMP));
                Path leaf = new Path();
                leaf.moveTo(0,-49); leaf.lineTo(64,-25); leaf.lineTo(64,25);
                leaf.lineTo(0,49); leaf.close();
                c.drawPath(leaf,p);
                p.setShader(null);
                c.restore();
            }
            p.setColor(0xffedffff);
            c.drawRect(-1,-141,1,-39,p);
            line(c,"天   门",16,32,0xfff3f7fd);
            line(c,"T I A N M E N    /    0.1.0   DEV 2",44,10,0xff8aa7b7);
            if (tile != null)
                c.drawBitmap(tile, null, new RectF(-64, 51, 64, 83), null);
            if (t == 1) {
                boolean ok = match && fd >= 0;
                line(c,ok ? "独立目录与显示窗口已就绪" : "目录或显示窗口检查未通过",
                        103,14,ok ? 0xff80e2cf : 0xffffab8a);
                line(c,"开发预览  ·  尚未接入 iOS",130,12,0xffa9b4bf);
                if (kernelStatus != null) line(c,kernelStatus,154,12,0xffa9b4bf);
                line(c,"基于 iDroid    /    GPL-3.0-or-later",190,10,0xff8191a0);
            }
        } finally { holder.unlockCanvasAndPost(c); }
        if (pending != null && match && trials.current(ticket)) {
            ++posted;
            pending.countDown();
            pending = null;
        }
        if (t < 1) schedule();
        else Log.i("TianmenGate","root="+(fd>=0)+" window="+match+" size="+
                (size>>>32)+"x"+(int)size);
    }
}
