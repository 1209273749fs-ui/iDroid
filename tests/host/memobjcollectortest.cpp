// SPDX-License-Identifier: GPL-3.0-or-later

// The collector's thread (memobj::start_collector): the program whose new entry makes a
// collection due does not wait for it, the entries go all the same, a nearly full table is
// still collected on the spot, and a fork takes no /proc file of the collector's along.
#include <sys/wait.h>

#define main existing_memobjtest_main
#include "memobjtest.cpp"
#undef main
#include "../../kernel/memobj.cpp"

namespace {

constexpr uint32_t kCreate = 0x020000u | PROT_READ | PROT_WRITE;
constexpr int kSlowMs = 80;
std::atomic<int> scans{0}, own_scans{0};
pthread_t program;

int slow_pids(int32_t* out, int cap) {
  scans.fetch_add(1);
  if (pthread_equal(pthread_self(), program)) own_scans.fetch_add(1);
  usleep(kSlowMs * 1000);  // every process's maps
  if (cap <= 0) return 0;
  out[0] = static_cast<int32_t>(getpid());
  return 1;
}

double ms() {
  timespec t{};
  clock_gettime(CLOCK_MONOTONIC, &t);
  return static_cast<double>(t.tv_sec) * 1e3 + static_cast<double>(t.tv_nsec) / 1e6;
}

uint32_t entry() {
  uint64_t size = vm::kPage;
  uint32_t port = 0;
  if (memobj::make_entry(&size, 0, kCreate, 0, &port) || !port) fatal("make entry");
  return port;
}

void quiet() {  // until the collector has nothing asked of it and nothing under way
  for (int still = 0; still < 5;) {
    usleep(20 * 1000);
    shm::Hold h(memobj::g->lock);
    still = memobj::g->collect_owner_pid || memobj::g->collect_asked ? 0 : still + 1;
  }
}

double due_entry() {  // how long the entry that makes a collection due takes
  for (int i = 0; i < memobj::kDeadCollectStep; ++i) ipc::port_deallocate(entry());
  const double at = ms();
  ipc::port_deallocate(entry());
  return ms() - at;
}

}  // namespace

int main() {
  const char* base = getenv("TMPDIR");
  if (!base || !*base) base = access("/data/local/tmp", W_OK) == 0 ? "/data/local/tmp" : "/tmp";
  char root[256];
  snprintf(root, sizeof root, "%s/memobj-collector.XXXXXX", base);
  if (!mkdtemp(root)) fatal("make collector directory");
  snprintf(path::g_shm_dir, sizeof path::g_shm_dir, "%s/shm", root);
  shm::init();
  memobj::init();
  program = pthread_self();
  proc::g_host_pids_hook = slow_pids;

  check(due_entry() >= kSlowMs && own_scans == 1, "without a collector the program collects itself");
  memobj::collect_unlocked();
  scans = own_scans = 0;

  check(memobj::start_collector(), "the collector starts");
  usleep(50 * 1000);
  const double took = due_entry();
  check(took < kSlowMs / 2 && own_scans == 0, "with one the program does not wait");
  quiet();
  check(scans == 1 && memobj::g->dead_entries.load() <= 1, "the collector frees the entries soon after");
  due_entry();
  quiet();
  check(memobj::g->dead_entries.load() < memobj::kDeadCollectStep && own_scans == 0 && scans >= 2,
        "the collector frees what is due, again and again");
  const int looks = scans;
  for (int i = 0; i < 20; ++i) ipc::port_deallocate(entry());
  quiet();
  check(scans == looks, "it does not look while nothing is due");

  // A live entry is never the collector's.
  const uint32_t live = entry();
  uint64_t id = 0;
  if (entry_of(live, &id) != mig::Kobj::kMemEntry) fatal("live entry");
  due_entry();
  quiet();
  check(memobj::g->entries[id].used, "an entry with a port stays");

  // Falling behind: the program collects itself.
  quiet();
  ipc::port_deallocate(entry());  // with none unused there is nothing to look for
  memobj::g->used.fetch_add(memobj::kEntries);
  own_scans = 0;
  ipc::port_deallocate(entry());
  check(own_scans >= 1, "a nearly full table is collected on the spot");
  memobj::g->used.fetch_sub(memobj::kEntries);

  // A fork waits for the file of the moment to be closed.
  for (int i = 0; i < 20; ++i) {
    for (int k = 0; k <= memobj::kDeadCollectStep; ++k) ipc::port_deallocate(entry());
    usleep((kSlowMs - 10 + i) * 1000);
    memobj::before_fork();
    const pid_t child = fork();
    if (child == 0) {
      int open_maps = 0;
      for (int fd = 3; fd < 64; ++fd) {
        char link[64], to[256];
        snprintf(link, sizeof link, "/proc/self/fd/%d", fd);
        const ssize_t n = readlink(link, to, sizeof to - 1);
        if (n > 5 && !memcmp(to + n - 5, "/maps", 5)) ++open_maps;
      }
      _exit(open_maps);
    }
    memobj::after_fork();
    int status = 0;
    waitpid(child, &status, 0);
    if (status) {
      check(false, "a child of a fork beside the collector has none of its files");
      break;
    }
    if (i == 19) check(true, "a child of a fork beside the collector has none of its files");
  }
  quiet();
  cleanup_dir(path::g_shm_dir);
  if (rmdir(root)) fatal("remove collector directory");
  printf("memobjcollectortest: %d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
