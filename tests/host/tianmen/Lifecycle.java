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

    static class Producer extends Process {
        final java.nio.ByteBuffer page = java.nio.ByteBuffer.allocate(16384);
        final byte[] ids = new byte[17];
        int count = 16, ack;
        boolean killed, reaped;
        Producer() {
            for (int i = 0; i < ids.length; ++i) ids[i] = (byte)i;
            fill(0);
            fill(1);
        }
        void fill(int n) {
            page.position((n & 1) * 1024);
            for (int i = 0; i < 256; ++i)
                page.put((byte)(i * 8)).put((byte)((i / 32) * 32))
                        .put((byte)(n * 16)).put((byte)255);
        }
        public InputStream getInputStream() { return new ByteArrayInputStream(ids, 0, count); }
        public InputStream getErrorStream() { throw new AssertionError(); }
        public OutputStream getOutputStream() {
            return new OutputStream() {
                public void write(int n) {
                    check(n == ack++);
                    if (n < 14) fill(n + 2);
                }
            };
        }
        public int waitFor() { reaped = true; return exitValue(); }
        public boolean waitFor(long n, TimeUnit unit) { waitFor(); return true; }
        public int exitValue() {
            if (killed) return 92;
            if (ack < 16) throw new IllegalThreadStateException();
            return 91;
        }
        public void destroy() { killed = true; }
    }

    static void testExchange() throws IOException {
        for (int n = 0; n < 9; ++n) {
            Producer p = new Producer();
            switch (n) {
                case 1: p.ids[9] = 8; break;
                case 2: p.count = 7; break;
                case 3: p.count = 17; break;
                case 4: p.page.put(1026, (byte)0); break;
                case 5: p.page.limit(16383); break;
                case 6: Thread.currentThread().interrupt(); break;
                case 7: p.page.put(1023, (byte)0); break;
            }
            final boolean reject = n == 8;
            int[] result = null;
            try { result = GuestTrial.exchange(p, p.page.asReadOnlyBuffer(), 1000000L,
                    (atlas, index) -> {
                        check(p.ack == index && atlas[index * 256] == (0xff000000 | index * 16));
                        return !reject || index != 6;
                    }); }
            catch (IOException ex) { check(n == 4 || n == 5 || n == 7); }
            check(Thread.interrupted() == (n == 6));
            check(p.reaped && (result != null) == (n == 0));
            check(p.ack == new int[]{16, 9, 7, 16, 1, 0, 0, 0, 6}[n]);
            if (result != null) check(result[256] == 0xff000010 && result[4095] == 0xfff8e0f0);
        }
    }

    public static void main(String[] args) throws Exception {
        testTile();
        testExchange();
        Producer producer = new Producer();
        int[] mapped = GuestTrial.exchange(producer, producer.page.asReadOnlyBuffer(),
                1000000000L, (GuestTrial.Mapped) (page, atlas, i) -> {
                    check(page.isReadOnly() && producer.ack == i);
                    check((page.get((i & 1) * 1024 + 2) & 255) == i * 16);
                    return true;
                });
        check(mapped != null && producer.reaped && producer.ack == 16);
        for (int n = 0; n < 10; n++) { run(false); run(true); }
        System.out.println("20 cancellation/timeout/recreation cycles OK");
    }
}
