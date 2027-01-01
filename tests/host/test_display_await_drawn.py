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
#include <string.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include "display_link.h"
#define LOGI(...) (fprintf(stderr, __VA_ARGS__), fputc(10, stderr))
static int64_t mono_ns(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec * 1000000000LL + t.tv_nsec;
}
__FUNCTIONS__
static int fd, peer;  // the link's two ends
static uint32_t timed_seq, seq;
static int64_t timed_ns;
// One frame of the listener's loop: `skip` as it was decided, the frame's fence and its time, and
// whether there is a layer to give it to. Whether it was left out.
static int frame_at(int skip, int fence, int64_t not_before_ns, int layer) {
  const struct { uint32_t c; } p = {++seq};
  int64_t t0 = mono_ns();
__FRAME__
  const int had_frame = layer;
  if (had_frame && !skip) {
    __REMEMBER__
  }
  return skip;
}
static int frame(int skip, int fence) { return frame_at(skip, fence, 0, 1); }
static void check(int ok, const char* what) {
  if (!ok) { fprintf(stderr, "FAIL %s\n", what); exit(1); }
}
static int fence(int is_drawn) { return eventfd(is_drawn, 0); }
static int drawing;
static void* draw(void* x) { usleep(30000); check(write(drawing, &(uint64_t){1}, 8) == 8, "signal"); return x; }
static void* fold(void* x) { usleep(30000); atomic_fetch_add(&g_layer_number, 1); return x; }
static void* leave(void* x) { usleep(30000); close(peer); return x; }
static void* queue(void* x) {
  usleep(20000);
  struct DisplayPacket t = {.magic = kDisplayFrameTime, .a = 77, .b = 1234}, f = {.magic = kDisplayFrame, .c = 77};
  check(send(peer, &t, sizeof t, 0) == sizeof t && send(peer, &f, sizeof f, 0) == sizeof f, "queue");
  return draw(x);
}
// How long a frame with `f` takes, in ms, while `meanwhile` happens.
static int left_out;
static double took(void* (*meanwhile)(void*), int f, int64_t not_before_ns) {
  pthread_t t;
  if (meanwhile) pthread_create(&t, NULL, meanwhile, NULL);
  const int64_t from = mono_ns();
  left_out = frame_at(0, f, not_before_ns, 1);
  const double ms = (mono_ns() - from) / 1e6;
  if (meanwhile) pthread_join(t, NULL);
  return ms;
}
static int open_fds(void) {
  int n = 0;
  for (int i = 0; i < 1024; ++i) n += fcntl(i, F_GETFD) >= 0;
  return n;
}
int main(void) {
  int pair[2];
  check(socketpair(AF_UNIX, SOCK_SEQPACKET, 0, pair) == 0, "socketpair");
  fd = pair[0], peer = pair[1];
  const int never = fence(0), done = fence(1), before = open_fds();
  double ms;
  check(took(NULL, never, 0) < 10 && g_drawing < 0, "off until it is asked for: nothing waits, nothing is kept");
  atomic_store(&g_await_drawn, 1);
  check(took(NULL, -1, 0) < 10 && g_drawing < 0, "a frame without a fence is given at once");
  drawing = fence(0);
  check(took(NULL, drawing, 0) < 10 && g_drawing >= 0, "the first frame waits for none");
  ms = took(draw, done, 0);
  check(ms > 20 && ms < 90 && g_waited.waits == 1 && g_waited.over16 == 1 && !g_waited.timeouts, "the next, once it is drawn");
  close(drawing);
  const int held = g_drawing;
  check(frame(1, done) && g_drawing == held, "one that is drawn and has another behind it is left out");
  check(!frame(1, never) && g_waited.kept == 1, "one still being drawn is no backlog");

  // A frame that no layer was there for went to nobody: the next does not wait for it.
  check(took(NULL, done, 0) > 95 && g_waited.timeouts == 1, "a fence that never comes holds the screen 100 ms");
  frame_at(0, never, 0, 0);
  check(g_drawing < 0 && took(NULL, done, 0) < 10, "no wait for a frame that had no layer");
  // The phone is folded: before the next frame, and in the middle of a wait.
  frame(0, never);
  atomic_fetch_add(&g_layer_number, 1);
  check(took(NULL, never, 0) < 10, "no wait for a layer that is gone");
  ms = took(fold, done, 0);
  check(ms > 20 && ms < 70, "a wait ends as the layer goes");

  // Late once the wait is over, with another behind it: left out, and that one's time is kept.
  drawing = fence(0);
  frame(0, drawing);
  timed_seq = 0, timed_ns = 0;
  took(queue, done, mono_ns() + 5000000);
  check(left_out && g_waited.late == 1 && timed_seq == 77 && timed_ns == 1234, "late after the wait");
  check(next_is_frame(fd), "the frame behind it is still there");
  close(drawing);
  // The same with none drawn yet: it is the next there is to show. Nothing behind it: shown, late or not.
  drawing = fence(0);
  frame(0, drawing);
  took(draw, never, mono_ns() + 5000000);
  check(!left_out, "one that is not drawn is given though it is late");
  check(!frame_at(0, done, mono_ns() + 200000000, 1), "one that is not late is given");
  close(drawing);

  // A GPU that does not answer is waited for three times and then left alone for a while.
  g_drawn_timeouts = 0;
  frame(0, never);
  for (int i = 0; i < kDrawingTimeouts; ++i) check(took(NULL, never, 0) > 95, "it waits");
  check(took(NULL, never, 0) < 10 && took(NULL, never, 0) < 10, "and waits no more");
  g_drawn_rest_ns = 0;
  // Three that are apart are not three one after another: the frames between were drawn.
  for (int i = 0; i < kDrawingTimeouts; ++i) {
    frame(0, done);
    check(took(NULL, never, 0) < 10, "a drawn one between");
    check(took(NULL, never, 0) > 95, "it still waits");
  }
  // The rest ends by itself.
  g_drawn_timeouts = 0, g_drawn_rest_ns = mono_ns() + 30000000;
  frame(0, never);
  check(took(NULL, never, 0) < 10, "at rest");
  usleep(40000);
  check(took(NULL, done, 0) > 95, "and not for good");
  // A bad descriptor is no wait and no picture drawn.
  check(fence_state(1000, 0) == kFenceFailed && fence_state(-1, 0) == kFenceDone &&
            fence_state(never, 0) == kFencePending && fence_state(done, 0) == kFenceDone, "a fence's states");
  // The host ends.
  g_drawn_timeouts = 0;
  frame(0, never);
  ms = took(leave, done, 0);
  check(ms > 20 && ms < 70, "a wait ends with the host");
  atomic_store(&g_await_drawn, 0);
  frame(0, done);
  check(g_drawing < 0 && open_fds() == before - 1, "no descriptor is left");
  puts("await_drawn: OK");
}
'''


class AwaitDrawnTest(unittest.TestCase):
    @unittest.skipUnless(shutil.which(os.environ.get("CC", "cc")), "requires a C compiler")
    def test_frames(self):
        source = (ROOT / "app/jni/display.c").read_text()
        start = source.index("// Listener only: the fence of the frame last given to SurfaceFlinger")
        functions = "\n".join([block(source, "static int next_is_frame("), block(source, "static int peek_next_frame("),
                               source[start:source.index("// Listener only. Neither the UI nor", start)]])
        frame = block(source, "      if (atomic_load_explicit(&g_await_drawn, memory_order_relaxed)) {\n"
                              "        // One the GPU") + " else { forget_drawing(); }"
        at = source.index("      if (had_frame && !skip) {") + len("      if (had_frame && !skip) {")
        remember = source[at:source.index("apply(", at)]
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory)
            (path / "t.c").write_text(NATIVE.replace("__FUNCTIONS__", functions).replace("__FRAME__", frame)
                                       .replace("__REMEMBER__", remember))
            subprocess.run([os.environ.get("CC", "cc"), "-std=gnu11", "-O1", "-Wall", "-Wextra", "-Werror",
                            "-pthread", "-I", str(ROOT / "kernel"), str(path / "t.c"), "-o", str(path / "t")], check=True, timeout=60)
            subprocess.run([str(path / "t")], check=True, timeout=20)


if __name__ == "__main__":
    unittest.main()
