// SPDX-License-Identifier: GPL-3.0-or-later

#include "isa_compat.h"

#include <asm/sigcontext.h>
#include <sys/auxv.h>
#include <sys/mman.h>
#include <sys/random.h>
#include <sys/uio.h>
#include <unistd.h>

#include <array>
#include <atomic>
#include <bit>
#include <cfenv>
#include <cmath>
#include <cerrno>
#include <csignal>
#include <cstdint>
#include <cstring>
#include <new>

#include "cssc.h"
#include "loader.h"
#include "lock.h"
#include "log.h"
#include "pacga.h"
#include "plain_forms.h"
#include "signals.h"
#include "trap.h"
#include "vm.h"

namespace idroid {
extern char g_exe_path[1024];
}

namespace idroid::isa_compat {
namespace {

bool g_jscvt, g_address_pac, g_generic_pac, g_rcpc, g_rcpc2, g_sha3, g_sha512, g_dit, g_sb, g_frintts, g_pauth_lr, g_cpa;
std::atomic<bool> g_cntpct{false};
bool g_pacga_stubs = true;
bool g_soft_pacga = false;
std::array<uint64_t, 2> g_generic_key;

fpsimd_context* fp_context(mcontext_t& m) {
  auto* p = m.__reserved;
  auto* end = p + sizeof m.__reserved;
  while (static_cast<size_t>(end - p) >= sizeof(_aarch64_ctx)) {
    auto* header = reinterpret_cast<_aarch64_ctx*>(p);
    if (header->size < sizeof *header || (header->size & 15) || header->size > end - p)
      break;
    if (header->magic == FPSIMD_MAGIC && header->size == sizeof(fpsimd_context))
      return reinterpret_cast<fpsimd_context*>(p);
    p += header->size;
  }
  return nullptr;
}

// FJCVTZS truncates toward zero modulo 2^32. The Z flag records whether the
// signed conversion was exact, with negative zero treated as inexact.
bool jscvt(mcontext_t& m, uint32_t insn) {
  auto* fp = fp_context(m);
  if (!fp || (fp->fpcr & 3)) return false;  // Alternate FP modes (AH/FIZ).
  const uint64_t bits = fp->vregs[(insn >> 5) & 31];
  const unsigned exponent = (bits >> 52) & 0x7ff;
  const uint64_t fraction = bits & ((1ull << 52) - 1);
  const bool negative = bits >> 63;
  constexpr uint32_t kInvalid = 1u, kInexact = 1u << 4, kInputDenormal = 1u << 7;
  uint32_t result = 0, exception = 0;
  bool exact = bits == 0;

  if (exponent == 0x7ff) {
    exception = kInvalid;
  } else if (exponent < 1023) {
    if (exponent || fraction)
      exception = exponent == 0 && (fp->fpcr & (1u << 24)) ? kInputDenormal : kInexact;
  } else {
    const unsigned shift = exponent - 1023;
    const uint64_t significand = (1ull << 52) | fraction;
    uint64_t magnitude = 0;
    bool integral = true;
    if (shift < 52) {
      const unsigned right = 52 - shift;
      magnitude = significand >> right;
      integral = (significand & ((1ull << right) - 1)) == 0;
    } else if (shift < 84) {
      magnitude = significand << (shift - 52);
    }
    result = static_cast<uint32_t>(negative ? 0 - magnitude : magnitude);
    const bool in_range = shift <= 31 && magnitude <= (negative ? 0x80000000ull : 0x7fffffffull);
    exception = !in_range ? kInvalid : !integral ? kInexact : 0;
    exact = exception == 0;
  }
  if (fp->fpcr & (exception << 8)) return false;  // Trapping FP exceptions.
  fp->fpsr |= exception;
  if ((insn & 31) != 31) m.regs[insn & 31] = result;
  m.pstate = (m.pstate & ~0xf0000000ull) | (exact ? 1ull << 30 : 0);
  m.pc += 4;
  return true;
}

// FRINT{32,64}{Z,X} (FEAT_FRINTTS), scalar: round to an integral value that fits a 32- or 64-bit
// integer, toward zero (Z) or as FPCR says (X); NaN, infinities and what does not fit give the most
// negative such integer and Invalid. JavaScriptCore's JIT emits them where the CPU is Apple's.
bool frintts(mcontext_t& m, uint32_t insn) {
  auto* fp = fp_context(m);
  if (!fp || (fp->fpcr & 3)) return false;  // Alternate FP modes (AH/FIZ).
  const bool dbl = insn & (1u << 22), x = insn & (1u << 15), wide = insn & (1u << 16);
  const unsigned rn = (insn >> 5) & 31, rd = insn & 31;
  double v;
  if (dbl) memcpy(&v, &fp->vregs[rn], 8);
  else { float f; memcpy(&f, &fp->vregs[rn], 4); v = f; }
  double r;
  if (!x) {
    r = std::trunc(v);
  } else {
    static constexpr int kModes[] = {FE_TONEAREST, FE_UPWARD, FE_DOWNWARD, FE_TOWARDZERO};
    const int saved = fegetround();
    fesetround(kModes[(fp->fpcr >> 22) & 3]);
    r = std::nearbyint(v);
    fesetround(saved);
  }
  const double limit = wide ? 0x1p63 : 0x1p31;
  uint32_t exception = 0;
  if (std::isnan(v) || r < -limit || r >= limit) r = -limit, exception = 1;  // Invalid
  else if (r != v) exception = 1u << 4;                                      // Inexact
  if (fp->fpcr & (exception << 8)) return false;  // Trapping FP exceptions.
  fp->fpsr |= exception;
  fp->vregs[rd] = 0;
  if (dbl) memcpy(&fp->vregs[rd], &r, 8);
  else { const float f = static_cast<float>(r); memcpy(&fp->vregs[rd], &f, 4); }
  m.pc += 4;
  return true;
}

// Software PACGA yields a keyed 32-bit code in the upper half of the result
// (kernel/pacga.cpp). Keep the key across guest forks so related processes compute the
// same code; the stubs that replace a trapping PACGA read this same key (patch_pacga).
uint64_t generic_code(uint64_t pointer, uint64_t modifier) {
  return pacga::code(g_generic_key.data(), pointer, modifier);
}

// PACGA Xd, Xn, Xm|SP.
bool generic_pac(mcontext_t& m, unsigned rm, unsigned rn, unsigned rd) {
  if (rd != 31) m.regs[rd] = generic_code(rn == 31 ? 0 : m.regs[rn], rm == 31 ? m.sp : m.regs[rm]);
  m.pc += 4;
  return true;
}

// ---- traps replaced by plain instructions ----
//
// Each instruction the processor lacks costs a signal and its return, some microseconds, every
// time. The shared cache has its plain forms already (tools/fwprep/cache.go); the programs, their
// frameworks and the GPU's Metal bundle have not, and nearly every function of theirs returns with
// one. So the first trap in a page of such an image rewrites the page: only the pages that run are
// copied, and only what the Mach-O header calls instructions is looked at. PACGA and FJCVTZS have no
// plain form and go on being done in software.
plain_forms::CodeRanges g_ranges;
Lock g_ranges_lock;

plain_forms::Lacks lacks() {
  return {g_address_pac, g_rcpc, g_cntpct.load(std::memory_order_relaxed), g_pauth_lr, g_cpa};
}

// The trap at pc: true when its page has been rewritten and the instruction is to run again.
bool rewrite_page(uint64_t pc) {
  static uint32_t words[vm::kPage / 4];  // (under the lock)
  const auto l = lacks();
  if (!l.address_pac && !l.rcpc && !l.cntpct && !l.pauth_lr && !l.cpa) return false;
  Hold hold(g_ranges_lock);
  if (!g_ranges.contains(pc)) return false;
  const uint64_t page = vm::round_down(pc), page_end = page + vm::kPage;
  // Runs of sections are written each for itself: what lies between them may not even be mapped.
  bool done = false;
  for (int i = 0; i < g_ranges.count; ++i) {
    const auto& r = g_ranges.ranges[i];
    const uint64_t lo = r.lo > page ? r.lo : page;
    const uint64_t hi = r.hi < page_end ? r.hi : page_end;
    if (lo >= hi) continue;
    const size_t count = (hi - lo) / 4;
    if (!trap::copy_in(words, lo, count * 4)) continue;
    bool changed = false;
    for (size_t k = 0; k < count; ++k)
      if (const uint32_t p = plain_forms::plain_form(words[k], l)) words[k] = p, changed = true;
    if (!changed) continue;
    if (!vm::write_code(lo, words, count * 4)) continue;
    if (pc >= lo && pc < hi) done = true;
  }
  return done;
}

// Runtime CSSC island pools for standalone Mach-O executables and dynamically loaded bundles
// (g_ranges, which already excludes libcorecrypto). The shared cache has its islands prebuilt
// offline by tools/fwprep/islands.go; standalone code traps once per CSSC site, emits a plain
// ARM64 island in a nearby 64 KiB RX pool, and patches the site to branch to it.
struct CsscPool {
  uint64_t base;
  std::atomic<uint64_t> used;
};
constexpr int kMaxCsscPools = 32;
constexpr uint64_t kCsscPoolSize = 4 * vm::kPage;  // 64 KiB (~1,365 islands per pool)
constexpr uint64_t kCsscReach = 120ull << 20;      // safely within A64 B ±128 MiB reach
CsscPool g_cssc_pools[kMaxCsscPools];
std::atomic<int> g_ncssc_pools{0};
std::atomic_flag g_cssc_lock = ATOMIC_FLAG_INIT;

bool is_cssc_island_branch(uint64_t pc, uint32_t w) {
  if ((w & 0xfc000000u) != 0x14000000u) return false;
  const int64_t disp = static_cast<int64_t>(static_cast<int32_t>(w << 6) >> 4);
  const uint64_t target = static_cast<uint64_t>(static_cast<int64_t>(pc) + disp);
  const int npools = g_ncssc_pools.load(std::memory_order_acquire);
  for (int i = 0; i < npools; ++i) {
    const uint64_t lo = g_cssc_pools[i].base;
    const uint64_t used = g_cssc_pools[i].used.load(std::memory_order_acquire);
    if (target >= lo && target < lo + used) return true;
  }
  return false;
}

CsscPool* alloc_cssc_pool(uint64_t near_pc) {
  const int idx = g_ncssc_pools.load(std::memory_order_relaxed);
  if (idx >= kMaxCsscPools) return nullptr;
  const uint64_t anchor = vm::round_down(near_pc) & ~(kCsscPoolSize - 1);
  auto try_at = [&](uint64_t cand) -> CsscPool* {
    if (!vm::range_in_guest(cand, kCsscPoolSize)) return nullptr;
    if (cand < vm::kNestingEnd && cand + kCsscPoolSize > vm::kNestingStart) return nullptr;
    if (!vm::claim_if_free(cand, kCsscPoolSize)) return nullptr;
    void* mem = mmap(reinterpret_cast<void*>(cand), kCsscPoolSize, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
    if (mem == MAP_FAILED) {
      vm::mark(cand, kCsscPoolSize, false);
      return nullptr;
    }
    if (mprotect(mem, kCsscPoolSize, PROT_READ | PROT_EXEC) != 0) {
      mmap(mem, kCsscPoolSize, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0);
      vm::mark(cand, kCsscPoolSize, false);
      return nullptr;
    }
    g_cssc_pools[idx].base = cand;
    g_cssc_pools[idx].used.store(0, std::memory_order_relaxed);
    g_ncssc_pools.store(idx + 1, std::memory_order_release);
    return &g_cssc_pools[idx];
  };
  for (uint64_t delta = kCsscPoolSize; delta <= kCsscReach; delta += kCsscPoolSize) {
    if (CsscPool* p = try_at(anchor + delta)) return p;
    if (anchor >= vm::kGuestLo + delta) {
      if (CsscPool* p = try_at(anchor - delta)) return p;
    }
  }
  return nullptr;
}

// Keep libcorecrypto untouched in the boot FIPS validator. In every other process, wait until
// 2048 corecrypto traps have run (covering any startup self-test in ~4 ms) before COW-patching
// hot corecrypto sites into private pages, eliminating millions of SIGILL traps in trustd,
// mobileassetd, SpringBoard, and apps using Security/corecrypto. launchd, which decodes DER with
// it for as long as the system is up, does too, but for itself alone: its children start with
// the cache's own bytes and still take over its mappings (loader::patch_corecrypto_until_exec).
std::atomic<uint64_t> g_corecrypto_traps{0};
std::atomic<uint64_t> g_cssc_traps{0};
std::atomic<uint64_t> g_newer_traps{0};

bool is_launchd() { return !strcmp(g_exe_path, "/sbin/launchd"); }

bool allow_corecrypto_patch() {
  if (strstr(g_exe_path, "fips") != nullptr) return false;
  return g_corecrypto_traps.load(std::memory_order_relaxed) >= 2048;
}

// Patch a single executed instruction site inside libcorecrypto to its plain ARM64 form.
// Patching only the exact trapping PC (instead of the whole page) guarantees we never alter
// inline constant tables or S-boxes embedded in hand-written crypto assembly.
bool patch_corecrypto_plain(uint64_t site, uint32_t insn, uint32_t plain) {
  if (!plain || !loader::in_corecrypto(site) || !allow_corecrypto_patch()) return false;
  Hold hold(g_ranges_lock);
  if (*reinterpret_cast<const uint32_t*>(site) != insn) return true;
  if (is_launchd()) return loader::patch_corecrypto_until_exec(site, plain);
  return vm::write_code(site, &plain, 4);
}

void patch_cssc_site(uint64_t site, uint32_t insn) {
  // (an island's pool does not outlive an exec, so none in launchd's corecrypto)
  if (loader::in_corecrypto(site) && (is_launchd() || !allow_corecrypto_patch())) return;
  if (g_cssc_lock.test_and_set(std::memory_order_acquire)) return;
  struct Unlock {
    ~Unlock() { g_cssc_lock.clear(std::memory_order_release); }
  } unlock;
  bool tracked = false;
  {
    Hold hold(g_ranges_lock);
    tracked = g_ranges.contains(site);
  }
  if (!tracked && !loader::in_shared_cache_code(site)) return;
  if (*reinterpret_cast<const uint32_t*>(site) != insn) return;
  uint32_t code[kMaxCsscIslandWords];
  bool nop = false;
  if ((insn & 31u) == 31u) {
    cssc_island_code(insn, site, site, code, &nop);
    if (nop) {
      const uint32_t nop_word = 0xd503201fu;
      vm::write_code(site, &nop_word, 4);
    }
    return;
  }
  CsscPool* pool = nullptr;
  const int npools = g_ncssc_pools.load(std::memory_order_relaxed);
  for (int i = 0; i < npools; ++i) {
    const uint64_t used = g_cssc_pools[i].used.load(std::memory_order_relaxed);
    if (used + kMaxCsscIslandWords * 4 > kCsscPoolSize) continue;
    const uint64_t at = g_cssc_pools[i].base + used;
    const uint64_t dist = at >= site ? at - site : site - at;
    if (dist <= kCsscReach) {
      pool = &g_cssc_pools[i];
      break;
    }
  }
  if (!pool) pool = alloc_cssc_pool(site);
  if (!pool) return;
  const uint64_t used = pool->used.load(std::memory_order_relaxed);
  const uint64_t at = pool->base + used;
  const size_t n = cssc_island_code(insn, site, at, code, &nop);
  if (!n) return;
  uint32_t branch = 0;
  if (!cssc_encode_b(site, at, &branch)) return;
  if (!vm::write_code(at, code, n * 4)) return;
  pool->used.store(used + n * 4, std::memory_order_release);
  vm::write_code(site, &branch, 4);
}

// The trap at pc was taken before another thread rewrote its page or patched a CSSC island.
bool rewritten_meanwhile(uint64_t pc) {
  bool tracked = false;
  {
    Hold hold(g_ranges_lock);
    tracked = g_ranges.contains(pc);
  }
  const bool in_corecrypto = !tracked && loader::in_corecrypto(pc) && allow_corecrypto_patch();
  const bool in_cache =
      !tracked && loader::in_shared_cache_code(pc) &&
      (!loader::in_corecrypto(pc) || allow_corecrypto_patch());
  if (!tracked && !in_cache) return false;
  const uint32_t w = *reinterpret_cast<const uint32_t*>(pc);
  if ((w & 0xfc000000u) == 0x14000000u) return is_cssc_island_branch(pc, w);
  if (w == 0xd503201fu) return true;
  if (!tracked && !in_corecrypto) return false;
  const auto l = lacks();
  if (!l.address_pac && !l.rcpc && !l.cntpct && !l.pauth_lr && !l.cpa) return false;
  return plain_forms::is_plain(w);
}

// The cache already contains unsigned addresses and ikernel disables guest
// address-authentication keys on hosts that implement them. The shared cache's
// authenticated branches, PAC/AUT, XPACD and most LDRAA are rewritten to plain forms when
// it is prepared, and XPACI and the stubs' BRAA where fwprep ran on a host without PAuth
// (tools/fwprep/cache.go: rewriteCode); what reaches here is the LDRAA whose offset no LDR
// takes, corecrypto, and code outside the cache (dyld, the programs).
bool address_pac(mcontext_t& m, uint32_t insn) {
  const uint32_t op = insn & 0xffffe000u;
  const uint32_t unary = insn & 0xffffffe0u;
  if (op == 0xdac10000u || (op == 0xdac12000u && ((insn >> 5) & 31) == 31) ||
      unary == 0xdac143e0u || unary == 0xdac147e0u) {
    m.pc += 4;  // PAC/AUT, their zero-modifier variants, and XPAC.
    return true;
  }

  const uint32_t branch = insn & 0xffdff800u;
  const bool reg_branch = branch == 0xd71f0800u ||
      (branch == 0xd61f0800u && (insn & 31) == 31);
  const bool ret = insn == 0xd65f0bffu || insn == 0xd65f0fffu;
  if (reg_branch || ret) {
    const unsigned reg = ret ? 30 : (insn >> 5) & 31;
    if (reg == 31) return false;
    const uint64_t target = m.regs[reg];
    if ((target & 3) || !vm::range_in_guest(target, 4)) return false;
    if (!ret && (insn & (1u << 21))) m.regs[30] = m.pc + 4;
    m.pc = target;
    return true;
  }

  if ((insn & 0xff200400u) != 0xf8200400u) return false;  // LDRAA/LDRAB.
  const unsigned rn = (insn >> 5) & 31;
  const unsigned rt = insn & 31;
  const bool write_back = insn & (1u << 11);
  if (write_back && rn == rt && rn != 31) return false;
  if (rn == 31 && (m.sp & 15)) return false;
  const int imm = static_cast<int>((insn >> 12) & 0x1ff) - static_cast<int>((insn >> 13) & 0x200);
  const uint64_t addr = (rn == 31 ? m.sp : m.regs[rn]) + imm * 8;
  uint64_t value;
  if (!vm::range_in_guest(addr, sizeof value)) return false;
  iovec local{&value, sizeof value};
  iovec remote{reinterpret_cast<void*>(addr), sizeof value};
  // A bad guest operand should fail without faulting in the host signal handler.
  const int saved_errno = errno;
  const auto bytes = process_vm_readv(getpid(), &local, 1, &remote, 1, 0);
  errno = saved_errno;
  if (bytes != sizeof value) return false;
  if (rt != 31) m.regs[rt] = value;
  if (write_back) {
    if (rn == 31) m.sp = addr;
    else m.regs[rn] = addr;
  }
  m.pc += 4;
  return true;
}

// LDAPR{B,H}: a load-acquire, done as LDAR's stronger one. The shared cache's are LDAR
// already where fwprep ran on a host without RCpc (tools/fwprep/cache.go); this is for the
// rest (corecrypto, dyld, the programs).
bool ldapr(mcontext_t& m, uint32_t insn) {
  const unsigned size = 1u << (insn >> 30);
  const unsigned rn = (insn >> 5) & 31;
  const unsigned rt = insn & 31;
  const uint64_t addr = rn == 31 ? m.sp : m.regs[rn];
  // What the hardware would fault on faults here too: unaligned, or not readable (looked at
  // without touching it, so as not to fault in the signal handler).
  if ((addr & (size - 1)) || !vm::range_in_guest(addr, size)) return false;
  uint64_t probe;
  iovec local{&probe, size};
  iovec remote{reinterpret_cast<void*>(addr), size};
  const int saved_errno = errno;
  const auto bytes = process_vm_readv(getpid(), &local, 1, &remote, 1, 0);
  errno = saved_errno;
  if (bytes != static_cast<ssize_t>(size)) return false;
  uint64_t value;
  switch (size) {
    case 1: value = __atomic_load_n(reinterpret_cast<uint8_t*>(addr), __ATOMIC_ACQUIRE); break;
    case 2: value = __atomic_load_n(reinterpret_cast<uint16_t*>(addr), __ATOMIC_ACQUIRE); break;
    case 4: value = __atomic_load_n(reinterpret_cast<uint32_t*>(addr), __ATOMIC_ACQUIRE); break;
    default: value = __atomic_load_n(reinterpret_cast<uint64_t*>(addr), __ATOMIC_ACQUIRE); break;
  }
  if (rt != 31) m.regs[rt] = value;
  m.pc += 4;
  return true;
}

// FEAT_LRCPC2 (LDAPUR{B,H,SB,SH,SW,}, STLUR{B,H,}): unscaled-offset load-acquire RCpc and
// store-release instructions introduced in Armv8.4-A. Apple Silicon binaries (such as
// Firefox and Rustudio on macOS) emit these unconditionally, trapping with SIGILL on
// hosts that have FEAT_LRCPC (HWCAP_LRCPC) but lack FEAT_LRCPC2 (HWCAP_ILRCPC).
bool rcpc2(mcontext_t& m, uint32_t insn) {
  const unsigned size_bits = insn >> 30;
  const unsigned opc = (insn >> 22) & 3u;
  // Unallocated encodings: size=10 opc=11, size=11 opc=10/11.
  if ((size_bits == 2 && opc == 3) || (size_bits == 3 && opc >= 2)) return false;

  const unsigned size = 1u << size_bits;
  const unsigned rn = (insn >> 5) & 31u;
  const unsigned rt = insn & 31u;
  if (rn == 31 && (m.sp & 15)) return false;  // CheckSPAlignment()

  const int raw_imm = static_cast<int>((insn >> 12) & 0x1ffu);
  const int imm = raw_imm >= 256 ? raw_imm - 512 : raw_imm;
  const uint64_t addr = (rn == 31 ? m.sp : m.regs[rn]) + static_cast<uint64_t>(static_cast<int64_t>(imm));
  if (!vm::range_in_guest(addr, size)) return false;

  if (opc == 0) {
    const uint64_t value = rt == 31 ? 0 : m.regs[rt];
    if (idroid_guest_store_rel(reinterpret_cast<void*>(addr), value, size) < 0) return false;
    m.pc += 4;
    return true;
  }

  uint64_t value = 0;
  if (idroid_guest_load_acq(reinterpret_cast<const void*>(addr), &value, size) < 0) return false;
  if (opc == 2) {
    // Sign-extend to 64 bits (LDAPURSB X, LDAPURSH X, LDAPURSW X).
    switch (size) {
      case 1: value = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int8_t>(value))); break;
      case 2: value = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int16_t>(value))); break;
      default: value = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(value))); break;
    }
  } else if (opc == 3) {
    // Sign-extend to 32 bits, zero-extended into the 64-bit register (LDAPURSB W, LDAPURSH W).
    switch (size) {
      case 1: value = static_cast<uint32_t>(static_cast<int32_t>(static_cast<int8_t>(value))); break;
      default: value = static_cast<uint32_t>(static_cast<int32_t>(static_cast<int16_t>(value))); break;
    }
  }
  if (rt != 31) m.regs[rt] = value;
  m.pc += 4;
  return true;
}

