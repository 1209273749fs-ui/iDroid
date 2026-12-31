// SPDX-License-Identifier: GPL-3.0-or-later

// Guest threads: pthreads (bsdthread_create/terminate) and the workqueue
// (workq_kernreturn), each a host thread running guest code natively.
#pragma once
#include <fcntl.h>
#include <sched.h>
#include <cstdint>
#include <initializer_list>
#include <ucontext.h>

#include "qos_nice.h"
#include "trap.h"

namespace idroid::threads {

struct GuestRegs {
  uint64_t x[8];
  uint64_t sp, pc, x18;
};

// Values from bsdthread_register.
struct Registration {
  uint64_t thread_start, wqthread, pthread_size;
  uint64_t dispatchqueue_offset;
  uint32_t tsd_offset;
  uint32_t mach_thread_self_offset;  // the kernel stores the thread port in this TSD slot
};
extern Registration g_reg;

// arm_thread_state64 (mach/arm/_structs.h): x0..x28, fp, lr, sp, pc, cpsr, flags.
struct GuestState {
  uint64_t x[29];
  uint64_t fp, lr, sp, pc;
  uint32_t cpsr, flags;
};
static_assert(sizeof(GuestState) == 68 * 4, "ARM_THREAD_STATE64_COUNT words");

// Publishes a guest thread's port before returning, or returns a host pthread error.
// `suspended`: the thread waits for thread_resume before it runs guest code (PTHREAD_START_SUSPENDED).
int spawn(const GuestRegs& r, uint32_t thread_port, bool suspended = false,
          uint32_t initial_policy_state = 0);
// thread_create_running: a thread of no pthread, starting at the state given (TSD base 0, as
// XNU leaves TPIDRRO_EL0 of a thread it makes). Same contract as spawn.
int spawn_state(const GuestState& st, uint32_t thread_port);

trap::Sys bsdthread_create(trap::Ctx& c, const uint64_t* a);
trap::Sys bsdthread_terminate(trap::Ctx& c, const uint64_t* a);
trap::Sys workq_kernreturn(trap::Ctx& c, const uint64_t* a);

// In a fork child the parent's workqueue and lock owners are gone.
void reset_after_fork();
// exec: other guest threads of the process end.
void kill_others();
// The replacement image has provided its worker entry points.
void registered();

// The Darwin signals a workqueue thread starts with blocked, and blocks again whenever it returns
// to the kernel (XNU's ~workq_threadmask): all but those of a fault (SIGILL, SIGTRAP, SIGEMT,
// SIGFPE, SIGBUS, SIGSEGV, SIGSYS), SIGPIPE, SIGPROF, SIGKILL and SIGSTOP. A program that blocks
// a signal to take it with sigwait does so before its threads are made, and cannot for these.
constexpr uint32_t kWorkerSigmask = [] {
  uint32_t open = 0;
  for (int dsig : {4, 5, 7, 8, 9, 10, 11, 12, 13, 17, 27}) open |= 1u << (dsig - 1);
  return ~open & 0x7fffffffu;
}();
// Signals that returning to the kernel no longer blocks (BSDTHREAD_CTL_WORKQ_ALLOW_SIGMASK).
// A Darwin errno: EINVAL for one that is never blocked.
int allow_worker_signals(uint32_t mask);

// iOS QoS, fixed/precedence, and real-time policy mapped to host niceness (--no-qos-nice: off):
// the steps are qos_nice.h's. Host display, touch, and audio stay strictly ahead at -8.
extern bool g_qos_nice;
// Slices and SCHED_BATCH beside the niceness, and pushing a lock's holder (--no-sched-pick: off).
extern bool g_sched_pick;
// The constrained workers this process may run at once while the screen moves (motion.h); 0: as many
// as ever. Set as a process execs.
inline int g_moving_app_workers = 0;
// The caller, whose work is on the screen, is about to wait for the lock the thread `port` of this
// process holds: that runs as what draws does until this object goes, however the wait ends. It is
// the waiter's to take back, not the holder's: the holder may have let go before the push, and may
// hold other locks others wait for.
class LockPush {
 public:
  explicit LockPush(uint32_t port);
  ~LockPush();
  LockPush(const LockPush&) = delete;
  LockPush& operator=(const LockPush&) = delete;

