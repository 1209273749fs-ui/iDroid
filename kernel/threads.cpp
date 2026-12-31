// SPDX-License-Identifier: GPL-3.0-or-later

#include "threads.h"
#include "workqueue_pending.h"

#include <linux/futex.h>
#include <pthread.h>
#include <sched.h>
#include <semaphore.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <atomic>
#include <new>
#include <cerrno>
#include <climits>
#include <cstring>
#include <ctime>

#include "cpu_topo.h"
#include "darwin.h"
#include "log.h"
#include "motion.h"
#include "signals.h"
#include "trap.h"
#include "vm.h"
#include "ipc.h"
#include "lock.h"
#include "kevent.h"
#include "shm.h"
#include "start_order.h"


namespace idroid::threads {

Registration g_reg;
bool g_qos_nice = true;
bool g_sched_pick = true;
int g_max_active_constrained_override = 0;
std::atomic<int> g_fail_worker_create_count{0};
std::atomic<int> g_fail_admitter_create_count{0};

namespace {
int g_base_nice = 0, g_min_nice = 0;  // startup niceness and RLIMIT_NICE floor
bool g_nice_usable = false;
thread_local int32_t t_nice = INT32_MIN;  // fallback cache when running without ThreadHost
thread_local uint32_t t_qos_state = 0;

bool g_keep_prime = false;  // set as the process execs, before other threads
cpu_set_t g_all_cpus, g_rest_cpus;
thread_local int32_t t_cpu_class = 0;  // fallback when running without ThreadHost
constexpr int32_t kCpuTries = 4;

// On XNU the thread that draws takes a CPU from any other at once. Linux makes it wait out a
// slice: with Photos decoding on every CPU of an XRING O3, SpringBoard's main thread waited 1.9 s
// and the compositor 2.3 s of 20 s for one. The two fastest CPUs are theirs instead. The main
// thread keeps the mask it has: launch_boost.h and home_cores.h move it.
void apply_cpus(int32_t tid, int32_t* cached, int delta) {
  if (!g_keep_prime || tid == static_cast<int32_t>(getpid()) || start_order::places()) return;
  const int32_t want = delta <= qos_nice::kNiceUserInteractive ? 2 : 1;
  // A refusal is kept as -(what was asked << 3 | how often), so that another ask begins anew.
  const int32_t was = __atomic_load_n(cached, __ATOMIC_RELAXED);
  const int32_t tries = was < 0 && (-was >> 3) == want ? -was & 7 : 0;
  if (was == want || tries >= kCpuTries) return;
  const int saved = errno;
  // Android can move the app to other CPUs for a moment: a refusal is asked again, a few times.
  if (sched_setaffinity(tid, sizeof(cpu_set_t), want == 2 ? &g_all_cpus : &g_rest_cpus) == 0)
    __atomic_store_n(cached, want, __ATOMIC_RELAXED);
  else
    __atomic_store_n(cached, -(want << 3 | (tries + 1)), __ATOMIC_RELAXED);
  errno = saved;
}

// struct sched_attr (linux/sched/types.h) up to where the utilization clamps begin.
struct SchedAttr {
  uint32_t size, policy;
  uint64_t flags;
  int32_t nice;
  uint32_t priority;
  uint64_t runtime, deadline, period;
};
static_assert(sizeof(SchedAttr) == 48);

std::atomic<bool> g_pick_refused{false};
thread_local int32_t t_sched_pick = 0;  // fallback when running without ThreadHost

qos_nice::Role g_role = qos_nice::Role::kNone;  // set as the process execs, before other threads

int nice_delta_of(uint32_t state, int32_t tid) {
  return qos_nice::effective_nice_delta(state, g_role, tid == static_cast<int32_t>(getpid()));
}

int32_t self_tid() { return static_cast<int32_t>(syscall(SYS_gettid)); }

void apply_nice_tid(int32_t tid, int32_t* cached, int delta) {
  if (!g_nice_usable) return;
  const int target = qos_nice::target_nice(g_base_nice, g_min_nice, delta);
  const int eff = target - g_base_nice;
  if (cached && __atomic_load_n(cached, __ATOMIC_RELAXED) == eff) return;
  const int saved = errno;
  if (setpriority(PRIO_PROCESS, static_cast<id_t>(tid), target) == 0) {
    if (cached) __atomic_store_n(cached, eff, __ATOMIC_RELAXED);
  } else if ((errno == EACCES || errno == EPERM) && target < g_base_nice &&
             (!cached || __atomic_load_n(cached, __ATOMIC_RELAXED) != 0) &&
             setpriority(PRIO_PROCESS, static_cast<id_t>(tid), qos_nice::clamp_nice(g_base_nice)) == 0) {
    // Best-effort under restricted RLIMIT_NICE/LSM: restore to base nice so a demoted thread never sticks.
    if (cached) __atomic_store_n(cached, 0, __ATOMIC_RELAXED);
  }
  errno = saved;
}

// After apply_nice_tid: the call takes the nice too.
void apply_pick(int32_t tid, int32_t* cached, qos_nice::Pick pick, int delta) {
  if (!g_nice_usable || !g_sched_pick) return;
  const int32_t was = __atomic_load_n(cached, __ATOMIC_RELAXED);
  if (g_pick_refused.load(std::memory_order_relaxed)) {  // nothing new, but the way back
    if (was != static_cast<int32_t>(qos_nice::Pick::kBulk) && was != static_cast<int32_t>(qos_nice::Pick::kDraws)) return;
    pick = qos_nice::Pick::kNormal;
  }
  const int32_t want = static_cast<int32_t>(pick);
  if (was == want) return;
  const int saved = errno;
  SchedAttr attr{};
  attr.size = sizeof attr;
  attr.policy = pick == qos_nice::Pick::kBulk ? 3 /*SCHED_BATCH*/ : 0 /*SCHED_NORMAL*/;
  attr.nice = qos_nice::target_nice(g_base_nice, g_min_nice, delta);
  attr.runtime = pick == qos_nice::Pick::kDraws ? qos_nice::kDrawSliceNs : 0;  // 0: the kernel's own
  long done = syscall(SYS_sched_setattr, tid, &attr, 0);
  SchedAttr now{};
  int refusal = done ? errno : 0;
  // The kernel refuses an unprivileged caller two things besides the pick: a lower nice than the
  // thread has beyond RLIMIT_NICE, and clearing SCHED_FLAG_RESET_ON_FORK, which the phone's own
  // services set on threads they favour. Ask again with both as the thread has them.
  if (refusal == EPERM && syscall(SYS_sched_getattr, tid, &now, sizeof now, 0) == 0) {
    if (now.policy != 0 && now.policy != 3) {  // the phone gave it a class of its own: leave it
      errno = saved;
      return;
    }
    attr.flags = now.flags & 1 /*SCHED_FLAG_RESET_ON_FORK*/;
    attr.nice = std::max(attr.nice, now.nice);
    done = syscall(SYS_sched_setattr, tid, &attr, 0);
    refusal = done ? errno : 0;
  }
  if (done == 0)
    __atomic_store_n(cached, want, __ATOMIC_RELAXED);
  else if (refusal != ESRCH && !g_pick_refused.exchange(true))
    logf("ikernel: host pid %d: the host picks threads as it did: sched_setattr errno %d (pick %d nice %d; has policy %u "
         "nice %d flags %llx)", getpid(), refusal, want, attr.nice, now.policy, now.nice,
         static_cast<unsigned long long>(now.flags));
  errno = saved;
}

// All of a thread's place on the host, from its state. `tid`'s caches are th's, or this thread's.
void place(ThreadHost* th, int32_t tid, uint32_t state) {
  const bool main = tid == static_cast<int32_t>(getpid());
  int delta = nice_delta_of(state, tid);
  qos_nice::Pick pick = qos_nice::pick_of(delta, state, g_role, main);
  if (th) {  // the highest of what it is pushed to, where that is above its own
    uint32_t qos = th->dispatch_qos;
    for (uint32_t c = qos + 1; th->pushed && c < qos_nice::kQosLast; ++c)
      if (th->pushes[c]) qos = c;
    if (const int d = qos ? qos_nice::pushed_nice_delta(qos, g_role) : delta; d < delta) {
      delta = d;
      pick = qos_nice::pick_of(d, 0, g_role == qos_nice::Role::kSnapshot ? g_role : qos_nice::Role::kNone, false);
    }
  }
  // At the start: only of threads that can be found again at its end.
  if (th && start_order::goes_last()) {
    delta = std::max(delta, qos_nice::kNiceLast);
    pick = qos_nice::Pick::kBulk;
  } else if (th && start_order::goes_first() && delta > qos_nice::kNiceFirst) {
    delta = qos_nice::kNiceFirst;
    if (pick == qos_nice::Pick::kBulk) pick = qos_nice::Pick::kNormal;
  }
  apply_nice_tid(tid, th ? &th->nice_delta : &t_nice, delta);
  apply_pick(tid, th ? &th->sched_pick : &t_sched_pick, pick, delta);
  apply_cpus(tid, th ? &th->cpu_class : &t_cpu_class, delta);
}

template <typename Fn>
void update_thread_nice(ThreadHost* th, int32_t tid, Fn&& mutate) {
  if (!th) {
    t_qos_state = mutate(t_qos_state);
    place(nullptr, tid, t_qos_state);
    return;
  }
  while (__atomic_exchange_n(&th->nice_lock, 1, __ATOMIC_ACQUIRE) != 0) sched_yield();
  th->qos_policy_state = mutate(th->qos_policy_state);
  place(th, tid, th->qos_policy_state);
  __atomic_store_n(&th->nice_lock, 0, __ATOMIC_RELEASE);
}

// Changes a thread's own account under its lock, and gives it the place that follows.
template <typename Fn>
void replace_thread(ThreadHost* th, Fn&& change) {
  while (__atomic_exchange_n(&th->nice_lock, 1, __ATOMIC_ACQUIRE) != 0) sched_yield();
  change(th);
  const int32_t tid = th == self_thread() ? self_tid() : th->host_tid;
  if (tid > 0) place(th, tid, th->qos_policy_state);
  __atomic_store_n(&th->nice_lock, 0, __ATOMIC_RELEASE);
}

void qos_nice_reset_state(uint32_t state) {
  update_thread_nice(self_thread(), self_tid(), [state](uint32_t) { return state; });
}

void qos_nice_reset_worker(uint32_t qos) {
  const uint32_t state = qos_nice::pack_state(qos, false, false);
  ThreadHost* th = self_thread();
  if (!th) return qos_nice_reset_state(state);
  replace_thread(th, [state](ThreadHost* t) {
    t->dispatch_qos = 0;
    t->qos_policy_state = state;
  });
}
}  // namespace

namespace { void qos_thread_ends(ThreadHost* th); }

void qos_nice_init() {
  errno = 0;
  const int base = getpriority(PRIO_PROCESS, 0);
  if (base == -1 && errno) return;
  // Going back up to the base takes RLIMIT_NICE (Android's init gives every process 40).
  struct rlimit rl = {};
  if (getrlimit(RLIMIT_NICE, &rl) != 0) return;
  const int min_nice = (rl.rlim_cur == RLIM_INFINITY || rl.rlim_cur >= 40) ? -20
                       : rl.rlim_cur > 0 ? 20 - static_cast<int>(rl.rlim_cur) : 20;
  g_base_nice = base;
  g_min_nice = min_nice;
  g_nice_usable = g_qos_nice && min_nice <= base;
  if (g_nice_usable) g_nice_reset_new_thread = [] { qos_nice_reset_self(); };
  g_thread_ends = qos_thread_ends;
  if (g_qos_nice && min_nice > base)
    logf("ikernel: QoS niceness off: RLIMIT_NICE %ld would not let a thread back to nice %d",
         static_cast<long>(rl.rlim_cur), base);
}

void keep_prime(const cpu_set_t* all, const cpu_set_t* rest) {
  g_keep_prime = all && rest;
  if (!g_keep_prime) return;
  g_all_cpus = *all;
  g_rest_cpus = *rest;
}

void qos_nice_set_role(qos_nice::Role role) { g_role = role; }

void qos_nice_reset_self(uint32_t initial_qos) {
  t_nice = INT32_MIN;
  t_qos_state = qos_nice::pack_state(initial_qos, false, false);
  ThreadHost* th = self_thread();
  if (th) { th->qos_policy_state = t_qos_state; th->nice_delta = INT32_MIN; th->nice_lock = 0; th->cpu_class = 0; th->sched_pick = 0; }
  t_cpu_class = 0;
  t_sched_pick = 0;
  place(th, self_tid(), t_qos_state);
}

namespace {
bool pushes_on() { return g_nice_usable && g_sched_pick; }

// Whether it was counted. A thread that ends takes none, so that what ends it finds them all.
bool add_push(ThreadHost* th, uint32_t qos, int by) {
  bool did = false;
  replace_thread(th, [&, qos, by](ThreadHost* t) {
    if (by > 0 && t->retiring) return;
    if (by < 0 ? !t->pushes[qos] : t->pushes[qos] == UINT16_MAX) return;
    t->pushes[qos] = static_cast<uint16_t>(t->pushes[qos] + by);
    __atomic_store_n(&t->pushed, t->pushed + by, __ATOMIC_RELAXED);
    did = true;
  });
  return did;
}
void drop_push(uint64_t key, uint32_t qos) {
  thread_with_key(key, [](ThreadHost* th, void* q) { add_push(th, *static_cast<uint32_t*>(q), -1); }, &qos);
}
// Pushes the thread and answers what names it for good, 0 for not done; a thread looked up by its
// port alone gets its key. With `expected`, only if the port still names that thread.
uint64_t push_port(uint32_t port, uint32_t qos, bool peer_only, uint64_t expected = 0) {
  struct Ctx { uint32_t qos; bool peer_only; uint64_t expected, key; } c{qos, peer_only, expected, 0};
  thread_with_port_key(port, [](ThreadHost* th, uint64_t key, void* p) {
    auto& c = *static_cast<Ctx*>(p);
    if ((c.peer_only && th == self_thread()) || (c.expected && c.expected != key)) return;
    uint64_t none = 0;
    __atomic_compare_exchange_n(&th->thread_port_key, &none, key, false, __ATOMIC_RELEASE, __ATOMIC_ACQUIRE);
    if (none && none != key) return;
    if (add_push(th, c.qos, 1)) c.key = key;
  }, &c);
  return c.key;
}

struct Override {
  uint64_t key, resource;
  uint32_t count, qos;  // count 0: free
};
Lock g_override_lock;  // before the threads' own locks
Override g_overrides[128];
std::atomic<int> g_noverrides{0};

void drop_overrides(uint64_t key) {
  if (!key) return;
  Hold h(g_override_lock);  // before the look at the count: an override may be on its way into the table
  if (!g_noverrides.load(std::memory_order_relaxed)) return;
  for (Override& o : g_overrides)
    if (o.count && o.key == key) {
      drop_push(key, o.qos);
      o.count = 0;
      g_noverrides.fetch_sub(1, std::memory_order_relaxed);
    }
}
// A thread can be ended in the midst of its wait (thread_terminate).
void qos_thread_ends(ThreadHost* th) {
  if (const uint64_t key = th->pushing) {
    th->pushing = 0;
    drop_push(key, qos_nice::kQosUserInteractive);
  }
  replace_thread(th, [](ThreadHost* t) { t->retiring = 1; });
  drop_overrides(__atomic_load_n(&th->thread_port_key, __ATOMIC_ACQUIRE));
}
}  // namespace

bool pushes_usable() { return pushes_on(); }
int override_count() { return g_noverrides.load(); }

LockPush::LockPush(uint32_t port) {
  ThreadHost* self = self_thread();
  // Only for what is on the screen: the look-up is not free.
  if (!port || !self || !pushes_on()) return;
  while (__atomic_exchange_n(&self->nice_lock, 1, __ATOMIC_ACQUIRE) != 0) sched_yield();
  const uint32_t state = self->qos_policy_state;
  __atomic_store_n(&self->nice_lock, 0, __ATOMIC_RELEASE);  // never two threads' at once
  if (nice_delta_of(state, self_tid()) > qos_nice::kNiceUserInteractive) return;
  self->pushing = key_ = push_port(port, qos_nice::kQosUserInteractive, true);
}
LockPush::~LockPush() {
  if (!key_) return;
  self_thread()->pushing = 0;
  const int saved = errno;
  drop_push(key_, qos_nice::kQosUserInteractive);
  errno = saved;
}

void override_start(uint32_t port, uint32_t qos, uint64_t resource) {
  if (!pushes_on() || !qos || qos >= qos_nice::kQosLast) return;
  const uint64_t key = ipc::kobject_key(port, mig::Kobj::kThread);
  if (!key) return;
  Hold h(g_override_lock);
  Override* free = nullptr;
  for (Override& o : g_overrides) {
    if (!o.count) {
      if (!free) free = &o;
    } else if (o.key == key && o.resource == resource) {
      if (qos > o.qos && push_port(port, qos, false, key)) {
        drop_push(key, o.qos);
        o.qos = qos;
      }
      ++o.count;  // also where the thread is ending: its end drops them all
      return;
    }
  }
  if (!free || !push_port(port, qos, false, key)) return;
  *free = {key, resource, 1, qos};
  g_noverrides.fetch_add(1, std::memory_order_relaxed);
}

void override_end(uint32_t port, uint64_t resource) {
  if (!g_noverrides.load(std::memory_order_relaxed)) return;
  const uint64_t key = ipc::kobject_key(port, mig::Kobj::kThread);
  if (!key) return;
  Hold h(g_override_lock);
  for (Override& o : g_overrides) {
    if (!o.count || o.key != key || o.resource != resource) continue;
    if (--o.count) return;
    g_noverrides.fetch_sub(1, std::memory_order_relaxed);
    drop_push(key, o.qos);
    return;
  }
}

void override_reset() {
  if (ThreadHost* th = self_thread()) drop_overrides(__atomic_load_n(&th->thread_port_key, __ATOMIC_ACQUIRE));
}

void override_dispatch(uint32_t port, uint32_t qos) {
  if (!pushes_on() || !qos || qos >= qos_nice::kQosLast) return;
  thread_with_port(port, [](ThreadHost* th, void* q) {
    replace_thread(th, [q](ThreadHost* t) { t->dispatch_qos = std::max(t->dispatch_qos, *static_cast<uint32_t*>(q)); });
  }, &qos);
}

void override_dispatch_reset() {
  ThreadHost* th = self_thread();
  if (th && __atomic_load_n(&th->dispatch_qos, __ATOMIC_RELAXED))
    replace_thread(th, [](ThreadHost* t) { t->dispatch_qos = 0; });
}

void qos_nice_apply_again() {
  each_live_thread([](ThreadHost* th) { replace_thread(th, [](ThreadHost*) {}); });
}

void qos_nice_set_self(qos_nice::SetSelfAction act) {
  update_thread_nice(self_thread(), self_tid(),
                     [act](uint32_t st) { return qos_nice::apply_set_self_state(st, act); });
}
void qos_nice_apply(uint32_t qos) {
  update_thread_nice(self_thread(), self_tid(),
                     [qos](uint32_t st) { return qos_nice::apply_policy_state(st, {0, qos_nice::PolicyOp::kSetQos, qos}); });
}
void qos_nice_background(bool bg) {
  update_thread_nice(self_thread(), self_tid(), [bg](uint32_t st) {
    return qos_nice::apply_policy_state(st, {0, qos_nice::PolicyOp::kSetBackground, bg ? 1u : 0u});
  });
}

bool qos_nice_apply_policy(uint32_t port, qos_nice::PolicyAction act) {
  return thread_with_port(port, [](ThreadHost* th, void* ctx) {
    const auto a = *static_cast<const qos_nice::PolicyAction*>(ctx);
    update_thread_nice(th, th == self_thread() ? self_tid() : th->host_tid,
                       [a](uint32_t st) { return qos_nice::apply_policy_state(st, a); });
  }, &act);
}

namespace {

long futex(void* addr, int op, int val, const struct timespec* ts = nullptr) {
  return futex_call(addr, op, val, ts);
}

struct Worker;
thread_local Worker* t_worker = nullptr;
struct Start {
  GuestRegs regs;
  uint32_t port;
  uint64_t port_key = 0;
  uint32_t kevent_flags = 0;  // workqueue start: registers are built on the new thread
  Worker* worker = nullptr;
  uint32_t sigmask = 0;               // creator's Darwin signal mask (not for workqueue threads)
  uint32_t initial_policy_state = 0;  // packed qos_nice state (PTHREAD_START_{SETSCHED,QOSCLASS})
  sem_t* ready = nullptr;     // only bsdthread_create waits for a live thread port
  bool suspended = false;     // PTHREAD_START_SUSPENDED: held until thread_resume
  bool whole_state = false;   // thread_create_running: starts at state, not regs
  GuestState state{};
};
// Signals workqueue threads may leave open from one request to the next (bsdthread_ctl). Kept by a
// forked child and across exec, as XNU's p_workq_allow_sigmask.
std::atomic<uint32_t> g_worker_open_signals{0};
void park_until_request(Worker* w);
GuestRegs wq_idle_regs(const Worker* w);
bool wq_start_regs(Worker* w, uint32_t flags, GuestRegs* r);
void sync_worker_port(ThreadHost* th, Worker* w);

// A workqueue creator can return before the new thread enters the live table.
std::atomic<int> g_starting_workers{0};

// XNU writes the thread's port into its TSD slot along with the TSD base. bsdthread_create has
// found the slot writable, so this fails only where the program took the memory away since: the
// thread then faults on it in its own code.
void store_thread_port(uint64_t tsd, uint32_t port) {
  if (!trap::copy_out(tsd + g_reg.mach_thread_self_offset, &port, sizeof port))
    logf("ikernel: thread port %#x: no memory at its TSD %#llx", port, (unsigned long long)tsd);
}

void fill_startup_regs(ThreadHost* th, const GuestRegs& r) {
  memset(&th->fast_uc, 0, sizeof th->fast_uc);
  memset(th->fast_q, 0, sizeof th->fast_q);
  th->fast_fpsr = 0;
  th->fast_fpcr = 0;
  auto& m = th->fast_uc.uc_mcontext;
  for (int i = 0; i < 8; ++i) m.regs[i] = r.x[i];
  m.regs[18] = r.x18;
  m.sp = r.sp;
  m.pc = r.pc;
}

void fill_startup_state(ThreadHost* th, const GuestState& st) {
  memset(&th->fast_uc, 0, sizeof th->fast_uc);
  memset(th->fast_q, 0, sizeof th->fast_q);
  th->fast_fpsr = 0;
  th->fast_fpcr = 0;
  auto& m = th->fast_uc.uc_mcontext;
  for (int i = 0; i < 29; ++i) m.regs[i] = st.x[i];
  m.regs[29] = st.fp;
  m.regs[30] = st.lr;
  m.sp = st.sp;
  m.pc = st.pc;
  m.pstate = st.cpsr;
}

void* host_thread_main(void* arg) {
  Start s = *static_cast<Start*>(arg);
  delete static_cast<Start*>(arg);
  ThreadHost* th = thread_prepare();
  if (s.worker) --g_starting_workers;
  guest_signals_set_mask(th, s.worker ? kWorkerSigmask : s.sigmask);
  th->pthread_made = !s.whole_state;
  // Reset any creator-inherited niceness (-4/-5/-6/+6) before publishing the thread port so a
  // concurrent task_threads + thread_policy_set cannot be overwritten by startup init; a
  // workqueue worker sets niceness as it takes its work.
  if (!s.worker) qos_nice_reset_state(s.initial_policy_state);
  // Populate an immutable initial register frame and mark the thread in a kernel startup
  // call before exposing its port in g_live, so peer thread_suspend / thread_get_state
  // succeed immediately if this thread parks before entering guest code (e.g. an unentered
  // workqueue worker in park_until_request, PTHREAD_START_SUSPENDED, or wait_task_hold).
  if (s.whole_state) {
    s.state.x[18] = 0;
    th->tsd = 0;
    fill_startup_state(th, s.state);
  } else if (s.worker) {
    GuestRegs idle = wq_idle_regs(s.worker);
    th->tsd = idle.x18;
    fill_startup_regs(th, idle);
  } else {
    th->tsd = s.regs.x18;
    fill_startup_regs(th, s.regs);
  }
  thread_startup_enter(th);
  // pthread_create_suspended_np: the creator sets the thread up and thread_resume's it. The
  // count is up before anyone can find the thread by its port, so whoever does finds it suspended,
  // and no thread_resume runs beside this. A thread the live table has no room for cannot be found,
  // so it could never be resumed: it starts at once (as every thread did before), rather than wait
  // for ever.
  const bool hold = s.suspended && thread_registered(th);
  if (hold) {
    __atomic_store_n(&th->unstarted, 1, __ATOMIC_RELEASE);
    __atomic_fetch_add(&th->suspend_count, 1, __ATOMIC_SEQ_CST);
  }
  __atomic_store_n(&th->thread_port_key, s.port_key, __ATOMIC_RELEASE);
  __atomic_store_n(&th->thread_port, s.port, __ATOMIC_RELEASE);
  ILOG(kTrap, "  thread port %#x is host tid %d", s.port, th->host_tid);
  if (s.worker) {
    t_worker = s.worker;
    // A new workqueue thread: build its upcall here, where waiting is allowed.
    bool first = true;
    while (!wq_start_regs(s.worker, s.kevent_flags, &s.regs)) {
      park_until_request(s.worker);
      sync_worker_port(th, s.worker);
      first = false;
      s.kevent_flags = 0;
    }
    (void)first;
  }
  if (s.whole_state) {
    // No pthread: no TSD to publish the port in. x18 is the guest's TSD base here, which XNU
    // leaves 0 for a thread thread_create_running makes.
    if (s.ready) sem_post(s.ready);
    wait_task_hold();
    thread_startup_leave(th);
    idroid_enter_guest_state(&s.state.x[0]);
  }
  th->tsd = s.regs.x18;
  store_thread_port(s.regs.x18, th->thread_port);
  if (s.ready) sem_post(s.ready);
  for (int32_t c; hold && (c = __atomic_load_n(&th->suspend_count, __ATOMIC_SEQ_CST)) > 0;) {
    end_if_terminating();
    futex(&th->suspend_count, FUTEX_WAIT_PRIVATE, c);
  }
  if (hold) thread_mark_started(th);
  wait_task_hold();
  thread_startup_leave(th);
  idroid_enter_guest_regs(&s.regs.x[0]);
}

// ---- workqueue ------------------------------------------------------------------

constexpr uint64_t kWqStackSize = 512 * 1024;
constexpr uint64_t kPthreadTOffset = 12 * 1024;

constexpr uint64_t kKeventListLen = 16, kKevSize = 72, kKeventDataSize = 32 * 1024;
std::atomic<bool> g_kevent_requested[2];  // [0] normal, [1] manager
std::atomic<bool> g_manager_busy{false};  // one event manager thread at a time

struct Worker {
  uint64_t stack_base;  // guard page at stack_base
  uint64_t map_size = 0;
  uint32_t port;
  uint64_t port_key = 0;
  std::atomic<uint32_t> wake{0};
  std::atomic<uint32_t> waking{0};  // in-flight WakeBatch::wake_one callers
  Request req{};
  Worker* next_idle = nullptr;
  uint64_t serving_wl = 0;
  bool is_manager = false;   // holds g_manager_busy (distinct from any workloop ID)
  bool constrained = false;  // counted in g_constrained while it runs its request
  bool blocked = false;      // temporarily outside g_active_constrained while in BlockingGuard
};

// Collects idle workers to wake after releasing g_wq_lock so SYS_futex(FUTEX_WAKE) never runs
// while holding g_wq_lock and never races with returning workers trying to lock it.
struct WakeBatch {
  Worker* workers[64];
  int count = 0;

