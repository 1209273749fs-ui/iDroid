// SPDX-License-Identifier: GPL-3.0-or-later

// Host test of kernel/plane_probe.h: what --planes counts.
#include <cstdio>

#include "../../kernel/plane_probe.h"

static int failures = 0;
static void check(bool ok, const char* what) {
  printf("%s %s\n", ok ? "ok" : "FAIL", what);
  failures += !ok;
}

int main() {
  using namespace idroid;
  check(detach_result("2027-01-01 x backboardd[30:1] [Server] Surface ID:0x12 format:BGRA detach result: Too small\n") ==
            "Too small",
        "a result is its name alone");
  check(detach_result("Failed to detach surface code: a b ") == "a b", "the spaces after it go");
  check(detach_result("ClearUI detach fail: reason=c blocker=\"d\"") == "c blocker=", "up to the quoted blocker");
  check(detach_result("entering flipbook, disallowing detaching").empty(), "another message has none");
  check(detach_result("detach result: ").empty(), "nor has an empty one");

  NameCounts counts;
  char line[200];
  counts.take(line, sizeof line);
  check(!*line, "nothing counted, nothing said");
  for (int i = 0; i < 3; ++i) counts.add("one");
  counts.add("two");
  counts.add("");
  counts.take(line, sizeof line);
  check(!strcmp(line, "one=3 | two=1"), "each name with its count");
  counts.take(line, sizeof line);
  check(!*line, "and then it starts again");
  for (int i = 0; i < 30; ++i) {
    char name[120];
    snprintf(name, sizeof name, "%02d%0100d", i, 0);
    counts.add(name);
  }
  char small[64];
  counts.take(small, sizeof small);
  check(strlen(small) < sizeof small, "a long list is cut, not run over");

  const uint32_t none[4] = {}, all[4] = {0, 0, 100, 200}, part[4] = {0, 0, 100, 100}, moved[4] = {0, 1, 100, 200};
  check(whole_panel(none, none, 100, 200, 100, 200), "no rectangles: the whole of both");
  check(whole_panel(all, all, 100, 200, 100, 200), "the same, said");
  check(!whole_panel(all, part, 100, 200, 100, 200), "a part of the panel");
  check(!whole_panel(all, moved, 100, 200, 100, 200), "shifted");
  check(!whole_panel(none, none, 200, 100, 100, 200), "a surface on its side");
  check(!whole_panel(none, none, 50, 100, 100, 200), "one drawn smaller");
  return failures != 0;
}
