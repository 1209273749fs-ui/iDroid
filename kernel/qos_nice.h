// SPDX-License-Identifier: GPL-3.0-or-later

// Pure XNU QoS / Mach thread policy decoding and Linux nice delta mapping.
// Constants follow XNU bsd/pthread/{bsdthread,priority}_private.h,
// osfmk/mach/{policy,thread_policy,thread_policy_private}.h, and osfmk/kern/sched.h.
#pragma once
#include <cstdint>
#include <string_view>

namespace idroid::qos_nice {

enum : uint32_t {
  kQosUnspecified = 0, kQosMaintenance = 1, kQosBackground = 2, kQosUtility = 3,
  kQosDefault = 4, kQosUserInitiated = 5, kQosUserInteractive = 6, kQosLast = 7,
  kPrioOvercommitFlag = 0x80000000u, kPrioSchedPriFlag = 0x20000000u,
  kPrioCooperativeFlag = 0x08000000u, kPrioEventManagerFlag = 0x02000000u,
  kPrioOverrideQosFlag = 0x00800000u, kPrioValidQosClassMask = 0x00003f00u,
  kPrioQosClassShift = 8, kPrioOverrideQosMask = 0x003fc000u, kPrioQosOverrideShift = 14,
  kPrioRelpriMask = 0x000000ffu,
  kPthreadStartSetSched = 0x02000000u, kPthreadStartQosClass = 0x08000000u,
  kPthreadStartQosMask = 0x00ffffffu, kPthreadStartPolicyShift = 16,
  kPthreadStartPolicyMask = 0xffu, kPthreadStartImportanceMask = 0xffffu,
  kStateQosMask = 0x7u, kStateRealtimeBit = 0x10u, kStateBackgroundBit = 0x20u,
  kStateImportanceShift = 8, kStateImportanceMask = 0xff00u,
  kPolicyStandard = 1, kPolicyTimeConstraint = 2, kPolicyPrecedence = 3, kPolicyAffinity = 4,
  kPolicyBackground = 5, kPolicyLatencyQos = 7, kPolicyThroughputQos = 8, kPolicyQos = 9,
  kPolicyTimeConstraintWithPriority = 10, kThreadPolicyStateMax = 16,
  kPolicyTimeshare = 1, kPolicyRr = 2, kPolicyFifo = 4,
  kPolicyTimeshareBaseCount = 1, kPolicyRrBaseCount = 2, kPolicyFifoBaseCount = 1,
  kPolicyBaseMax = 5, kPolicyLimitMax = 1,
};
enum : uint64_t {
  kCtlSetSelf = 0x100, kCtlQosMaxParallelism = 0x800,
  kSetSelfQosFlag = 0x01, kSetSelfVoucherFlag = 0x02, kSetSelfFixedPriorityFlag = 0x04,
  kSetSelfTimeshareFlag = 0x08, kSetSelfQosOverrideFlag = 0x40,
};
// Deltas relative to base nice (0 on Android); host display/touch/audio stay at -8. On XNU a
// thread of a higher band runs before every thread of a lower one, where Linux only gives it a
// larger share, 1.25 times a step: user-initiated work, of which an app opening has a thread for
// each core, stands four steps behind the thread that draws (with every CPU busy as Photos opened
// on an XRING O3, two steps left the threads of the UI waiting for a CPU as long as they ran).
inline constexpr int kNiceRealtime = -7, kNiceHighPriority = -6, kNiceUserInteractive = -5;
inline constexpr int kNiceUserInitiated = -1, kNiceDefault = 0, kNiceUtility = 2, kNiceBackground = 6;
// Of every thread of a daemon that is still busy with the start's work, and of one that others wait
// for then (start_order.h): behind the threads that draw.
inline constexpr int kNiceLast = 12, kNiceFirst = -4;
inline constexpr int kGuestNiceFloor = -7;
inline constexpr int kMinRelpri = -15, kDarwinEinval = 22;
// XNU osfmk/kern/sched.h user-thread priority bands (BASEPRI_DEFAULT = 31, MAXPRI_USER = 63).
inline constexpr int32_t kMinPri = 0, kMaxPriThrottle = 4, kBasePriUtility = 20, kBasePriDefault = 31;
inline constexpr int32_t kBasePriUserInitiated = 37, kBasePriUserInteractive = 46, kBasePriControl = 48;
inline constexpr int32_t kMaxPriUser = 63, kMaxPri = 127;
inline constexpr int32_t kPolicyDarwinBg = 0x1000;
inline constexpr int32_t kKernSuccess = 0, kKernInvalidArgument = 4, kKernInvalidPolicy = 28;

// What this process is to the UI, where its threads' own classes do not say it.
enum class Role : uint8_t {
  kNone = 0,
  // The Home Screen and the compositor. XNU gives them the task roles TASK_CONTROL_APPLICATION and
  // TASK_GRAPHICS_SERVER, whose threads without a class start from BASEPRI_CONTROL or above, not
  // from BASEPRI_DEFAULT.
  kShell,
  // A service whose answers the Home Screen's main thread waits for (runningboardd, as an app
  // opens). On XNU the waiter's class overrides that of the thread that answers; there is no such
  // override here, so its threads are never put behind an app's workers.
  kShellService,
  // A daemon launchd starts as adaptive or background, or one whose work nothing on the screen
  // waits for: XNU clamps the first two below the default band until something boosts them.
  kDaemon,
  // A program of the Home Screen's. Its main thread and its interactive ones draw. What it gave
  // libdispatch in a lower class runs on XNU only where those of the Home Screen, the compositor
  // and the app itself leave a CPU; a thread that asked for no class is left alone (a game's
  // renderer is often one).
  kApp,
  // What prepares pictures that another process shows: the wallpapers' and the widgets' extensions,
  // and the service that asks the widgets for theirs. They start all at once as the Home Screen
  // comes up, each with a main thread of the interactive class. On an XRING O3 they took 25 s of CPU
  // on the fast cores in the 20 s after a start, with every CPU busy, and the Home Screen's main
  // thread waited 4.4 s for one, as long as the first app's opening was seen to stutter. Here
  // nobody waits for the picture: what is on the screen moves meanwhile.
  kSnapshot,
};
inline constexpr int kDaemonStep = 3, kAppWorkerStep = 4, kSnapshotStep = 3;

constexpr bool has(std::string_view s, std::string_view part) { return s.find(part) != s.npos; }
// By the program's path: the names Apple gives those extensions' bundles, and any app's widgets
// after them. Not every extension: a keyboard or a share sheet is what the user touches.
constexpr bool makes_snapshots(std::string_view path) {
  const size_t slash = path.rfind('/');
  const std::string_view name = slash == path.npos ? path : path.substr(slash + 1);
  if (name == "chronod" || name.starts_with("WidgetRenderer")) return true;
  const size_t end = path.rfind(".appex/");
  if (end == path.npos) return false;
  const size_t start = path.rfind('/', end);
  const std::string_view bundle = path.substr(start == path.npos ? 0 : start + 1, end - (start == path.npos ? 0 : start + 1));
  return has(bundle, "Poster") || has(bundle, "Widget") || has(bundle, "widget") || bundle.ends_with("Face");
}

// How Linux chooses between a thread and the one that runs as it wakes. A thread that draws asks
// for a short slice: EEVDF (Linux 6.6) runs the eligible thread of the earliest deadline, and from
// 6.12 one of a shorter slice takes the CPU as it wakes. A thread of bulk work is SCHED_BATCH,
// which never takes the CPU of a running one as it wakes. An older kernel ignores the slice.
enum class Pick : int32_t { kUnset = 0, kNormal, kDraws, kBulk };
inline constexpr uint64_t kDrawSliceNs = 300'000;
constexpr Pick pick_of(int delta, uint32_t st, Role role, bool main) {
  if (delta <= kNiceUserInteractive) return Pick::kDraws;
  if (role == Role::kDaemon || role == Role::kSnapshot) return Pick::kBulk;
  // The Home Screen's: it packs an app's picture away as the app closes (libate, 2 s of CPU in 20 s
  // of openings), at its own share but not ahead of a running thread.
  if (role == Role::kShell && !main) return Pick::kBulk;
  if (role == Role::kApp && !main && delta > kNiceDefault && (st & (kStateQosMask | kStateBackgroundBit)))
    return Pick::kBulk;
  return Pick::kNormal;
}

enum class PolicyOp : uint8_t {
  kNoop = 0, kSetRealtime, kResetStandard, kSetFixed, kSetQos, kSetBackground,
  kSetPrecedence, kSetLegacyPolicy,
};
struct PolicyAction {
  int32_t kr = kKernSuccess;
  PolicyOp op = PolicyOp::kNoop;
  uint32_t value = 0;
  int32_t importance = 0;
};
struct DecodedPriority { uint32_t qos = 0, override_qos = 0; int relpri = 0; bool relpri_valid = false, has_override_bits = false; };
struct WorkqRequestQos { uint32_t upcall_qos = kQosDefault, sched_qos = kQosDefault; };
struct SetSelfAction { int err = 0; uint32_t qos = 0; bool update_qos = false, clear_rt = false; };

constexpr int clamp_nice(int v) { return v < -20 ? -20 : (v > 19 ? 19 : v); }
// Keep guest boosts strictly behind host display/touch/audio (-8) even when base_nice < 0;
// when base_nice is already at or below kGuestNiceFloor, cap boosts at base_nice so higher
// QoS never goes below default while positive demotions still raise nice.
constexpr int target_nice(int base_nice, int min_nice, int delta) {
  const int base = clamp_nice(base_nice);
  int target = clamp_nice(base + delta);
  const int floor = base < kGuestNiceFloor ? base : kGuestNiceFloor;
  if (target < floor) target = floor;
  if (target < min_nice) target = min_nice;
  return clamp_nice(target);
}
constexpr int nice_for_qos(uint32_t qos) {
  return qos == kQosMaintenance || qos == kQosBackground ? kNiceBackground
         : qos == kQosUtility ? kNiceUtility
         : qos == kQosUserInitiated ? kNiceUserInitiated
         : qos == kQosUserInteractive ? kNiceUserInteractive : kNiceDefault;
}
constexpr int32_t clamp_importance(int32_t imp) {
  return imp < -kMaxPri ? -kMaxPri : (imp > kMaxPri ? kMaxPri : imp);
}
// Matches XNU thread_recompute_priority: base_pri = clamp(BASEPRI_DEFAULT + clamp(importance, -MAXPRI, MAXPRI), 0, MAXPRI_USER).
constexpr int nice_for_importance(int32_t imp) {
  int32_t pri = kBasePriDefault + clamp_importance(imp);
  if (pri < kMinPri) pri = kMinPri;
  if (pri > kMaxPriUser) pri = kMaxPriUser;
  if (pri >= kBasePriControl) return kNiceHighPriority;
  if (pri >= kBasePriUserInteractive) return kNiceUserInteractive;
  if (pri >= kBasePriUserInitiated) return kNiceUserInitiated;
  if (pri > kBasePriUtility) return kNiceDefault;
  if (pri > kMaxPriThrottle) return kNiceUtility;
  return kNiceBackground;
}
// The initial class bsdthread_register reports to libpthread, with relative priority zero.
constexpr uint32_t main_class(bool app) { return app ? kQosUserInteractive : kQosDefault; }
constexpr uint32_t main_priority(bool app) {
  return (1u << (kPrioQosClassShift + main_class(app) - 1)) | kPrioRelpriMask;
}
constexpr uint32_t pack_state(uint32_t qos, bool rt, bool bg, int32_t importance = 0) {
  const uint32_t imp = static_cast<uint8_t>(static_cast<int8_t>(clamp_importance(importance)));
  return (qos < kQosLast ? qos : 0u) | (rt ? kStateRealtimeBit : 0u) | (bg ? kStateBackgroundBit : 0u) |
         (imp << kStateImportanceShift);
}
constexpr int32_t unpack_importance(uint32_t st) {
  return static_cast<int8_t>((st & kStateImportanceMask) >> kStateImportanceShift);
}
constexpr uint32_t with_importance(uint32_t st, int32_t importance) {
  const uint32_t imp = static_cast<uint8_t>(static_cast<int8_t>(clamp_importance(importance)));
  return (st & ~kStateImportanceMask) | (imp << kStateImportanceShift);
}
constexpr int effective_nice_delta(uint32_t st) {
  if (st & kStateBackgroundBit) return kNiceBackground;
  if (st & kStateRealtimeBit) return kNiceRealtime;
  const uint32_t qos = st & kStateQosMask;
  return qos ? nice_for_qos(qos) : nice_for_importance(unpack_importance(st));
}
// The same, of a thread (`main`: the process's first) of a process of this role.
constexpr int effective_nice_delta(uint32_t st, Role role, bool main) {
  const int delta = effective_nice_delta(st);
  switch (role) {
    case Role::kShell: {
      if (st & kStateBackgroundBit) return delta;
      // Its main thread draws and answers touches whatever policy it asked for itself.
      if (main) return delta < kNiceHighPriority ? delta : kNiceHighPriority;
      if (st & (kStateRealtimeBit | kStateQosMask)) return delta;
      return nice_for_importance(unpack_importance(st) + (kBasePriControl - kBasePriDefault));
    }
    case Role::kShellService: return delta < kNiceUserInitiated ? delta : kNiceUserInitiated;
    case Role::kDaemon: return delta < kNiceDefault ? delta : delta + kDaemonStep;
    case Role::kSnapshot: return (delta < kNiceDefault ? kNiceDefault : delta) + kSnapshotStep;
    case Role::kApp:
      return main || delta <= kNiceUserInteractive || !(st & (kStateQosMask | kStateBackgroundBit))
                 ? delta : delta + kAppWorkerStep;
    default: return delta;
  }
}
// Where a push to `qos` by another thread of the process takes one: that class's own place, but in
// a program that prepares pictures no nearer the front than any thread of it stands. Its main
// thread, of the interactive class, pushes its workers past everything else otherwise.
constexpr int pushed_nice_delta(uint32_t qos, Role role) {
  return role == Role::kSnapshot ? effective_nice_delta(pack_state(qos, false, false), role, false)
                                 : nice_for_qos(qos);
}
constexpr uint32_t apply_policy_state(uint32_t st, PolicyAction act) {
  switch (act.op) {
    case PolicyOp::kSetRealtime: return st | kStateRealtimeBit;
    case PolicyOp::kResetStandard: return st & ~kStateRealtimeBit;
    case PolicyOp::kSetFixed: return st & ~(kStateRealtimeBit | kStateQosMask);
    case PolicyOp::kSetQos: return (st & ~kStateQosMask) | (act.value < kQosLast ? act.value : 0u);
    case PolicyOp::kSetBackground: return act.value ? (st | kStateBackgroundBit) : (st & ~kStateBackgroundBit);
    case PolicyOp::kSetPrecedence: return with_importance(st & ~kStateQosMask, act.importance);
    case PolicyOp::kSetLegacyPolicy:
      return (st & kStateRealtimeBit) ? st : with_importance(st & ~kStateQosMask, act.importance);
    default: return st;
  }
}
constexpr uint32_t apply_set_self_state(uint32_t st, SetSelfAction act) {
  if (act.update_qos) st = (st & ~kStateQosMask) | (act.qos < kQosLast ? act.qos : 0u);
  if (act.clear_rt) st &= ~kStateRealtimeBit;
  return st;
}

inline DecodedPriority decode_pthread_priority(uint64_t pp) {
  DecodedPriority out{};
  const uint32_t p = static_cast<uint32_t>(pp);
  if (p & (kPrioSchedPriFlag | kPrioEventManagerFlag)) return out;
  if (const uint32_t qb = (p & kPrioValidQosClassMask) >> kPrioQosClassShift) {
    out.qos = static_cast<uint32_t>(__builtin_ctz(qb)) + 1u;
    out.relpri = static_cast<int>(static_cast<int8_t>(p & kPrioRelpriMask)) + 1;
    out.relpri_valid = out.relpri <= 0 && out.relpri >= kMinRelpri;
  }
  if (p & kPrioOverrideQosFlag) {
    if (const uint32_t ob = (p & kPrioOverrideQosMask) >> kPrioQosOverrideShift) {
      out.has_override_bits = true;
      const uint32_t oq = static_cast<uint32_t>(__builtin_ctz(ob)) + 1u;
      if (oq < kQosLast) out.override_qos = oq;
    }
  }
  return out;
}

inline WorkqRequestQos decode_workq_request_qos(uint64_t pp) {
  const DecodedPriority d = decode_pthread_priority(pp);
  const uint32_t base = d.qos ? d.qos : kQosDefault;
  return {base, d.override_qos > base ? d.override_qos : base};
}

inline SetSelfAction decode_bsdthread_set_self(uint64_t priority, uint64_t flags) {
  SetSelfAction act{};
  if (flags & (kSetSelfQosFlag | kSetSelfQosOverrideFlag)) {
    if (!(flags & kSetSelfQosFlag)) return {kDarwinEinval};
    const DecodedPriority d = decode_pthread_priority(priority);
    if (!d.qos || !d.relpri_valid) return {kDarwinEinval};
    uint32_t eff = d.qos;
    if (flags & kSetSelfQosOverrideFlag) {
      if (!d.override_qos) return {kDarwinEinval};
      if (d.override_qos > eff) eff = d.override_qos;
    } else if (d.has_override_bits) return {kDarwinEinval};
    act.update_qos = true;
    act.qos = eff;
  }
  // XNU's bsdthread_set_self sets the fixed mode with thread_policy_set_internal, which leaves the QoS
  // class, and the priority that comes of it, as they are.
  if (flags & kSetSelfFixedPriorityFlag) act.clear_rt = true;
  else if (flags & kSetSelfTimeshareFlag) act.clear_rt = true;
  return act;
}

inline uint32_t decode_bsdthread_create_state(uint32_t flags) {
  if (flags & kPthreadStartSetSched) {
    const int32_t pri = static_cast<int32_t>(flags & kPthreadStartImportanceMask);
    return pack_state(kQosUnspecified, false, false, pri - kBasePriDefault);
  }
  if (flags & kPthreadStartQosClass)
    return pack_state(decode_pthread_priority(flags & kPthreadStartQosMask).qos, false, false);
  return 0u;
}

// bsdthread_ctl's overrides (XNU bsd/pthread/bsdthread_private.h): a waiter names the thread that
// holds what it waits for, and the class it is to run in until then.
enum : uint64_t {
  kCtlOverrideStart = 0x40, kCtlOverrideEnd = 0x80, kCtlOverrideReset = 0x200,
  kCtlOverrideDispatch = 0x400, kCtlAsyncOverrideAdd = 0x401, kCtlAsyncOverrideReset = 0x402,
};
// The thread an unfair lock's word names: its port, whose two low bits hold the lock's flags.
constexpr uint32_t unfair_owner(uint32_t word) { return word ? word | 3u : 0; }

constexpr uint32_t legacy_policy_base_count(int32_t policy) {
  return policy == kPolicyTimeshare ? kPolicyTimeshareBaseCount
         : policy == kPolicyRr ? kPolicyRrBaseCount
         : policy == kPolicyFifo ? kPolicyFifoBaseCount : 0u;
}

inline PolicyAction decode_thread_policy(int32_t policy, uint32_t count, const int32_t* base) {
  const uint32_t need = legacy_policy_base_count(policy);
  if (!need) return {kKernInvalidPolicy};
  if (count != need || !base) return {kKernInvalidArgument};
  const int32_t pri = base[0];
  if (pri < kMinPri || pri > kMaxPri) return {kKernInvalidArgument};
  const int32_t clamped = pri > kMaxPriUser ? kMaxPriUser : pri;
  return {kKernSuccess, PolicyOp::kSetLegacyPolicy, 0u, clamped - kBasePriDefault};
}

inline PolicyAction decode_thread_set_policy(int32_t policy, uint32_t base_count, const int32_t* base,
                                             uint32_t limit_count, const int32_t* limit) {
  const uint32_t need = legacy_policy_base_count(policy);
  if (!need || base_count != need || !base || limit_count != kPolicyLimitMax || !limit)
    return {kKernInvalidArgument};
  const int32_t pri = base[0], max_pri = limit[0];
  if (pri < kMinPri || pri > kMaxPri || max_pri < kMinPri || max_pri > kMaxPri)
    return {kKernInvalidArgument};
  const int32_t clamped = pri > kMaxPriUser ? kMaxPriUser : pri;
  return {kKernSuccess, PolicyOp::kSetLegacyPolicy, 0u, clamped - kBasePriDefault};
}

inline PolicyAction decode_thread_policy_set(uint32_t flavor, uint32_t count, const int32_t* words) {
  if (count > 0 && !words) return {kKernInvalidArgument};
  switch (flavor) {
    case kPolicyStandard:  // THREAD_STANDARD_POLICY (0) / THREAD_EXTENDED_POLICY (1)
      return {kKernSuccess, (count == 0 || words[0] != 0) ? PolicyOp::kResetStandard : PolicyOp::kSetFixed};
    case kPolicyTimeConstraint:
    case kPolicyTimeConstraintWithPriority: {
      const uint32_t need = flavor == kPolicyTimeConstraint ? 4u : 5u;
      return (count < need || static_cast<uint32_t>(words[2]) < static_cast<uint32_t>(words[1]))
                 ? PolicyAction{kKernInvalidArgument} : PolicyAction{kKernSuccess, PolicyOp::kSetRealtime};
    }
    case kPolicyBackground:
      return count < 1 ? PolicyAction{kKernInvalidArgument}
                       : PolicyAction{kKernSuccess, PolicyOp::kSetBackground, words[0] == kPolicyDarwinBg ? 1u : 0u};
    case kPolicyQos:
      return (count < 2 || words[0] < 0 || words[0] >= static_cast<int32_t>(kQosLast) ||
              words[1] > 0 || words[1] < kMinRelpri || (words[0] == 0 && words[1] != 0))
                 ? PolicyAction{kKernInvalidArgument}
                 : PolicyAction{kKernSuccess, PolicyOp::kSetQos, static_cast<uint32_t>(words[0])};
    case kPolicyPrecedence:
      return count < 1 ? PolicyAction{kKernInvalidArgument}
                       : PolicyAction{kKernSuccess, PolicyOp::kSetPrecedence, 0u, clamp_importance(words[0])};
    case kPolicyAffinity: case kPolicyLatencyQos: case kPolicyThroughputQos:
      return count < 1 ? PolicyAction{kKernInvalidArgument} : PolicyAction{};
    default: return {};
  }
}

}  // namespace idroid::qos_nice