  static void wake_one(Worker* w) {
    w->wake.store(1, std::memory_order_release);
    futex(&w->wake, FUTEX_WAKE_PRIVATE, 1);
    w->waking.fetch_sub(1, std::memory_order_release);
  }

  void push(Worker* w) {
    if (count < 64) workers[count++] = w;
    else wake_one(w);
  }

  void flush() {
    for (int i = 0; i < count; ++i) wake_one(workers[i]);
    count = 0;
  }
};

Lock g_wq_lock;
bool g_exec_draining = false;  // under g_wq_lock, through the new image's bsdthread_register
Worker* g_idle = nullptr;
std::atomic<uint32_t> g_nidle{0};  // workers on g_idle; written under g_wq_lock
constexpr int kMaxWorkers = 4096;
int g_nworkers = 0;

// XNU's admission: constrained requests (neither overcommit nor event delivery) run on
// at most wq_max_constrained_threads (WORKQUEUE_MAXTHREADS / 8) threads, blocked ones
// included, and at most ncpu runnable threads at once (matching XNU's wq_thactive_count):
// threads parked in BlockingGuard release their runnable slot so queued work still runs
// without spawning dozens of runnable workers on an 8-core SoC during dispatch_apply bursts.
constexpr int kMaxConstrained = 64;
constexpr int kMaxThreads = 512;  // WORKQUEUE_MAXTHREADS
int g_constrained = 0;
std::atomic<int> g_active_constrained{0};
constinit PendingRequests g_pending{};
constinit EventOverflow<kevent::kMaxKqs> g_event_overflow{};
std::atomic<int> g_npending_atomic{0};

int max_active_constrained() {
  int cap = g_max_active_constrained_override > 0 ? g_max_active_constrained_override
                                                  : cpu_topo::info().total;
  if (cap < 2) cap = 2;
  if (cap > kMaxConstrained) cap = kMaxConstrained;
  return cap;
}

int runnable_cap(bool for_what_draws) {
  const int cap = max_active_constrained();
  if (!g_moving_app_workers || for_what_draws) return cap;
  if (motion::switching_ms()) return motion::workers(cap, motion::kSwitchWorkers, true, false);
  return motion::workers(cap, g_moving_app_workers, motion::now_moving(), false);
}

// Work that no returning worker may come for: what is held while the screen moves (motion.h), when
// those that run have long items, and a request whose thread could not be made. A host thread sees
// to it, and is there only as long. Under g_wq_lock.
bool g_admitting = false;
std::atomic<uint32_t> g_admit_epoch{0};  // another after a fork and an exec: an older thread ends
std::atomic<int> g_admitters{0};         // such threads that have not ended: an exec waits for them
void* admit_later(void* epoch);
void need_admission() {
  if (g_admitting || g_exec_draining) return;
  pthread_t t;
  int err = EAGAIN;
  g_admitters.fetch_add(1);
  if (g_fail_admitter_create_count.load() > 0)
    g_fail_admitter_create_count.fetch_sub(1);
  else
    err = create_host_thread(&t, nullptr, admit_later, reinterpret_cast<void*>(static_cast<uintptr_t>(g_admit_epoch.load())));
  if (err) {
    g_admitters.fetch_sub(1);
    static std::atomic<bool> said{false};
    if (!said.exchange(true)) logf("ikernel: workqueue: no thread to see to held work");
    g_admission_owed.store(true);
    return;
  }
  pthread_detach(t);
  g_admission_owed.store(false);
  g_admitting = true;
}

// Under g_wq_lock. BlockingGuard also needs to see deferred event work.
void publish_pending() {
  g_npending_atomic.store(g_pending.size() + g_event_overflow.size(), std::memory_order_seq_cst);
}

bool take_pending(Request& rq) {
  if (!g_pending.size() && !g_event_overflow.size()) return false;
  const int cap = runnable_cap(g_pending.draws());
  const bool allow = g_constrained < kMaxConstrained &&
                     g_active_constrained.load(std::memory_order_seq_cst) < cap;
  const bool found = g_event_overflow.pop(g_pending, allow, rq, g_kevent_requested);
  // A stale event reservation can be consumed even if no request is returned.
  publish_pending();
  if (!found && cap < max_active_constrained() && g_pending.size()) need_admission();
  return found;
}

Request request_from_priority(uint64_t pp) {
  const auto q = qos_nice::decode_workq_request_qos(pp);
  uint32_t f = 0x00040000 /*NEWSPI*/ | 0x00004000 /*PRIO_QOS*/ | (q.upcall_qos & 0xfff);
  if (pp & qos_nice::kPrioOvercommitFlag) f |= kFlagOvercommit;
  // The cooperative pool (Swift concurrency): the worker must come up marked as such,
  // or libdispatch drains the ordinary root queue of that QoS and the tasks never run.
  if (pp & qos_nice::kPrioCooperativeFlag) f |= 0x01000000;  // COOPERATIVE
  return Request{.upcall_flags = f, .wl_id = 0, .sched_qos = q.sched_qos};
}

// Registers for entering _pthread_wqthread on a worker's stack. For a KEVENT upcall the
// events go below the pthread_t, their message data below them (xnu's layout), and
// `changes` (from THREAD_KEVENT_RETURN) are applied first. Returns false when a KEVENT
// upcall finds nothing to deliver.
bool wq_regs(const Worker& w, uint32_t flags, bool reuse, GuestRegs* out, uint64_t changes = 0,
             int nchanges = 0) {
  uint64_t self = w.stack_base + kWqStackSize + vm::kPage + kPthreadTOffset;
  GuestRegs r{};
  r.pc = g_reg.wqthread;
  r.x[0] = self;
  r.x[1] = w.port;
  r.x[2] = w.stack_base + vm::kPage;  // stack bottom (above the guard)
  r.x[3] = 0;
  r.x[5] = 0;
  r.sp = self & ~15ull;
  if (flags & kFlagWorkloop) {
    uint64_t list = self - kKeventListLen * kKevSize;
    uint64_t data = list - kKeventDataSize - 16;
    uint64_t left = 0;
    uint64_t id = w.serving_wl ? w.serving_wl : w.req.wl_id;
    int n = kevent::workloop_collect(id, changes, nchanges, list, data, kKeventDataSize, &left,
                                     reuse && w.serving_wl == id, w.port);
    if (n <= 0) {
      const_cast<Worker&>(w).serving_wl = 0;
      return false;
    }
    const_cast<Worker&>(w).serving_wl = id;
    r.x[3] = list;
    r.x[5] = static_cast<uint64_t>(n);
    r.sp = (data + left) & ~15ull;
  } else if (flags & kFlagKevent) {
    bool manager = flags & kFlagManager;
    uint64_t list = self - kKeventListLen * kKevSize;
    uint64_t data = list - kKeventDataSize;
    uint64_t left = 0;
    int n;
    if (manager) {
      // The event manager is exclusive: the thread that holds it (is_manager)
      // keeps it until a collection finds nothing; others deliver nothing.
      if (!w.is_manager) {
        bool expected = false;
        if (!g_manager_busy.compare_exchange_strong(expected, true)) {
          // The busy manager rescans when it finishes; this request is spent (left set,
          // it would swallow every later manager request).
          g_kevent_requested[1].store(false);
          return false;
        }
      }
      const_cast<Worker&>(w).serving_wl = ~0ull;  // sentinel so workloop paths never reuse it
      const_cast<Worker&>(w).is_manager = true;
      g_kevent_requested[1].store(false);
      n = kevent::workq_collect(changes, nchanges, list, data, kKeventDataSize, &left, true);
      if (n <= 0) {
        const_cast<Worker&>(w).serving_wl = 0;
        const_cast<Worker&>(w).is_manager = false;
        g_manager_busy.store(false);
        if (kevent::workq_pending(true)) kevent_request(true);
        return false;
      }
    } else {
      g_kevent_requested[0].store(false);
      bool pending;
      n = kevent::workq_collect(changes, nchanges, list, data, kKeventDataSize, &left, false, &pending);
      if (pending) kevent_request(false);
      if (n <= 0) return false;
    }
    r.x[3] = list;
    r.x[5] = static_cast<uint64_t>(n);
    r.sp = (data + left) & ~15ull;
  } else if (nchanges) {
    kevent::workq_apply(changes, nchanges);
  }
  r.x[4] = flags | 0x00200000 /*TSD_BASE_SET*/ | (reuse ? 0x00020000 /*REUSE*/ : 0);
  r.x18 = self + g_reg.tsd_offset;
  *out = r;
  // On the worker's own thread (fresh start or reuse): drop any previous item's RT/BG
  // policy and apply the request's effective scheduling QoS (the manager carries none).
  qos_nice_reset_worker((flags & 0x00004000 /*PRIO_QOS*/) ? w.req.sched_qos : 0);
  return true;
}

Worker* new_worker() {
  uint64_t size = kWqStackSize + vm::kPage + kPthreadTOffset + g_reg.pthread_size;
  uint64_t base = 0x170000000ull;
  if (g_nworkers >= kMaxWorkers) return nullptr;
  if (vm::map_anon(&base, size, 0, 1 /*ANYWHERE*/, 3) != 0) return nullptr;
  vm::protect(base, vm::kPage, 0);  // guard
  auto* w = new Worker;
  w->stack_base = base;
  w->map_size = size;
  w->port = ipc::kobject_port(mig::Kobj::kThread, 0);
  w->port_key = ipc::kobject_key(w->port, mig::Kobj::kThread);
  ++g_nworkers;
  return w;
}

// Called with g_wq_lock held: hands the request to an idle worker (queued into `batch` to
// wake after unlock) or starts a new worker thread.
// False if there is no thread for it: it is queued again then, and tried again (need_admission).
bool start_worker(const Request& rq, WakeBatch* batch) {
  if (g_exec_draining) return true;
  const bool constrained = rq.constrained();
  const int max_act = constrained ? runnable_cap(rq.draws()) : 0;
  if (constrained && (g_constrained >= kMaxConstrained ||
                      g_active_constrained.load(std::memory_order_seq_cst) >= max_act)) {
    if (g_pending.push(rq)) {
      publish_pending();
      // Dekker re-check against BlockingGuard's lock-free decrement of g_active_constrained.
      if (g_constrained < kMaxConstrained &&
          g_active_constrained.load(std::memory_order_seq_cst) < max_act) {
        g_pending.undo_constrained_push(rq);
        publish_pending();
      } else {
        if (max_act < max_active_constrained()) need_admission();
        return true;
      }
    } else {
      logf("ikernel: workqueue: constrained request dropped (queue full)");
      return true;
    }
  }
  if (!g_idle && g_nworkers >= kMaxThreads) {
    if (g_event_overflow.push(g_pending, rq))
      publish_pending();
    else if (rq.upcall_flags & kFlagKevent)
      logf("ikernel: workqueue: unexpected duplicate event reservation");
    return true;
  }
  auto again = [&] {
    static std::atomic<int> said{0};
    if (said.fetch_add(1) < 8) logf("ikernel: workqueue: no thread for a request now");
    if (g_event_overflow.push(g_pending, rq)) publish_pending();
    else logf("ikernel: workqueue: request dropped (queue full)");
    need_admission();
    return false;
  };
  if (constrained) {
    ++g_constrained;
    g_active_constrained.fetch_add(1, std::memory_order_seq_cst);
  }
  if (Worker* w = g_idle) {
    g_idle = w->next_idle;
    g_nidle.fetch_sub(1, std::memory_order_relaxed);
    w->constrained = constrained;
    w->blocked = false;
    w->req = rq;
    w->waking.fetch_add(1, std::memory_order_relaxed);
    batch->push(w);
    return true;
  }
  Worker* w = new_worker();
  if (!w) {
    if (constrained) {
      --g_constrained;
      g_active_constrained.fetch_sub(1, std::memory_order_seq_cst);
    }
    return again();
  }
  const uint32_t init_port = w->port;
  auto* s = new Start{{}, init_port, w->port_key};
  s->kevent_flags = rq.upcall_flags;
  s->worker = w;
  w->constrained = constrained;
  w->blocked = false;
  w->req = rq;
  pthread_attr_t attr;
  pthread_attr_init(&attr);
  pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
  pthread_attr_setstacksize(&attr, 64 * 1024);
  pthread_t t;
  int create_err = 0;
  if (g_fail_worker_create_count.load() > 0) {
    g_fail_worker_create_count.fetch_sub(1);
    create_err = EAGAIN;
  } else {
    ++g_starting_workers;
    create_err = create_guest_thread(&t, &attr, host_thread_main, s);
    if (create_err) --g_starting_workers;
  }
  if (create_err != 0) {
    delete s;
    if (constrained) {
      --g_constrained;
      g_active_constrained.fetch_sub(1, std::memory_order_seq_cst);
    }
    ipc::kobject_destroy(w->port);
    ipc::port_deallocate(w->port);
    vm::deallocate(w->stack_base, w->map_size);
    --g_nworkers;
    delete w;
    pthread_attr_destroy(&attr);
    return again();
  }
  pthread_attr_destroy(&attr);
  ILOG(kTrap, "  workq: new worker port %#x flags %#x", init_port, rq.upcall_flags);
  return true;
}

void* admit_later(void* epoch) {
  uint32_t failed_ms = 0;
  while (true) {
    const uint32_t ms = failed_ms ? failed_ms : motion::next_look_ms() + 1;
    const timespec t{static_cast<time_t>(ms / 1000), static_cast<long>(ms % 1000) * 1000000};
    const uint32_t mine = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(epoch));
    futex(&g_admit_epoch, FUTEX_WAIT_PRIVATE, static_cast<int>(mine), &t);  // an exec cuts it short
    WakeBatch batch;
    bool over = false;
    {
      Hold h(g_wq_lock);
      const bool old = g_admit_epoch.load() != mine;
      bool made = true;
      while (!old && made && !g_exec_draining && (g_idle || g_nworkers < kMaxThreads)) {
        Request rq;
        if (!take_pending(rq)) break;
        made = start_worker(rq, &batch);
      }
      // What is left otherwise waits behind as many workers as may run: one that returns takes it.
      // Asked of the full cap and not of the window, which may have ended since the look above.
      const bool held = g_pending.size() && (g_idle || g_nworkers < kMaxThreads) && g_constrained < kMaxConstrained &&
                        g_active_constrained.load(std::memory_order_seq_cst) < max_active_constrained();
      if (old) {
        over = true;  // g_admitting is the new program's
      } else if (g_exec_draining || (made && !held)) {
        g_admitting = false;
        over = true;
      }
      failed_ms = made ? 0 : std::min(failed_ms ? failed_ms * 2 : 2, 100u);
    }
    batch.flush();
    if (over) break;
  }
  g_admitters.fetch_sub(1);
  return nullptr;
}

// Ensures a workqueue worker still carries a live send right to its thread kobject and keeps
// w->port (and any active workloop servicer/owner record) synchronized with th->thread_port
// if the guest dropped its send right or M_thread_self_trap restored a new port name.
void sync_worker_port(ThreadHost* th, Worker* w) {
  uint32_t old_port = w->port;
  uint32_t cur = th->thread_port;
  uint64_t cur_key = cur ? ipc::kobject_key(cur, mig::Kobj::kThread) : 0;
  if (!w->port_key || cur_key != w->port_key) {
    cur = ipc::kobject_copyout_send(w->port_key, mig::Kobj::kThread);
    if (!cur) {
      if (cur_key && cur_key == th->thread_port_key) {
        cur = th->thread_port;
        w->port_key = cur_key;
      } else {
        cur = ipc::kobject_port(mig::Kobj::kThread, 0);
        w->port_key = ipc::kobject_key(cur, mig::Kobj::kThread);
      }
    }
    __atomic_store_n(&th->thread_port_key, w->port_key, __ATOMIC_RELEASE);
    __atomic_store_n(&th->thread_port, cur, __ATOMIC_RELEASE);
  }
  if (old_port != cur) {
    if (w->serving_wl && !w->is_manager)
      kevent::workloop_rebind_thread(w->serving_wl, old_port, cur);
    w->port = cur;
  }
}

// Blocks until start_worker hands this worker a request (w->req).
void park_until_request(Worker* w) {
  uint32_t place = 0;  // on g_idle, from its far end
  WakeBatch batch;
  struct FlushLast {  // past the Hold below
    WakeBatch& batch;
    ~FlushLast() { batch.flush(); }
  } flush_last{batch};
  t_constrained_worker = false;
  {
    Hold h(g_wq_lock);
    if (w->constrained) {
      --g_constrained;
      if (!w->blocked) g_active_constrained.fetch_sub(1, std::memory_order_seq_cst);
      w->constrained = false;
      w->blocked = false;
    }
    // A waiting request this thread may run: take it instead of parking.
    if (take_pending(w->req)) {
      const bool c = w->req.constrained();
      if (c) {
        ++g_constrained;
        g_active_constrained.fetch_add(1, std::memory_order_seq_cst);
      }
      w->constrained = c;
      w->blocked = false;
      t_constrained_worker = c;
      // More may run than when the others were queued: the screen came to rest (motion.h). Each
      // that comes back starts one, so the workers double until the cap or the queue's end.
      if (Request rq; g_moving_app_workers && (g_idle || g_nworkers < kMaxThreads) && take_pending(rq))
        start_worker(rq, &batch);
      return;
    }
    w->wake.store(0, std::memory_order_release);
    w->next_idle = g_idle;
    g_idle = w;
    place = g_nidle.fetch_add(1, std::memory_order_relaxed) + 1;
  }
  // A request often follows soon after the last (a workloop's next message): watched for, it
  // costs start_worker no wake of this thread on another CPU. It goes to the last to park, so
  // no other watches.
  while (!w->wake.load(std::memory_order_acquire)) {
    end_if_terminating();
    if (!shm::spin_for_change(shm::SpinSite::kWorker, 0, &w->wake, 0, nullptr, &g_nidle,
                              place))
      futex(&w->wake, FUTEX_WAIT_PRIVATE, 0);
  }
  t_constrained_worker = w->constrained;
}

void wake_pending_after_block() {
  const int saved_errno = errno;
  WakeBatch batch;
  {
    Hold h(g_wq_lock);
    if (!g_idle && g_nworkers >= kMaxThreads) {
      errno = saved_errno;
      return;
    }
    Request rq;
    if (take_pending(rq)) start_worker(rq, &batch);
  }
  batch.flush();
  errno = saved_errno;
}

void blocking_enter_impl(bool* active) {
  Worker* w = t_worker;
  if (!w || !w->constrained || w->blocked) return;
  w->blocked = true;
  *active = true;
  g_active_constrained.fetch_sub(1, std::memory_order_seq_cst);
  if (__builtin_expect(g_npending_atomic.load(std::memory_order_seq_cst) > 0, 0))
    wake_pending_after_block();
}

void blocking_leave_impl(bool active) {
  if (!active) return;
  Worker* w = t_worker;
  if (!w || !w->blocked) return;
  w->blocked = false;
  if (w->constrained) g_active_constrained.fetch_add(1, std::memory_order_seq_cst);
}

struct BlockingHookInit {
  BlockingHookInit() {
    g_blocking_enter = blocking_enter_impl;
    g_blocking_leave = blocking_leave_impl;
  }
} g_blocking_hook_init;

GuestRegs wq_idle_regs(const Worker* w) {
  const uint64_t self = w->stack_base + kWqStackSize + vm::kPage + kPthreadTOffset;
  GuestRegs r{};
  r.pc = g_reg.wqthread;
  r.x[0] = self;
  r.x[1] = w->port;
  r.x[2] = w->stack_base + vm::kPage;
  r.sp = self & ~15ull;
  r.x18 = self + g_reg.tsd_offset;
  return r;
}

bool wq_start_regs(Worker* w, uint32_t flags, GuestRegs* r) {
  t_constrained_worker = w->constrained;
  if (!flags) flags = w->req.upcall_flags;
  return wq_regs(*w, flags, false, r);
}

void restart(trap::Ctx& c, const GuestRegs& r) {
  auto& m = c.uc->uc_mcontext;
  for (int i = 0; i < 31; ++i) m.regs[i] = 0;
  for (int i = 0; i < 8; ++i) m.regs[i] = r.x[i];
  m.regs[18] = r.x18;
  m.sp = r.sp;
  m.pc = r.pc;
  c.th->tsd = r.x18;
  store_thread_port(r.x18, c.th->thread_port);
}

// WQOPS_THREAD_RETURN / THREAD_KEVENT_RETURN: apply returned changes, deliver more
// events at once if there are some, else park until a request arrives and restart
// _pthread_wqthread with REUSE by rewriting the saved context. Returns false when
// called from a non-workqueue thread (or a forked child whose worker table was reset).
bool park_worker(trap::Ctx& c, uint64_t changes, int nchanges, bool kevent_thread, bool workloop = false) {
  Worker* w = t_worker;
  if (!w || !c.th) return false;
  sync_worker_port(c.th, w);
  // A signal the last work item opened is closed again, as XNU does on every return.
  const uint32_t closed = c.th->guest_sigmask | (kWorkerSigmask & ~g_worker_open_signals.load());
  if (closed != c.th->guest_sigmask) guest_signals_set_mask(c.th, closed);
  // XNU clears the adopted thread voucher on every workqueue return/park so a
  // persona voucher adopted for one work item never leaks onto the next recycled item.
  if (ipc::own_thread_has_voucher(w->port_key)) ipc::thread_set_voucher_by_key(w->port_key, 0);
  GuestRegs r;
  if (workloop) {
    // Same workloop again if it still has work (its changes applied first).
    if (wq_regs(*w, w->req.upcall_flags | kFlagWorkloop | kFlagKevent, true, &r, changes, nchanges)) {
      restart(c, r);
      return true;
    }
    w->serving_wl = 0;
    w->is_manager = false;
    while (true) {
      park_until_request(w);
      sync_worker_port(c.th, w);
      if (wq_regs(*w, w->req.upcall_flags, true, &r)) break;
    }
    restart(c, r);
    return true;
  }
  if (kevent_thread && wq_regs(*w, w->req.upcall_flags | kFlagKevent, true, &r, changes, nchanges)) {
    // more events of the same kind: deliver at once
    restart(c, r);
    return true;
  }
  if (!kevent_thread && nchanges) {
    GuestRegs ignored;
    wq_regs(*w, 0, true, &ignored, changes, nchanges);
  }
  while (true) {
    park_until_request(w);
    sync_worker_port(c.th, w);
    if (wq_regs(*w, w->req.upcall_flags, true, &r)) break;
  }
  restart(c, r);
  return true;
}

}  // namespace