// FEAT_SHA3 (EOR3, BCAX, RAX1, XAR): Apple Silicon arm64e binaries (such as macOS
// Installer Progress and SecurityAgent) emit these without a runtime capability check,
// trapping with SIGILL on ARMv8.2-A CPUs like Cortex-A76/A55.
bool sha3(mcontext_t& m, uint32_t insn) {
  auto* fp = fp_context(m);
  if (!fp) return false;
  const unsigned rd = insn & 31;
  const unsigned rn = (insn >> 5) & 31;
  const unsigned rm = (insn >> 16) & 31;
  if ((insn & 0xffe08000u) == 0xce000000u) {  // EOR3 Vd.16B, Vn.16B, Vm.16B, Va.16B
    const unsigned ra = (insn >> 10) & 31;
    fp->vregs[rd] = fp->vregs[rn] ^ fp->vregs[rm] ^ fp->vregs[ra];
  } else if ((insn & 0xffe08000u) == 0xce200000u) {  // BCAX Vd.16B, Vn.16B, Vm.16B, Va.16B
    const unsigned ra = (insn >> 10) & 31;
    fp->vregs[rd] = fp->vregs[rn] ^ (fp->vregs[rm] & ~fp->vregs[ra]);
  } else if ((insn & 0xffe0fc00u) == 0xce608c00u) {  // RAX1 Vd.2D, Vn.2D, Vm.2D
    uint64_t n[2], b[2], d[2];
    memcpy(n, &fp->vregs[rn], sizeof n);
    memcpy(b, &fp->vregs[rm], sizeof b);
    d[0] = n[0] ^ std::rotl(b[0], 1);
    d[1] = n[1] ^ std::rotl(b[1], 1);
    memcpy(&fp->vregs[rd], d, sizeof d);
  } else if ((insn & 0xffe00000u) == 0xce800000u) {  // XAR Vd.2D, Vn.2D, Vm.2D, #imm6
    const int imm6 = static_cast<int>((insn >> 10) & 63u);
    uint64_t n[2], b[2], d[2];
    memcpy(n, &fp->vregs[rn], sizeof n);
    memcpy(b, &fp->vregs[rm], sizeof b);
    d[0] = std::rotr(n[0] ^ b[0], imm6);
    d[1] = std::rotr(n[1] ^ b[1], imm6);
    memcpy(&fp->vregs[rd], d, sizeof d);
  } else if ((insn & 0xffe0f000u) == 0xce608000u || (insn & 0xfffffc00u) == 0xcec08000u) {
    // FEAT_SHA512 (SHA512H, SHA512H2, SHA512SU1, SHA512SU0): BoringSSL's SHA-512 (Brave) uses
    // them on Apple Silicon. Element 0 is the low half of each register.
    uint64_t x[2], y[2], w[2], t[2];
    memcpy(x, &fp->vregs[rn], sizeof x);
    memcpy(y, &fp->vregs[rm], sizeof y);
    memcpy(w, &fp->vregs[rd], sizeof w);
    auto s1 = [](uint64_t v) { return std::rotr(v, 14) ^ std::rotr(v, 18) ^ std::rotr(v, 41); };
    auto s0 = [](uint64_t v) { return std::rotr(v, 28) ^ std::rotr(v, 34) ^ std::rotr(v, 39); };
    if ((insn & 0xfffffc00u) == 0xcec08000u) {  // SHA512SU0 Vd.2D, Vn.2D
      t[0] = w[0] + (std::rotr(w[1], 1) ^ std::rotr(w[1], 8) ^ (w[1] >> 7));
      t[1] = w[1] + (std::rotr(x[0], 1) ^ std::rotr(x[0], 8) ^ (x[0] >> 7));
    } else if (((insn >> 10) & 3) == 0) {  // SHA512H Qd, Qn, Vm.2D
      t[1] = ((y[1] & x[0]) ^ (~y[1] & x[1])) + s1(y[1]) + w[1];
      const uint64_t tmp = t[1] + y[0];
      t[0] = ((tmp & y[1]) ^ (~tmp & x[0])) + s1(tmp) + w[0];
    } else if (((insn >> 10) & 3) == 1) {  // SHA512H2 Qd, Qn, Vm.2D
      t[1] = ((x[0] & y[1]) ^ (x[0] & y[0]) ^ (y[1] & y[0])) + s0(y[0]) + w[1];
      t[0] = ((t[1] & y[0]) ^ (t[1] & y[1]) ^ (y[1] & y[0])) + s0(t[1]) + w[0];
    } else {  // SHA512SU1 Vd.2D, Vn.2D, Vm.2D
      t[1] = w[1] + (std::rotr(x[1], 19) ^ std::rotr(x[1], 61) ^ (x[1] >> 6)) + y[1];
      t[0] = w[0] + (std::rotr(x[0], 19) ^ std::rotr(x[0], 61) ^ (x[0] >> 6)) + y[0];
    }
    memcpy(&fp->vregs[rd], t, sizeof t);
  } else {
    return false;
  }
  m.pc += 4;
  return true;
}

}  // namespace

