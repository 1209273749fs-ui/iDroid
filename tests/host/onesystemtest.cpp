// SPDX-License-Identifier: GPL-3.0-or-later

// Host test of kernel/one_system.h: the lock that keeps a second system off a Data volume is held
// for as long as any process of the first lives, and no longer.
//   scripts/test-host.sh
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/wait.h>

#include "../../kernel/one_system.h"

using idroid::one_system::Taken;
using idroid::one_system::take;

static int failures;
static void check(bool ok, const char* what) {
  printf("%s %s\n", ok ? "ok" : "FAIL", what);
  if (!ok) ++failures;
}

int main() {
  char dir[] = "one-system-XXXXXX";
  if (!mkdtemp(dir)) return perror("mkdtemp"), 1;
  const std::string root = std::string(dir) + "/root";
  mkdir(root.c_str(), 0700);

  int ready[2];
  if (pipe(ready)) return perror("pipe"), 1;
  // The system's first process, a child of it, and the first one's end.
  const pid_t first = fork();
  if (first == 0) {
    int fd = -1;
    if (take(root.c_str(), 0, 500, &fd) != Taken::kYes || fd < 500) _exit(1);
    const pid_t child = fork();
    if (child == 0) {
      for (;;) pause();
    }
    if (write(ready[1], &child, sizeof child) != sizeof child) _exit(1);
    for (;;) pause();
  }
  pid_t child = -1;
  close(ready[1]);
  if (read(ready[0], &child, sizeof child) != sizeof child) return printf("FAIL the first did not take it\n"), 1;
  check(take(root.c_str(), 0, 500) == Taken::kHeld, "a second system is refused");
  check(take((root + "/").c_str(), 0, 500) == Taken::kHeld, "also by another way to write the root");
  kill(first, SIGKILL);
  waitpid(first, nullptr, 0);
  check(take(root.c_str(), 60, 500) == Taken::kHeld, "and while a child outlives the first process");
  const pid_t killer = fork();
  if (killer == 0) {
    usleep(150 * 1000);
    kill(child, SIGKILL);
    _exit(0);
  }
  int fd = -1;
  check(take(root.c_str(), 5000, 500, &fd) == Taken::kYes, "it starts once the last one has ended");
  waitpid(killer, nullptr, 0);
  check(fcntl(fd, F_GETFD) & FD_CLOEXEC, "no host program inherits it");
  const std::string other = std::string(dir) + "/other";
  check(take(other.c_str(), 0, 500) == Taken::kYes, "another root is another system");
  check(take((std::string(dir) + "/none/root").c_str(), 0, 500) == Taken::kNoLock, "nowhere to put it is no refusal");

  unlink((root + ".in-use").c_str());
  unlink((other + ".in-use").c_str());
  rmdir(root.c_str());
  rmdir(dir);
  printf(failures ? "%d failed\n" : "all passed\n", failures);
  return failures ? 1 : 0;
}