void workloop_request(uint64_t id, int32_t qos) {
  // Called with the kevent lock held; one request per idle workloop (it is marked as
  // being served when a thread collects it).
  const auto q = qos_nice::decode_workq_request_qos(static_cast<uint32_t>(qos));
  ILOG(kTrap, "  workq: workloop %#llx request qos %u (sched %u)",
       (unsigned long long)id, q.upcall_qos, q.sched_qos);
  WakeBatch batch;
  {
    Hold h(g_wq_lock);
    Request rq{.upcall_flags = 0x00040000 | 0x00004000 | q.upcall_qos | kFlagKevent | kFlagWorkloop,
               .wl_id = id,
               .sched_qos = q.sched_qos};
    start_worker(rq, &batch);
  }
  batch.flush();
}

void settle_admission() {
  static std::atomic<uint32_t> last{0};
  const uint32_t began = motion::now_ms();
  if (last.exchange(began) == began) return;  // one try a millisecond, of all threads
  const int saved = errno;
  for (uint32_t ms = 2;; ms = std::min(ms * 2, 100u)) {
    WakeBatch batch;
    bool alone;
    {
      Hold h(g_wq_lock);
      g_admission_owed.store(false);
      while (!g_exec_draining && (g_idle || g_nworkers < kMaxThreads)) {
        Request rq;
        if (!take_pending(rq) || !start_worker(rq, &batch)) break;
      }
      alone = !g_nworkers;
    }
    batch.flush();
    if (!g_admission_owed.load() || !alone) break;  // a worker there is comes back for the rest
    if (motion::now_ms() - began > 5000) {
      logf("ikernel: workqueue: no thread for 5 s, and work waits for one");
      break;
    }
    const timespec t{0, static_cast<long>(ms) * 1000000};
    nanosleep(&t, nullptr);
  }
  errno = saved;
}