bool emulates_address_pac() { return g_address_pac; }
bool emulates_generic_pac() { return g_generic_pac; }
const uint64_t* generic_key() { return g_generic_key.data(); }
void set_pacga_stubs(bool on) { g_pacga_stubs = on; }
void set_soft_pacga(bool on) { g_soft_pacga = on; }
bool pacga_stubs() { return (g_generic_pac || g_soft_pacga) && g_pacga_stubs; }

// FEAT_PAuth_LR and FEAT_CPA: iPhone Duo (arm64e_x1) is built with both, and XRING O3 lacks both.
// The shared cache has plain forms already (tools/fwprep/cache.go: plainNewer); standalone Mach-Os
// get their pages rewritten at first trap, and corecrypto/untracked code emulates one at a time.
bool pauth_lr(mcontext_t& m, uint32_t insn) {
  const int kind = plain_forms::pauth_lr_kind(insn);
  if (kind == 2) {
    const uint64_t target = m.regs[30];
    if ((target & 3) || !vm::range_in_guest(target, 4)) return false;
    m.pc = target;
    return true;
  }
  if (kind == 1) m.pc += 4;
  return kind != 0;
}

bool cpa(mcontext_t& m, uint32_t insn) {
  const unsigned rd = insn & 31, rn = (insn >> 5) & 31, rm = (insn >> 16) & 31;
  const uint64_t xm = rm == 31 ? 0 : m.regs[rm];
  if ((insn & 0xbfe0e000u) == 0x9a002000u) {  // ADDPT, SUBPT Xd|SP, Xn|SP, Xm, LSL #imm3
    const uint64_t xn = rn == 31 ? m.sp : m.regs[rn], offset = xm << ((insn >> 10) & 7);
    const uint64_t value = insn & 0x40000000u ? xn - offset : xn + offset;
    if (rd == 31) m.sp = value;
    else m.regs[rd] = value;
  } else if ((insn & 0xffe00000u) == 0x9b600000u) {  // MADDPT, MSUBPT Xd, Xn, Xm, Xa
    const unsigned ra = (insn >> 10) & 31;
    const uint64_t xa = ra == 31 ? 0 : m.regs[ra], product = (rn == 31 ? 0 : m.regs[rn]) * xm;
    if (rd != 31) m.regs[rd] = insn & 0x8000u ? xa - product : xa + product;
  } else {
    return false;
  }
  m.pc += 4;
  return true;
}