 private:
  uint64_t key_ = 0;
};
// The overrides of bsdthread_ctl: a thread runs in no lower class than `qos` for a resource, as often
// as it was asked to, until each was taken back.
void override_start(uint32_t port, uint32_t qos, uint64_t resource);
void override_end(uint32_t port, uint64_t resource);
void override_reset();  // all of the caller's
// libdispatch's, of the item a worker runs: until the worker resets it or takes other work.
void override_dispatch(uint32_t port, uint32_t qos);
void override_dispatch_reset();
void qos_nice_init();
// What the process is to the UI: as it execs, before its first thread's niceness is reset.
void qos_nice_set_role(qos_nice::Role role);
void qos_nice_reset_self(uint32_t initial_qos = 0);
// The niceness of every thread that runs the program's code again, after start_order::goes_first() changed.
void qos_nice_apply_again();
void qos_nice_apply(uint32_t qos);
void qos_nice_background(bool background);
// Run first on each new host thread (create_host_thread), once qos_nice_init found niceness
// usable: a helper thread started by a background or boosted guest thread does not keep that
// thread's niceness. The new thread resets itself, so its creator's is never touched.
inline void (*g_nice_reset_new_thread)() = nullptr;
// Run last on a thread that ran guest code, before its block may be another's.
inline void (*g_thread_ends)(ThreadHost* th) = nullptr;
void qos_nice_set_self(qos_nice::SetSelfAction act);
bool qos_nice_apply_policy(uint32_t port, qos_nice::PolicyAction act);

// The workqueue kqueue has deliverable events: make sure a worker will collect them.
void kevent_request(bool manager);
// A workloop has events or a thread request: make sure a thread will serve it.
void workloop_request(uint64_t id, int32_t qos);

// Active constrained-worker tracking (installed by threads.cpp; null in standalone host
// unit tests that link shm/kevent/bsd modules without threads.cpp). Entering a blocking
// host wait on a constrained worker releases its runnable concurrency slot and wakes a
// queued constrained request so capping runnable workers near ncpu cannot deadlock.
inline thread_local bool t_constrained_worker = false;
inline void (*g_blocking_enter)(bool*) = nullptr;
inline void (*g_blocking_leave)(bool) = nullptr;

// Returns true iff this constrained worker's descriptor may block (checks O_NONBLOCK only
// on constrained workers so non-constrained threads pay zero fcntl overhead).
inline bool fd_may_block(int fd) {
  if (__builtin_expect(!t_constrained_worker || g_blocking_enter == nullptr, 1)) return false;
  const int fl = fcntl(fd, F_GETFL);
  return fl >= 0 && !(fl & O_NONBLOCK);
}

struct BlockingGuard {
  bool active = false;
  explicit BlockingGuard(bool may_block = true) {
    if (__builtin_expect(may_block && t_constrained_worker && g_blocking_enter != nullptr, 0))
      g_blocking_enter(&active);
  }
  ~BlockingGuard() {
    if (__builtin_expect(active && g_blocking_leave != nullptr, 0))
      g_blocking_leave(active);
  }
  BlockingGuard(const BlockingGuard&) = delete;
  BlockingGuard& operator=(const BlockingGuard&) = delete;
};

// Test hooks for deterministic workqueue concurrency and error-path testing.
// Keeps the fastest CPU cluster for the threads that draw: every other thread of this process gets
// `rest`, and those get `all`. Null for neither. Before the program has other threads.
void keep_prime(const cpu_set_t* all, const cpu_set_t* rest);
extern int g_max_active_constrained_override;  // 0 = host ncpu
extern std::atomic<int> g_fail_worker_create_count;         // >0: simulate create_host_thread failure
int active_constrained_count();
int worker_count();
bool pushes_usable();
int override_count();  // the overrides that hold now
// Queued work had no thread, and the one that sees to such work could not be made either: threads
// that come through a trap try again (trap.cpp), and one with nobody else to do it stays at it.
inline std::atomic<bool> g_admission_owed{false};
void settle_admission();
extern std::atomic<int> g_fail_admitter_create_count;  // as g_fail_worker_create_count

}  // namespace idroid::threads