int active_constrained_count() { return g_active_constrained.load(std::memory_order_seq_cst); }

int worker_count() {
  Hold h(g_wq_lock);
  return g_nworkers;
}

static void reset_workers() {
  t_worker = nullptr;
  t_constrained_worker = false;
  new (&g_override_lock) Lock();
  memset(g_overrides, 0, sizeof g_overrides);
  g_noverrides.store(0);
  if (ThreadHost* th = self_thread()) {  // who pushed it has gone
    th->nice_lock = 0;
    th->pushed = 0;
    memset(th->pushes, 0, sizeof th->pushes);
    th->dispatch_qos = 0;
    th->pushing = 0;
  }
  // The child's one thread may inherit elevated or background niceness: reset to base.
  qos_nice_reset_self();
  g_starting_workers.store(0);
  g_idle = nullptr;
  g_nidle.store(0, std::memory_order_relaxed);
  g_nworkers = 0;
  g_constrained = 0;
  g_active_constrained.store(0, std::memory_order_relaxed);
  g_admitting = false;
  g_admission_owed.store(false);
  g_admitters.store(0);
  g_admit_epoch.fetch_add(1);
  g_pending.clear();
  g_event_overflow.clear();
  g_npending_atomic.store(0, std::memory_order_relaxed);
  g_kevent_requested[0].store(false);
  g_kevent_requested[1].store(false);
  g_manager_busy.store(false);  // The parent's event manager cannot collect for the child.
}