volatile sig_atomic_t g_probe_trapped;

void probe_trap(int, siginfo_t*, void* context) {
  g_probe_trapped = 1;
  static_cast<ucontext_t*>(context)->uc_mcontext.pc += 4;
}

bool traps(uint32_t which) {
  g_probe_trapped = 0;
  if (which == 0) {  // PACIBSPPC
    asm volatile("mov x9, x30\n.inst 0xdac1a7fe\nmov x30, x9" : : : "x9");
  } else {  // ADDPT X9, X9, X9
    asm volatile(".inst 0x9a092129" : : : "x9");
  }
  return g_probe_trapped;
}

void probe() {
  struct sigaction pa{}, old{};
  pa.sa_sigaction = probe_trap;
  pa.sa_flags = SA_SIGINFO | SA_NODEFER;
  sigemptyset(&pa.sa_mask);
  if (sigaction(SIGILL, &pa, &old) != 0) return;
  g_pauth_lr = traps(0);
  g_cpa = traps(1);
  sigaction(SIGILL, &old, nullptr);
}

void init() {
  const unsigned long hwcap = getauxval(AT_HWCAP);
  g_jscvt = !(hwcap & HWCAP_JSCVT);
  g_address_pac = !(hwcap & HWCAP_PACA);
  g_generic_pac = !(hwcap & HWCAP_PACG);
  g_rcpc = !(hwcap & HWCAP_LRCPC);
  g_rcpc2 = !(hwcap & HWCAP_ILRCPC);
  g_sha3 = !(hwcap & HWCAP_SHA3);
  g_sha512 = !(hwcap & HWCAP_SHA512);
  g_dit = !(hwcap & HWCAP_DIT);
  g_sb = !(hwcap & HWCAP_SB);
  g_frintts = !(getauxval(AT_HWCAP2) & HWCAP2_FRINT);
  // (also where the processor has PACGA: the shared cache may ask for it all the same, see emulate())
  if (getrandom(g_generic_key.data(), sizeof g_generic_key, 0) != sizeof g_generic_key)
    fatal("cannot initialize software PACGA key");
  probe();
  if (g_jscvt || g_address_pac || g_generic_pac || g_rcpc || g_rcpc2 || g_sha3 || g_sha512 || g_dit || g_sb || g_frintts || g_pauth_lr || g_cpa)
    ILOG(kLoad, "software ARM64 instructions:%s%s%s%s%s%s%s%s%s%s%s%s", g_jscvt ? " JSCVT" : "",
         g_address_pac ? " address PAuth" : "", g_generic_pac ? " PACGA" : "",
         g_rcpc ? " RCpc" : "", g_rcpc2 ? " RCpc2" : "", g_sha3 ? " SHA3" : "", g_sha512 ? " SHA512" : "", g_dit ? " DIT" : "", g_sb ? " SB" : "",
         g_frintts ? " FRINTTS" : "", g_pauth_lr ? " PAuth_LR" : "", g_cpa ? " CPA" : "");
}

