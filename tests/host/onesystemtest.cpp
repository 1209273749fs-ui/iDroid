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
    if (take(root.c_str(), 0, 500, false, &fd) != Taken::kYes || fd < 500) _exit(1);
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
  check(take(root.c_str(), 0, 500, false) == Taken::kHeld, "a second system is refused");
  check(take((root + "/").c_str(), 0, 500, false) == Taken::kHeld, "also by another way to write the root");
  kill(first, SIGKILL);
  waitpid(first, nullptr, 0);
  check(take(root.c_str(), 60, 500, false) == Taken::kHeld, "and while a child outlives the first process");
  const pid_t killer = fork();
  if (killer == 0) {
    usleep(150 * 1000);
    kill(child, SIGKILL);
    _exit(0);
  }
  int fd = -1;
  check(take(root.c_str(), 5000, 500, false, &fd) == Taken::kYes, "it starts once the last one has ended");
  waitpid(killer, nullptr, 0);
  check(fcntl(fd, F_GETFD) & FD_CLOEXEC, "no host program inherits it");
  const std::string other = std::string(dir) + "/other";
  check(take(other.c_str(), 0, 500, false) == Taken::kYes, "another root is another system");
  check(take((std::string(dir) + "/none/root").c_str(), 0, 500, false) == Taken::kNoLock, "nowhere to put it is no refusal");

  // Past a system that is killed but held in the kernel: not past one that runs or is only stopped.
  const std::string third = std::string(dir) + "/third";
  int up[2];
  if (pipe(up)) return perror("pipe"), 1;
  const pid_t runs = fork();
  if (runs == 0) {
    const char is = take(third.c_str(), 0, 500, false) == Taken::kYes ? 'y' : 'n';
    if (write(up[1], &is, 1) != 1) _exit(1);
    for (;;) pause();
  }
  char is = 0;
  check(read(up[0], &is, 1) == 1 && is == 'y', "a third root's system runs");
  check(take(third.c_str(), 0, 500, true) == Taken::kHeld, "no way past a system that runs");
  kill(runs, SIGSTOP);
  int how = 0;
  waitpid(runs, &how, WUNTRACED);
  check(take(third.c_str(), 0, 500, true) == Taken::kHeld, "nor past one that is only stopped");
  // A process held in the kernel cannot be had here: the stopped one is taken for one.
  using idroid::one_system::detail::is_killed;
  is_killed = [](const std::string&) { return true; };
  int past = -1;
  check(take(third.c_str(), 0, 500, false) == Taken::kHeld, "nor past a killed one unasked");
  check(take(third.c_str(), 0, 500, true, &past) == Taken::kPast && past >= 500, "past one that is killed");
  check(take(third.c_str(), 0, 500, false) == Taken::kHeld, "whose place another cannot take then");
  check(take(third.c_str(), 0, 500, true) == Taken::kHeld, "nor when asked to: no other holder is seen");
  kill(runs, SIGKILL);
  waitpid(runs, nullptr, 0);
  check(take(third.c_str(), 0, 500, false) == Taken::kHeld, "also once the old one is gone");
  close(past);
  check(take(third.c_str(), 0, 500, false) == Taken::kYes, "until it ends");
  is_killed = idroid::one_system::detail::thread_is_killed;
  using idroid::one_system::detail::thread_is_killed;
  check(!thread_is_killed("/proc/self/task/" + std::to_string(getpid())), "this thread is not killed");
  const pid_t gone = fork();
  if (gone == 0) _exit(0);
  siginfo_t info;
  waitid(P_PID, gone, &info, WEXITED | WNOWAIT);
  check(thread_is_killed("/proc/" + std::to_string(gone)), "a zombie is");
  waitpid(gone, nullptr, 0);
  check(thread_is_killed("/proc/" + std::to_string(gone)), "and one that is gone");

  for (const std::string& of : {root, other, third})
    for (const char* end : {".in-use", ".in-use.turn"}) unlink((of + end).c_str());
  unlink((other + ".in-use").c_str());
  rmdir(root.c_str());
  rmdir(dir);
  printf(failures ? "%d failed\n" : "all passed\n", failures);
  return failures ? 1 : 0;
}