void reset_after_fork() {
  new (&g_wq_lock) Lock();
  g_exec_draining = false;
  reset_workers();
  threads_retired_reset();
}

int allow_worker_signals(uint32_t mask) {
  if (mask & ~kWorkerSigmask) return darwin::EINVAL_;
  g_worker_open_signals.fetch_or(mask);
  return 0;
}

void registered() {
  Hold h(g_wq_lock);
  g_exec_draining = false;
}

void kill_others() {
  {
    // Host kevent helpers survive exec. Synchronize with any creation in
    // progress and keep their worker requests out until registration.
    Hold h(g_wq_lock);
    g_exec_draining = true;
    g_admit_epoch.fetch_add(1);
  }
  // It reads this program's role and CPUs as it starts, which the next one's exec writes.
  futex(&g_admit_epoch, FUTEX_WAKE_PRIVATE, INT32_MAX);
  for (int tries = 0; tries < 2000; ++tries) {
    if (stop_exec_siblings() && !g_starting_workers.load() && !g_admitters.load() && stop_exec_siblings()) {
      Hold h(g_wq_lock);
      reset_workers();
      return;
    }
    usleep(2000);
  }
  // Past the point of no return: some threads may have already exited.
  fatal("exec: threads of the old image did not exit");
}

void kevent_request(bool manager) {
  if (manager && g_manager_busy.load()) return;  // the busy manager collects on return
  if (g_kevent_requested[manager].load()) return;
  WakeBatch batch;
  {
    Hold h(g_wq_lock);
    // Publish the reservation and enqueue together: a returning worker
    // must not spend a new reservation on an old slot mid-enqueue.
    if (g_exec_draining || g_kevent_requested[manager].exchange(true)) return;
    ILOG(kTrap, "  workq: kevent request%s", manager ? " (manager)" : "");
    // The manager thread carries no QoS; a kevent thread runs at default QoS (4).
    Request rq{};
    if (manager) {
      rq.upcall_flags = 0x00040000 | kFlagKevent | kFlagManager;
    } else {
      rq.upcall_flags = 0x00040000 | 0x00004000 | qos_nice::kQosDefault | kFlagKevent;
      rq.sched_qos = qos_nice::kQosDefault;
    }
    start_worker(rq, &batch);
  }
  batch.flush();
}

