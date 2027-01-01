#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""The panel gives Android a frame only once the GPU has drawn the one before (app/jni/display.c)."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


def block(source, signature):
    start = source.index(signature)
    depth = 0
    for at in range(source.index("{", start), len(source)):
        depth += (source[at] == "{") - (source[at] == "}")
        if not depth:
            return source[start:at + 1]
    raise AssertionError(signature)


NATIVE = r'''
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/eventfd.h>
#include <time.h>
#include <unistd.h>
#define LOGI(...) ((void)0)
static int64_t mono_ns(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec * 1000000000LL + t.tv_nsec;
}
enum { kDrawingMaxMs = 100 };
static int g_drawing = -1;
static atomic_int g_await_drawn = 1;
static int g_drawn_waits, g_drawn_long, g_undrawn_kept;
static int64_t g_drawn_ns, g_drawn_most_ns, g_drawn_told_ns;
__FUNCTIONS__
// One frame of the listener's loop: `skip` as it was decided, the frame's fence. Whether it was skipped.
static int frame(int skip, int fence) {
  const int64_t t0 = mono_ns();
__FRAME__
  return skip;
}
static void check(int ok, const char* what) {
  if (!ok) { fprintf(stderr, "FAIL %s\n", what); exit(1); }
}
static void* draw(void* fd) {
  usleep(30000);
  check(write((int)(intptr_t)fd, &(uint64_t){1}, 8) == 8, "signal");
  return NULL;
}
static int open_fds(void) {
  int n = 0;
  for (int i = 0; i < 64; ++i) n += fcntl(i, F_GETFD) >= 0;
  return n;
}
int main(void) {
  const int before = open_fds();
  int a = eventfd(0, 0), b = eventfd(0, 0), c = eventfd(1, 0);
  int64_t t = mono_ns();
  check(!frame(0, -1) && g_drawing < 0, "a frame without a fence is given at once");
  check(!frame(0, a) && mono_ns() - t < 10000000, "the first frame waits for none");
  pthread_t drawer;
  pthread_create(&drawer, NULL, draw, (void*)(intptr_t)a);
  t = mono_ns();
  check(!frame(0, b), "the second is given");
  t = mono_ns() - t;
  check(t > 20000000 && t < 90000000 && g_drawn_waits == 1 && g_drawn_long == 1, "once the first is drawn");
  pthread_join(drawer, NULL);
  const int held = g_drawing;
  check(frame(1, c) && g_drawing == held, "one that is drawn and has another behind it is left out, and waits for none");
  t = mono_ns();
  check(!frame(1, a = eventfd(0, 0)) && g_undrawn_kept == 1, "one still being drawn is no backlog");
  t = mono_ns() - t;
  check(t > 95000000 && t < 400000000, "a fence that never comes holds the screen 100 ms at most");
  atomic_store(&g_await_drawn, 0);
  t = mono_ns();
  check(frame(1, a) && !frame(0, a) && mono_ns() - t < 10000000, "switched off, nothing waits");
  if (g_drawing >= 0) close(g_drawing);
  check(open_fds() == before + 4, "no descriptor is left");
  puts("await_drawn: OK");
}
'''


class AwaitDrawnTest(unittest.TestCase):
    @unittest.skipUnless(shutil.which(os.environ.get("CC", "cc")), "requires a C compiler")
    def test_frames(self):
        source = (ROOT / "app/jni/display.c").read_text()
        functions = "\n".join(block(source, s) for s in (
            "static int drawn(", "static void await_drawn(", "static void tell_drawn_waits("))
        frame = block(source, "      if (atomic_load_explicit(&g_await_drawn, memory_order_relaxed)) {")
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory)
            (path / "t.c").write_text(NATIVE.replace("__FUNCTIONS__", functions).replace("__FRAME__", frame))
            subprocess.run([os.environ.get("CC", "cc"), "-std=gnu11", "-O1", "-Wall", "-Wextra", "-Werror",
                            "-pthread", str(path / "t.c"), "-o", str(path / "t")], check=True, timeout=60)
            subprocess.run([str(path / "t")], check=True, timeout=20)


if __name__ == "__main__":
    unittest.main()
