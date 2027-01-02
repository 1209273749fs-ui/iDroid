// SPDX-License-Identifier: GPL-3.0-or-later
package dev.tianmen.duo.lab;

import java.io.*;
import java.util.concurrent.*;
import java.util.concurrent.atomic.AtomicBoolean;

public final class Lifecycle {
    static void check(boolean value) { if (!value) throw new AssertionError(); }
    static class Delayed extends Process {
        final CountDownLatch waiting = new CountDownLatch(1), kill = new CountDownLatch(1),
                exit = new CountDownLatch(1), reaping = new CountDownLatch(1);
        boolean timeout;
        volatile Thread worker;
        public OutputStream getOutputStream() { throw new AssertionError(); }
        public InputStream getInputStream() { throw new AssertionError(); }
        public InputStream getErrorStream() { throw new AssertionError(); }
        public boolean waitFor(long time, TimeUnit unit) throws InterruptedException {
            worker = Thread.currentThread();
            waiting.countDown();
            return !timeout && exit.await(time, unit);
        }
        public int waitFor() throws InterruptedException {
            reaping.countDown();
            exit.await();
            return 42;
        }
        public int exitValue() { check(exit.getCount() == 0); return 42; }
        public void destroy() { kill.countDown(); }
    }

    static void run(boolean timeout) throws Exception {
        TrialQueue queue = new TrialQueue();
        Object first = new Object(), skipped = new Object(), last = new Object();
        Delayed child = new Delayed();
        child.timeout = timeout;
        AtomicBoolean released = new AtomicBoolean(), stale = new AtomicBoolean();
        CountDownLatch next = new CountDownLatch(1);
        try {
            check(!queue.submit(first, () -> {
                check(!GuestTrial.await(child, 42));
                check(child.exit.getCount() == 0);
                if (!timeout) check(Thread.currentThread().isInterrupted());
                released.set(true);
            }));
            check(child.waiting.await(2, TimeUnit.SECONDS));
            if (!timeout) queue.cancel(first);
            check(child.kill.await(2, TimeUnit.SECONDS));
            check(child.reaping.await(2, TimeUnit.SECONDS));
            check(queue.submit(skipped, () -> stale.set(true)));
            check(queue.submit(last, () -> {
                check(released.get() && !Thread.currentThread().isInterrupted());
                next.countDown();
            }));
            queue.cancel(first);
            check(!queue.current(first) && !queue.current(skipped) && queue.current(last));
            child.worker.interrupt();
            check(!next.await(50, TimeUnit.MILLISECONDS) && !released.get());
            child.exit.countDown();
            check(next.await(2, TimeUnit.SECONDS) && !stale.get());
        } finally {
            child.exit.countDown();
            queue.shutdown();
        }
    }

    static void testTile() throws IOException {
        byte[] tile = new byte[1024];
        for (int i = 0; i < 256; i++) {
            tile[4*i] = (byte)(i * 8);
            tile[4*i+1] = (byte)((i / 32) * 32);
            tile[4*i+2] = 73;
            tile[4*i+3] = -1;
        }
        check(GuestTrial.decode(new ByteArrayInputStream(tile), 73)[33] == 0xff082049);
        for (int n : new int[]{0, 1023, 1025, 1024}) {
            byte[] bad = java.util.Arrays.copyOf(tile, n);
            if (n == 1024) bad[511] ^= 1;
            try {
                GuestTrial.decode(new ByteArrayInputStream(bad), 73);
                throw new AssertionError("accepted malformed tile");
            } catch (IOException expected) { }
        }
    }

    public static void main(String[] args) throws Exception {
        testTile();
        for (int n = 0; n < 10; n++) { run(false); run(true); }
        System.out.println("20 cancellation/timeout/recreation cycles OK");
    }
}
