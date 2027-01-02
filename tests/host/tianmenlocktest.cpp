// SPDX-License-Identifier: GPL-3.0-or-later
// Offline preparation model. Only synthetic, stable directories created here.
// Not a replacement for validating Android ownership, mounts, or process lifetime.
#include "../../kernel/one_system.h"
#include <sys/wait.h>

using namespace idroid::one_system;
static void require(bool ok) {
  if (!ok) { perror("tianmenlocktest"); exit(1); }
}

// Two names for one directory must contend before a preparer writes anything.
// Reject an unavailable lock even though legacy boots can permit kNoLock.
static int prepare(const std::string& root, const std::string& expected) {
  struct stat actual{}, allowed{};
  if (stat(root.c_str(), &actual) || stat(expected.c_str(), &allowed) ||
      !S_ISDIR(actual.st_mode) || actual.st_dev != allowed.st_dev || actual.st_ino != allowed.st_ino)
    return -1;
  char* resolved = realpath(root.c_str(), nullptr);
  if (!resolved) return -1;
  int fd = -1;
  Taken result = take(resolved, 0, 32, false, &fd);
  free(resolved);
  return result == Taken::kYes ? fd : -1;
}

static void write_byte(const std::string& at, char value) {
  int fd = open(at.c_str(), O_CREAT | O_EXCL | O_WRONLY | O_NOFOLLOW, 0600);
  require(fd >= 0 && write(fd, &value, 1) == 1 && close(fd) == 0);
}

static void verify(const std::string& at, char value) {
  int fd = open(at.c_str(), O_RDONLY | O_NOFOLLOW);
  char buf[2];
  require(fd >= 0 && read(fd, buf, sizeof buf) == 1 && buf[0] == value && close(fd) == 0);
}

int main() {
  char work[] = "tm-fixture-XXXXXX";
  require(mkdtemp(work) != nullptr);
  const std::string base = work, old = base+"/panel", trial = base+"/trial", alias = base+"/alias";
  require(mkdir(old.c_str(),0700)==0 && mkdir(trial.c_str(),0700)==0);
  require(symlink("panel", alias.c_str())==0);
  write_byte(old+"/data", 'A');
  write_byte(trial+"/data", 'B');
  require(prepare(alias,trial)<0 && prepare(trial,old)<0);
  require(symlink("panel/data", (old+".in-use.turn").c_str())==0);
  require(prepare(old,old)<0);
  require(unlink((old+".in-use.turn").c_str())==0);
  verify(old+"/data", 'A');
  // Raw take names the lock beside the supplied path. Check aliases in the
  // model, not by assuming different package names imply distinct storage.
  int ready[2], finish[2];
  require(pipe(ready)==0 && pipe(finish)==0);
  pid_t pid = fork();
  require(pid >= 0);
  if (!pid) {
    close(ready[0]); close(finish[1]);
    int owner = prepare(old,old);
    require(owner >= 0);
    write_byte(old+"/staged", 'C');
    char c = 'x';
    require(write(ready[1], &c, 1)==1 && read(finish[0], &c, 1)==1);
    _exit(17); // interruption before publication; no explicit unlock
  }
  close(ready[1]); close(finish[0]);
  char c;
  require(read(ready[0], &c, 1)==1);
  require(prepare(alias,old)<0 && prepare(old,old)<0);
  int independent = prepare(trial,trial);
  require(independent >= 0);
  write_byte(trial+"/staged", 'D');
  require(rename((trial+"/staged").c_str(), (trial+"/data").c_str())==0);
  verify(old+"/data", 'A');
  require(write(finish[1], "x", 1)==1);
  close(ready[0]); close(finish[1]);
  int status;
  require(waitpid(pid,&status,0)==pid && WIFEXITED(status) && WEXITSTATUS(status)==17);
  int retry = prepare(alias,old);
  require(prepare(alias,trial)<0);
  require(retry>=0 && prepare(old,old)<0 && prepare(trial,trial)<0);
  verify(old+"/data", 'A');
  verify(old+"/staged", 'C');
  verify(trial+"/data", 'D');
  require(close(retry)==0 && close(independent)==0);
  require(unlink((old+"/staged").c_str())==0 && unlink(alias.c_str())==0);
  for (const auto& root : {old,trial}) {
    require(unlink((root+"/data").c_str())==0 && rmdir(root.c_str())==0);
    require(unlink((root+".in-use").c_str())==0 && unlink((root+".in-use.turn").c_str())==0);
  }
  require(rmdir(work)==0);
  puts("Tianmen synthetic root isolation and interrupted preparation passed");
}
