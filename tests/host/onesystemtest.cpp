// SPDX-License-Identifier: GPL-3.0-or-later

// Host test of kernel/one_system.h: the lock that keeps a second system off a Data volume is held
// for as long as any process of the first lives, and no longer.
//   scripts/test-host.sh
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>

#include "../../kernel/one_system.h"

using idroid::one_system::Taken;
using idroid::one_system::take;

static int failures;
static std::string stands_for;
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
  // A process held in the kernel cannot be had here: the stopped one, and no other, is taken for one.
  using namespace idroid::one_system::detail;
  stands_for = "/proc/" + std::to_string(runs) + "/";
  has_ended = [](const std::string& dir) { return dir.rfind(stands_for, 0) == 0 || thread_has_ended(dir); };
  check(take(third.c_str(), 0, 500, false) == Taken::kHeld, "nor past one at its end unasked");
  check(take(third.c_str(), 0, 1 << 30, true) == Taken::kFailed, "not without a lock that stays");
  check(take(third.c_str(), 0, 500, false) == Taken::kHeld, "which leaves the old one's in place");
  // Two that start at once.
  int one[2], go[2];
  if (pipe(one) || pipe(go)) return perror("pipe"), 1;
  pid_t starts[2];
  for (pid_t& p : starts) {
    p = fork();
    if (p == 0) {
      char c;
      close(go[1]);
      if (read(go[0], &c, 1)) _exit(1);
      const Taken how = take(third.c_str(), 300, 500, true);
      const char got = how == Taken::kPast ? 'y' : how == Taken::kHeld ? 'n' : '?';
      if (write(one[1], &got, 1) != 1) _exit(1);
      for (;;) pause();
    }
  }
  close(go[0]), close(go[1]);
  char got[2] = {};
  check(read(one[0], got, 1) == 1 && read(one[0], got + 1, 1) == 1 && got[0] + got[1] == 'y' + 'n',
        "one of two goes past one that is at its end, the other is refused");
  kill(runs, SIGKILL);
  waitpid(runs, nullptr, 0);
  check(take(third.c_str(), 0, 500, true) == Taken::kHeld, "whose place another cannot take then");
  for (pid_t p : starts) kill(p, SIGKILL), waitpid(p, nullptr, 0);
  has_ended = thread_has_ended;
  check(take(third.c_str(), 0, 1 << 30, false) == Taken::kFailed, "a free lock that cannot be kept is no start");
  check(take(third.c_str(), 0, 500, false) == Taken::kYes, "until it ends");

  // A process whose first thread alone has ended: that one is a zombie, and it shows no files.
  const std::string fourth = std::string(dir) + "/fourth";
  const pid_t threaded = fork();
  if (threaded == 0) {
    pthread_t t;
    if (take(fourth.c_str(), 0, 500, false) != Taken::kYes) _exit(1);
    pthread_create(&t, nullptr, [](void*) -> void* { for (;;) pause(); }, nullptr);
    pthread_exit(nullptr);
  }
  const std::string first_one = "/proc/" + std::to_string(threaded);
  for (int i = 0; i < 200 && !(thread_has_ended(first_one) && !is_gone(first_one)); ++i) usleep(10 * 1000);
  check(thread_has_ended(first_one), "its first thread has ended");
  check(take(fourth.c_str(), 0, 500, true) == Taken::kHeld, "no way past it while another runs");
  kill(threaded, SIGKILL);
  waitpid(threaded, nullptr, 0);

  check(!thread_has_ended("/proc/self/task/" + std::to_string(getpid())), "this thread has not ended");
  const pid_t gone = fork();
  if (gone == 0) _exit(0);
  siginfo_t info;
  waitid(P_PID, gone, &info, WEXITED | WNOWAIT);
  check(thread_has_ended("/proc/" + std::to_string(gone)), "a zombie has");
  waitpid(gone, nullptr, 0);
  check(thread_has_ended("/proc/" + std::to_string(gone)), "and one that is gone");
  // One that may not be looked into. (Root may, so there it only shows that this makes no difference.)
  const std::string fifth = std::string(dir) + "/fifth";
  int hid[2];
  if (pipe(hid)) return perror("pipe"), 1;
  const pid_t hides = fork();
  if (hides == 0) {
    const bool took = take(fifth.c_str(), 0, 500, false) == Taken::kYes;
    prctl(PR_SET_DUMPABLE, 0);
    if (!took || write(hid[1], "y", 1) != 1) _exit(1);
    for (;;) pause();
  }
  char hidden = 0;
  check(read(hid[0], &hidden, 1) == 1, "a fifth root's system hides");
  check(program_of("/proc/" + std::to_string(hides)) == program_of("/proc/self"), "it has this program's name");
  check(take(fifth.c_str(), 0, 500, true) == Taken::kHeld, "no way past it");
  kill(hides, SIGKILL);
  waitpid(hides, nullptr, 0);
  const pid_t poor = fork();
  if (poor == 0) {
    const rlimit few = {3, 3};
    for (int i = 3; i < 1024; ++i) close(i);
    setrlimit(RLIMIT_NOFILE, &few);
    _exit(take(other.c_str(), 0, 500, false) == Taken::kFailed ? 0 : 1);
  }
  int end = 1;
  waitpid(poor, &end, 0);
  check(end == 0, "no descriptor for the lock is no start");
  std::vector<std::string> none;
  check(!numbers_in(std::string(dir) + "/none", &none), "a directory that cannot be read is no empty one");

  for (const std::string& of : {root, other, third, fourth, fifth})
    for (const char* end : {".in-use", ".in-use.turn"}) unlink((of + end).c_str());
  unlink((other + ".in-use").c_str());
  rmdir(root.c_str());
  rmdir(dir);
  printf(failures ? "%d failed\n" : "all passed\n", failures);
  return failures ? 1 : 0;
}