// The host lets a guest read these counters only where its kernel enables them at EL0 (CNTKCTL_EL1),
// and Android leaves the physical counter off: a guest that times its frames reads CNTPCT_EL0 and
// takes SIGILL. Both counters count the same ticks at the same rate, so the physical one answers
// with the virtual one's reading, and CNTFRQ_EL0 with the host's rate.
static uint64_t host_counter() {
  uint64_t v;
  asm volatile("isb; mrs %0, cntvct_el0" : "=r"(v));
  return v;
}

static uint64_t host_frequency() {
  uint64_t f;
  asm volatile("mrs %0, cntfrq_el0" : "=r"(f));
  return f;
}

void note_image(uint64_t header, uint64_t len) {
  Hold hold(g_ranges_lock);
  g_ranges.forget(header, header + len);
  plain_forms::each_code_section(header, len, [](uint64_t lo, uint64_t hi) { g_ranges.add(lo, hi); });
}

void note_copy(uint64_t src, uint64_t dst, uint64_t len) {
  Hold hold(g_ranges_lock);
  g_ranges.copy(src, dst, len);
}

void forget(uint64_t addr, uint64_t len) {
  Hold hold(g_ranges_lock);
  g_ranges.forget(addr, addr + len);
}

void reset_after_fork() {
  new (&g_ranges_lock) Lock();  // (the lock may be another thread's, not here)
  g_cssc_lock.clear();
  g_corecrypto_traps.store(0, std::memory_order_relaxed);
  g_cssc_traps.store(0, std::memory_order_relaxed);
  g_newer_traps.store(0, std::memory_order_relaxed);
}

