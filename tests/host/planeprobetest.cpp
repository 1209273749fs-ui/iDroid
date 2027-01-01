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
  const auto codes = [](uint64_t mask, uint64_t code) {
    static char said[200];
    size_t n = 0;
    said[0] = 0;
    detach_codes(mask, code, [&](const char* who, unsigned why) {
      n += static_cast<size_t>(snprintf(said + n, sizeof said - n, "%s %u;", who, why));
    });
    return said;
  };
  check(!strcmp(codes(0xFFFF00000000, 20ull << 32), "display 20;"), "the display's reason alone");
  check(!strcmp(codes(0xFFFF0000, 0), "server 0;"), "the server's yes");
  check(!strcmp(codes(0xFFFFFFFF, 7 << 16 | 4), "drawn 4;server 7;"), "two at once");
  check(!strcmp(codes(0xFF, 1), ""), "a part of a field says nothing");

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