namespace {
int start(Start* s) {
  sem_t ready;
  if (sem_init(&ready, 0, 0)) {
    int err = errno;
    delete s;
    return err;
  }
  s->ready = &ready;
  if (ThreadHost* cur = current_thread()) s->sigmask = cur->guest_sigmask;
  pthread_attr_t attr;
  pthread_attr_init(&attr);
  pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
  pthread_attr_setstacksize(&attr, 64 * 1024);
  pthread_t t;
  int err = create_guest_thread(&t, &attr, host_thread_main, s);
  pthread_attr_destroy(&attr);
  if (err) {
    delete s;
  } else {
    // A decoder may query the port as soon as pthread_create returns. The host pthread
    // existing is not enough: thread_prepare must have registered it and the child must
    // have published both its port and the TSD slot pthread_join reads.
    while (sem_wait(&ready))
      if (errno != EINTR) fatal("waiting for guest thread");
  }
  sem_destroy(&ready);
  return err;
}
}  // namespace

int spawn(const GuestRegs& r, uint32_t port, bool suspended, uint32_t initial_policy_state) {
  auto* s = new Start{r, port, ipc::kobject_key(port, mig::Kobj::kThread)};
  s->initial_policy_state = initial_policy_state;
  s->suspended = suspended;
  return start(s);
}

