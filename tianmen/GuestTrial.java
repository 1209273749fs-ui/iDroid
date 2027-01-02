// SPDX-License-Identifier: GPL-3.0-or-later
package dev.tianmen.duo.lab;

import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.concurrent.TimeUnit;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

// Only the self-contained Mach-O files from this build. No firmware mount,
// external executable selection, shared storage or existing guest directory.
final class GuestTrial {
    private static void extract(ZipFile apk, String asset, Path target) throws IOException {
        ZipEntry e = apk.getEntry("assets/trial/" + asset);
        if (e == null || e.getSize() != 16384) throw new IOException("bad fixture");
        Files.createDirectories(target.getParent());
        try (InputStream stream = apk.getInputStream(e)) {
            if (Files.copy(stream, target) != 16384) throw new IOException("short fixture");
        }
    }

    static boolean await(Process child, int status) {
        boolean interrupted = false;
        try {
            if (child.waitFor(10, TimeUnit.SECONDS)) return child.exitValue() == status;
        } catch (InterruptedException ex) {
            interrupted = true;
        }
        try { child.destroyForcibly(); }
        catch (RuntimeException ignored) { /* Still await exit before cleanup. */ }
        for (;;) {
            try {
                child.waitFor();
                break;
            } catch (InterruptedException ex) {
                interrupted = true;
            }
        }
        if (interrupted) Thread.currentThread().interrupt();
        return false;
    }

    static int[] decode(InputStream stream, int status) throws IOException {
        int[] pixels = new int[32 * 8];
        for (int i = 0; i < pixels.length; ++i) {
            int r = stream.read(), g = stream.read(), b = stream.read(), a = stream.read();
            if (r != (i % 32) * 8 || g != (i / 32) * 32 || b != status || a != 255)
                throw new IOException("bad guest pixel");
            pixels[i] = (a << 24) | (r << 16) | (g << 8) | b;
        }
        if (stream.read() != -1) throw new IOException("extra guest output");
        return pixels;
    }

    static void copySlot(java.nio.ByteBuffer page, int index, int[] atlas) throws IOException {
        if (page.limit() != 16384 || index < 0 || index >= 16)
            throw new IOException("wrong page or index");
        java.nio.ByteBuffer slot = page.duplicate();
        slot.position((index & 1) * 1024);
        for (int i = 0; i < 256; ++i) {
            int r = slot.get() & 255, g = slot.get() & 255, b = slot.get() & 255;
            if (r != (i % 32) * 8 || g != (i / 32) * 32 ||
                    b != index * 16 || slot.get() != -1)
                throw new IOException("bad frame sequence");
            atlas[index * 256 + i] = 0xff000000 | (r << 16) | (g << 8) | b;
        }
    }

    interface Consumer {
        // Only the completed region may be copied. Do not retain the atlas.
        boolean post(int[] atlas, int index) throws IOException;
    }

    interface Mapped extends Consumer {
        // Synchronous read only. Do not retain the mapping beyond this call.
        boolean postPage(java.nio.ByteBuffer page, int[] atlas, int index) throws IOException;
        default boolean post(int[] atlas, int index) { return false; }
    }

    static int[] exchange(Process child, java.nio.ByteBuffer page, long budget,
                          Consumer consumer) throws IOException {
        boolean reaped = false;
        try (InputStream ready = child.getInputStream();
                java.io.OutputStream release = child.getOutputStream()) {
            long start = System.nanoTime();
            int[] atlas = new int[4096];
            for (int i = 0; i < 16; ++i) {
                // One reader. Never block waiting for a missing ready byte.
                while (ready.available() == 0) {
                    if (!child.isAlive() || System.nanoTime() - start >= budget) return null;
                    try { Thread.sleep(1); }
                    catch (InterruptedException ex) {
                        Thread.currentThread().interrupt();
                        return null;
                    }
                }
                if (Thread.currentThread().isInterrupted() || ready.read() != i) return null;
                copySlot(page, i, atlas);
                boolean posted = consumer instanceof Mapped
                        ? ((Mapped) consumer).postPage(page, atlas, i) : consumer.post(atlas, i);
                if (!posted || Thread.currentThread().isInterrupted()) return null;
                release.write(i);
                release.flush();
            }
            boolean ok = await(child, 91);
            reaped = true;
            return ok && ready.read() == -1 ? atlas : null;
        } finally {
            if (!reaped) {
                try { child.destroyForcibly(); }
                finally { await(child, 91); }
            }
        }
    }

    static int[] run(File parent, File kernel, File apkFile, Consumer consumer) throws IOException {
        Path base = Files.createTempDirectory(parent.toPath(), "guest-");
        try (ZipFile apk = new ZipFile(apkFile)) {
            Path root = base.resolve("root");
            Path scratch = Files.createDirectory(base.resolve("scratch"));
            extract(apk, "dyld", root.resolve("usr/lib/dyld"));
            extract(apk, "cache", root.resolve("System/Library/Caches/com.apple.dyld/dyld_shared_cache_arm64e"));

            for (int status : new int[]{42, 73}) {
                String name = "hello" + status;
                extract(apk, name, root.resolve(name));
                ProcessBuilder pb = new ProcessBuilder(kernel.getAbsolutePath(),
                        "--root", root.toString(), "--scratch", scratch.toString(), "/" + name);
                pb.directory(base.toFile());
                pb.environment().clear();
                // Fixed 1 KiB payload fits the Android pipe. Wait with the existing
                // deadline before reading so a stuck writer cannot block cleanup.
                pb.redirectError(new File("/dev/null"));
                if (Thread.currentThread().isInterrupted()) return null;
                Process child = pb.start();
                try (InputStream out = new java.io.BufferedInputStream(child.getInputStream())) {
                    if (!await(child, status)) return null;
                    decode(out, status);
                }
            }
            extract(apk, "sequence", root.resolve("sequence"));
            Path file = Files.createFile(root.resolve("frames"));
            try (java.io.RandomAccessFile buffer = new java.io.RandomAccessFile(file.toFile(), "rw")) {
                buffer.setLength(16384);
                java.nio.ByteBuffer page = buffer.getChannel().map(
                        java.nio.channels.FileChannel.MapMode.READ_ONLY, 0, 16384);
                ProcessBuilder pb = new ProcessBuilder(kernel.getAbsolutePath(),
                        "--root", root.toString(), "--scratch", scratch.toString(), "/sequence");
                pb.directory(base.toFile());
                pb.environment().clear();
                pb.redirectError(new File("/dev/null"));
                if (Thread.currentThread().isInterrupted()) return null;
                return exchange(pb.start(), page, TimeUnit.SECONDS.toNanos(5), consumer);
            }
        } finally {
            // The generated directory is private. Never descend through links.
            Files.walkFileTree(base, new java.nio.file.SimpleFileVisitor<Path>() {
                @Override public java.nio.file.FileVisitResult visitFile(Path p,
                        java.nio.file.attribute.BasicFileAttributes a) throws IOException {
                    Files.delete(p);
                    return java.nio.file.FileVisitResult.CONTINUE;
                }
                @Override public java.nio.file.FileVisitResult postVisitDirectory(Path p,
                        IOException error) throws IOException {
                    if (error != null) throw error;
                    Files.delete(p);
                    return java.nio.file.FileVisitResult.CONTINUE;
                }
            });
        }
    }
}