void forget_all() {
  reset_after_fork();
  g_ranges.count = 0;
  g_ncssc_pools.store(0, std::memory_order_relaxed);
}

bool emulate(ucontext_t* uc) {
  auto& m = uc->uc_mcontext;
  uint32_t insn;
  if (!trap::copy_in(&insn, m.pc, sizeof insn)) return false;
  // Before the feature flags: a host that has all of JSCVT, PAuth and RCpc still traps these.
  const uint32_t op = insn & 0xffffffe0u;
  if (op == 0xd53be020u) {  // mrs xN, CNTPCT_EL0
    g_cntpct.store(true, std::memory_order_relaxed);
    if (rewrite_page(m.pc)) return true;
  }
  if (op == 0xd53be000u ||  // mrs xN, CNTFRQ_EL0
      op == 0xd53be020u ||  // mrs xN, CNTPCT_EL0
      op == 0xd53be040u) {  // mrs xN, CNTVCT_EL0
    const unsigned rt = insn & 31;
    if (rt != 31) m.regs[rt] = op == 0xd53be000u ? host_frequency() : host_counter();
    m.pc += 4;
    return true;
  }
  // PACGA where fwprep found the host's cores to disagree on it: UDF #(1<<15 | m<<10 | n<<5 | d), in
  // the shared cache alone (tools/fwprep/cache.go: Options.SoftPacga).
  if (pacga::is_soft_pacga(insn) && m.pc >= vm::kSharedRegionBase && m.pc < vm::kAllocHint) {
    const uint64_t site = m.pc;
    generic_pac(m, (insn >> 10) & 31, (insn >> 5) & 31, insn & 31);
    if (pacga_stubs()) loader::patch_pacga(site, insn);
    return true;
  }
  // Another thread may have rewritten a shared-cache PACGA or SoftPacga UDF to its stub after this thread trapped.
  if (pacga_stubs() && loader::is_pacga_branch(m.pc, insn)) return true;
  // DIT (Armv8.4) only bounds the timing of data-processing instructions, not their results:
  // corecrypto's timingsafe_enable_if_supported and _restore set and clear it around every digest,
  // without asking first, as every Apple Silicon core has it. Without it, DIT reads as clear and a
  // write does nothing. SB, which follows the write, is an ISB's stronger cousin; the return from
  // this signal is a context synchronization already.
  if (g_dit && (op == 0xd53b42a0u ||                 // mrs xN, DIT
                op == 0xd51b42a0u ||                 // msr DIT, xN
                (insn & 0xfffff0ffu) == 0xd503405fu)) {  // msr DIT, #imm
    if (op == 0xd53b42a0u && (insn & 31) != 31) m.regs[insn & 31] = 0;
    m.pc += 4;
    return true;
  }
  if (g_sb && insn == 0xd50330ffu) {  // sb
    m.pc += 4;
    return true;
  }
  if (g_frintts && (insn & 0xffbe7c00u) == 0x1e284000u)  // FRINT{32,64}{Z,X} Sd/Dd
    return frintts(m, insn);
  {
    const uint64_t site = m.pc;
    if (emulate_cssc(insn, m)) {
      if (loader::in_corecrypto(site)) {
        g_corecrypto_traps.fetch_add(1, std::memory_order_relaxed);
      }
      patch_cssc_site(site, insn);
      const uint64_t n = g_cssc_traps.fetch_add(1, std::memory_order_relaxed) + 1;
      if (n == 10000 || n == 100000) {
        bool tracked = false;
        {
          Hold hold(g_ranges_lock);
          tracked = g_ranges.contains(site);
        }
        logf("isa_compat: pid %d hit %llu CSSC SIGILL traps (pc=%#llx tracked=%d corecrypto=%d cache=%d)",
             getpid(), (unsigned long long)n, (unsigned long long)site, tracked ? 1 : 0,
             loader::in_corecrypto(site) ? 1 : 0, loader::in_shared_cache_code(site) ? 1 : 0);
      }
      return true;
    }
  }
  if (!g_jscvt && !g_address_pac && !g_generic_pac && !g_rcpc && !g_rcpc2 && !g_sha3 && !g_sha512 && !g_pauth_lr && !g_cpa)
    return rewritten_meanwhile(m.pc);
  if (const uint32_t plain = plain_forms::plain_form(insn, lacks())) {
    if (rewrite_page(m.pc)) return true;
    if (loader::in_corecrypto(m.pc)) {
      g_corecrypto_traps.fetch_add(1, std::memory_order_relaxed);
      if (patch_corecrypto_plain(m.pc, insn, plain)) return true;
    }
  }
  if (g_jscvt && (insn & 0xfffffc00u) == 0x1e7e0000u)
    return jscvt(m, insn);
  if ((g_sha3 || g_sha512) && (insn & 0xff000000u) == 0xce000000u)
    return sha3(m, insn);
  if (g_generic_pac && pacga::is_pacga(insn)) {
    const unsigned rd = insn & 31;
    const unsigned rn = (insn >> 5) & 31;
    const unsigned rm = (insn >> 16) & 31;
    if (rd != 31) m.regs[rd] = generic_code(rn == 31 ? 0 : m.regs[rn], rm == 31 ? m.sp : m.regs[rm]);
    // This one is done; the next run at this site takes a stub instead, where it can.
    if (pacga_stubs()) loader::patch_pacga(m.pc, insn);
    m.pc += 4;
    return true;
  }
  if (g_rcpc && (insn & 0x3ffffc00u) == 0x38bfc000u)
    return ldapr(m, insn);
  if (g_rcpc2 && (insn & 0x3f200c00u) == 0x19000000u)
    return rcpc2(m, insn);
  if (g_address_pac && address_pac(m, insn)) return true;
  {
    const uint64_t site = m.pc;
    if ((g_pauth_lr && pauth_lr(m, insn)) || (g_cpa && cpa(m, insn))) {
      const uint64_t n = g_newer_traps.fetch_add(1, std::memory_order_relaxed) + 1;
      if (n == 10000 || n == 100000 || n == 1000000 || n == 10000000) {
        bool tracked = false;
        {
          Hold hold(g_ranges_lock);
          tracked = g_ranges.contains(site);
        }
        logf("isa_compat: pid %d (%s) hit %llu PAuth_LR/CPA SIGILL traps (pc=%#llx tracked=%d corecrypto=%d cache=%d)",
             getpid(), g_exe_path, (unsigned long long)n, (unsigned long long)site, tracked ? 1 : 0,
             loader::in_corecrypto(site) ? 1 : 0, loader::in_shared_cache_code(site) ? 1 : 0);
      }
      return true;
    }
  }
  return rewritten_meanwhile(m.pc);
}

}  // namespace idroid::isa_compat