int spawn_state(const GuestState& st, uint32_t port) {
  auto* s = new Start{GuestRegs{}, port, ipc::kobject_key(port, mig::Kobj::kThread)};
  s->whole_state = true;
  s->state = st;
  return start(s);
}

// bsdthread_create(func, func_arg, stack, pthread, flags)
trap::Sys bsdthread_create(trap::Ctx& c, const uint64_t* a) {
  uint32_t flags = static_cast<uint32_t>(a[4]);
  if (!(flags & 0x01000000)) return trap::Sys::fail(darwin::EINVAL_);  // PTHREAD_START_CUSTOM
  const bool suspended = flags & 0x20000000u;                          // PTHREAD_START_SUSPENDED
  const uint32_t init_state = qos_nice::decode_bsdthread_create_state(flags);
  flags &= ~0x20000000u;
  flags |= 0x10000000;                                                 // TSD_BASE_SET
  const uint64_t tsd_base = a[3] + g_reg.tsd_offset;
  const uint64_t port_slot = tsd_base + g_reg.mach_thread_self_offset;
  uint64_t sig = 0;
  uint32_t saved_port = 0;
  if (!a[3] || !trap::copy_in(&sig, a[3], sizeof sig) ||
      !trap::copy_in(&saved_port, port_slot, sizeof saved_port) ||
      !trap::copy_out(port_slot, &saved_port, sizeof saved_port))
    return trap::Sys::fail(darwin::EFAULT_);
  uint32_t port = ipc::kobject_port(mig::Kobj::kThread, 0);
  GuestRegs r{};
  r.pc = g_reg.thread_start;
  r.x[0] = a[3];  // pthread_t
  r.x[1] = port;
  r.x[2] = a[0];  // func
  r.x[3] = a[1];  // arg
  r.x[4] = a[2];  // stack
  r.x[5] = flags;
  r.sp = a[2];
  r.x18 = tsd_base;
  ILOG(kTrap, "  bsdthread_create: port %#x pthread %#llx sig %#llx flags %#x", port,
       (unsigned long long)a[3], (unsigned long long)sig, flags);
  if (int err = spawn(r, port, suspended, init_state)) {
    ipc::kobject_destroy(port);
    ipc::port_deallocate(port);
    return trap::Sys::fail(darwin::err(err));
  }
  return trap::Sys::ok(a[3]);
}

void finish_exiting_worker(Worker* w) {
  if (!w) return;
  const bool was_manager = w->is_manager;
  bool was_constrained = false;
  {
    Hold h(g_wq_lock);
    if (w->constrained) {
      was_constrained = true;
      --g_constrained;
      if (!w->blocked) g_active_constrained.fetch_sub(1, std::memory_order_seq_cst);
      w->constrained = false;
      w->blocked = false;
    }
    if (g_nworkers > 0) --g_nworkers;
  }
  if (was_constrained) t_constrained_worker = false;
  if (was_manager) {
    // Release g_wq_lock before calling into kevent (lock order: kevent -> g_wq_lock).
    g_manager_busy.store(false, std::memory_order_release);
    if (kevent::workq_pending(true)) kevent_request(true);
  }
  if (g_npending_atomic.load(std::memory_order_seq_cst) > 0) wake_pending_after_block();
  while (w->waking.load(std::memory_order_acquire) != 0) sched_yield();
  delete w;
}

// bsdthread_terminate(stackaddr, size, kthport, sem)
trap::Sys bsdthread_terminate(trap::Ctx& c, const uint64_t* a) {
  if (a[0] && a[1]) vm::deallocate(a[0], a[1]);
  if (a[3]) ipc::semaphore_signal(static_cast<uint32_t>(a[3]), false);
  // Destroy the dying thread's actual kThread port by its stable key so its adopted
  // voucher and port are released even if the guest dropped its original send-right name,
  // while releasing the libpthread-supplied name a[2] separately as XNU does.
  uint64_t own_key = c.th ? __atomic_load_n(&c.th->thread_port_key, __ATOMIC_ACQUIRE) : 0;
  if (!own_key && c.th && c.th->thread_port)
    own_key = ipc::kobject_key(c.th->thread_port, mig::Kobj::kThread);
  if (own_key) ipc::kobject_destroy_key(own_key);
  if (a[2]) {
    const uint32_t kthport = static_cast<uint32_t>(a[2]);
    if (!own_key) ipc::kobject_destroy(kthport);
    ipc::port_deallocate(kthport);
  }
  if (gettid() == getpid()) {
    // The main thread (dispatch_main): a host leader that exits turns the process into
    // a zombie in /proc while its threads run on. Park it instead. It is no thread of the
    // program's any more: it takes none of its signals, for which the host would choose it first.
    guest_signals_set_mask(c.th, ~0u);
    while (true) {
      end_if_terminating();
      shm::wait_for_signal();
    }
  }
  if (Worker* w = t_worker) {
    t_worker = nullptr;
    finish_exiting_worker(w);
  }
  thread_retire();
  pthread_exit(nullptr);
}

// workq_kernreturn(options, item, affinity, prio)
trap::Sys workq_kernreturn(trap::Ctx& c, const uint64_t* a) {
  uint32_t op = static_cast<uint32_t>(a[0]);
  switch (op) {
    case 0x020:  // WQOPS_QUEUE_REQTHREADS(n = a[2], priority = a[3])
    case 0x030: {
      int n = static_cast<int>(a[2]);
      Request rq = request_from_priority(a[3]);
      WakeBatch batch;
      {
        Hold h(g_wq_lock);
        for (int i = 0; i < n; ++i) start_worker(rq, &batch);
      }
      batch.flush();
      if (g_admission_owed.load(std::memory_order_relaxed)) settle_admission();
      return trap::Sys::ok();
    }
    case 0x004:  // WQOPS_THREAD_RETURN: park; never returns to the caller
      if (!park_worker(c, 0, 0, false)) return trap::Sys::fail(darwin::EINVAL_);
      return trap::Sys::ok(c.x()[0], c.x()[1]);  // keeps the new x0/x1
    case 0x100:  // WQOPS_THREAD_WORKLOOP_RETURN(eventlist, nevents)
      if (!park_worker(c, a[1], static_cast<int>(a[2]), false, true))
        return trap::Sys::fail(darwin::EINVAL_);
      return trap::Sys::ok(c.x()[0], c.x()[1]);
    case 0x040:  // WQOPS_THREAD_KEVENT_RETURN(eventlist, nevents)
      if (!park_worker(c, a[1], static_cast<int>(a[2]), true))
        return trap::Sys::fail(darwin::EINVAL_);
      return trap::Sys::ok(c.x()[0], c.x()[1]);
    case 0x010:  // QUEUE_NEWSPISUPP
    case 0x080:  // SET_EVENT_MANAGER_PRIORITY
    case 0x400:  // SETUP_DISPATCH
      return trap::Sys::ok();
    case 0x200:  // SHOULD_NARROW
      return trap::Sys::ok(0);
    default:
      ILOG(kMissing, "workq_kernreturn op %#x", op);
      return trap::Sys::fail(darwin::ENOTSUP_);
  }
}

}  // namespace idroid::threads
