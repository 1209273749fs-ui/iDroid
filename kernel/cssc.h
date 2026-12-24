// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <bit>
#include <cstdint>
#include <type_traits>

namespace idroid::isa_compat {

// A64 FEAT_CSSC. Register 31 is ZR throughout. W writes clear the upper half.
template <typename U, typename Registers>
bool cssc(uint32_t insn, Registers& regs) {
  using S = std::make_signed_t<U>;
  const auto read = [&](unsigned r) -> U { return r == 31 ? 0 : regs[r]; };
  const U a = read((insn >> 5) & 31);
  U result;
  switch (insn & 0x7ffffc00u) {
    case 0x5ac01800: result = std::countr_zero(a); break;
    case 0x5ac01c00: result = std::popcount(a); break;
    case 0x5ac02000: result = S(a) < 0 ? U(0) - a : a; break;
    default: {
      unsigned op;
      U b;
      if ((insn & 0x7fe0f000u) == 0x1ac06000u) {
        op = (insn >> 10) & 3;
        b = read((insn >> 16) & 31);
      } else if ((insn & 0x7ff00000u) == 0x11c00000u) {
        op = (insn >> 18) & 3;
        const uint8_t imm = insn >> 10;
        b = (op & 1) ? U(imm) : U(int8_t(imm));
      } else {
        return false;
      }
      const bool less = (op & 1) ? a < b : S(a) < S(b);
      result = less == bool(op & 2) ? a : b;
    }
  }
  const unsigned rd = insn & 31;
  if (rd != 31) regs[rd] = result;
  return true;
}

template <typename Context>
bool emulate_cssc(uint32_t insn, Context& m) {
  if (!(insn >> 31 ? cssc<uint64_t>(insn, m.regs) : cssc<uint32_t>(insn, m.regs))) return false;
  m.pc += 4;
  return true;
}

// Encodes an A64 unconditional branch `B to` located at `from`, or returns false if out of ±128 MiB reach.
inline bool cssc_encode_b(uint64_t from, uint64_t to, uint32_t* out) {
  const int64_t delta = static_cast<int64_t>(to - from);
  if ((delta & 3) != 0 || delta < -(1LL << 27) || delta >= (1LL << 27)) return false;
  *out = 0x14000000u | (static_cast<uint32_t>(delta >> 2) & 0x03ffffffu);
  return true;
}

inline constexpr size_t kMaxCsscIslandWords = 12;

// Emits a plain ARM64 island at `at` implementing CSSC instruction `w` at `pc`, ending with `B pc+4`.
// Saves/restores NZCV conservatively below Darwin's 128-byte red zone for flag-clobbering kinds
// (abs, minmax, minmaxi). Sets *nop = true (and returns 0) when rd == 31 (destination is ZR).
// Returns the number of emitted instruction words (1..kMaxCsscIslandWords), or 0 if not a CSSC
// instruction or the return branch cannot reach pc+4.
inline size_t cssc_island_code(uint32_t w, uint64_t pc, uint64_t at, uint32_t* out, bool* nop) {
  *nop = false;
  enum class Kind { kNone, kCtz, kCnt, kAbs, kMinMax, kMinMaxI };
  Kind kind = Kind::kNone;
  if ((w & 0x7ffffc00u) == 0x5ac01800u) kind = Kind::kCtz;
  else if ((w & 0x7ffffc00u) == 0x5ac01c00u) kind = Kind::kCnt;
  else if ((w & 0x7ffffc00u) == 0x5ac02000u) kind = Kind::kAbs;
  else if ((w & 0x7fe0f000u) == 0x1ac06000u) kind = Kind::kMinMax;
  else if ((w & 0x7ff00000u) == 0x11c00000u) kind = Kind::kMinMaxI;
  if (kind == Kind::kNone) return 0;

  const uint32_t sf = w & (1u << 31);
  const uint32_t rd = w & 31u;
  const uint32_t rn = (w >> 5) & 31u;
  const uint32_t rm = (w >> 16) & 31u;
  if (rd == 31u) {
    *nop = true;
    return 0;
  }

  constexpr uint32_t kSubSP = 0xd10243ffu;  // SUB SP, SP, #144 (below 128B red zone + 16B scratch)
  constexpr uint32_t kAddSP = 0x910243ffu;  // ADD SP, SP, #144
  constexpr uint32_t kCmpShifted = 0x6b00001fu;
  constexpr uint32_t kCselBase = 0x1a800000u;
  constexpr uint32_t kCsnegBase = 0x5a800400u;
  constexpr uint32_t kSubsImm = 0x7100001fu;
  constexpr uint32_t kAddsImm = 0x3100001fu;
  constexpr uint32_t kMovzBase = 0x52800000u;
  constexpr uint32_t kMovnBase = 0x12800000u;
  constexpr uint32_t kRbitBase = 0x5ac00000u;
  constexpr uint32_t kClzBase = 0x5ac01000u;
  constexpr uint32_t kCondPL = 0x5u;
  static constexpr uint32_t kCond[4] = {0xcu, 0x8u, 0xbu, 0x3u};  // GT, HI, LT, LO
  static constexpr uint32_t kKeep[4] = {0xau, 0x2u, 0xdu, 0x9u};  // GE, HS, LE, LS

  uint32_t body[8];
  size_t nbody = 0;
  bool clobbers_flags = false;

  switch (kind) {
    case Kind::kCtz:
      body[nbody++] = sf | kRbitBase | (rn << 5) | rd;
      body[nbody++] = sf | kClzBase | (rd << 5) | rd;
      break;
    case Kind::kCnt: {
      const uint32_t fmov_in = sf ? 0x9e67001fu : 0x1e27001fu;
      body[nbody++] = kSubSP;
      body[nbody++] = 0x3d8003ffu;        // STR Q31, [SP]
      body[nbody++] = fmov_in | (rn << 5);
      body[nbody++] = 0x0e205bffu;        // CNT V31.8B, V31.8B
      body[nbody++] = 0x0e31bbffu;        // ADDV B31, V31.8B
      body[nbody++] = 0x1e2603e0u | rd;   // FMOV Wd, S31
      body[nbody++] = 0x3dc003ffu;        // LDR Q31, [SP]
      body[nbody++] = kAddSP;
      break;
    }
    case Kind::kAbs:
      clobbers_flags = true;
      body[nbody++] = sf | kSubsImm | (rn << 5);
      body[nbody++] = sf | kCsnegBase | (rn << 16) | (kCondPL << 12) | (rn << 5) | rd;
      break;
    case Kind::kMinMax: {
      clobbers_flags = true;
      const uint32_t cond = kCond[(w >> 10) & 3u];
      body[nbody++] = sf | kCmpShifted | (rm << 16) | (rn << 5);
      body[nbody++] = sf | kCselBase | (rm << 16) | (cond << 12) | (rn << 5) | rd;
      break;
    }
    case Kind::kMinMaxI: {
      clobbers_flags = true;
      const uint32_t opc = (w >> 18) & 3u;
      const uint32_t imm8 = (w >> 10) & 0xffu;
      const int64_t v = (opc & 1u) ? static_cast<int64_t>(imm8)
                                   : static_cast<int64_t>(static_cast<int8_t>(imm8));
      const uint32_t mov =
          (v < 0) ? (sf | kMovnBase | ((static_cast<uint32_t>(~v) & 0xffffu) << 5) | rd)
                  : (sf | kMovzBase | (static_cast<uint32_t>(v) << 5) | rd);
      if (rd != rn) {
        const uint32_t cond = kCond[opc];
        body[nbody++] = mov;
        body[nbody++] = sf | kCmpShifted | (rd << 16) | (rn << 5);
        body[nbody++] = sf | kCselBase | (rd << 16) | (cond << 12) | (rn << 5) | rd;
      } else {
        const uint32_t cmp =
            (v < 0) ? (sf | kAddsImm | (static_cast<uint32_t>(-v) << 10) | (rn << 5))
                    : (sf | kSubsImm | (static_cast<uint32_t>(v) << 10) | (rn << 5));
        const uint32_t keep = kKeep[opc];
        if (sf == 0) {
          body[nbody++] = cmp;
          body[nbody++] = 0x54000060u | keep;             // B.keep +12
          body[nbody++] = mov;
          body[nbody++] = 0x14000002u;                    // B +8
          body[nbody++] = 0x2a0003e0u | (rn << 16) | rd;  // MOV Wd, Wn (clears upper 32 bits)
        } else {
          body[nbody++] = cmp;
          body[nbody++] = 0x54000040u | keep;  // B.keep +8
          body[nbody++] = mov;
        }
      }
      break;
    }
    default:
      return 0;
  }

  size_t n = 0;
  if (clobbers_flags) {
    uint32_t t = 9;
    while (t == rd || t == rn || t == rm) ++t;
    out[n++] = kSubSP;
    out[n++] = 0xf90003e0u | t;  // STR Xt, [SP]
    out[n++] = 0xd53b4200u | t;  // MRS Xt, NZCV
    for (size_t i = 0; i < nbody; ++i) out[n++] = body[i];
    out[n++] = 0xd51b4200u | t;  // MSR NZCV, Xt
    out[n++] = 0xf94003e0u | t;  // LDR Xt, [SP]
    out[n++] = kAddSP;
  } else {
    for (size_t i = 0; i < nbody; ++i) out[n++] = body[i];
  }

  uint32_t back = 0;
  if (!cssc_encode_b(at + static_cast<uint64_t>(n) * 4, pc + 4, &back)) return 0;
  out[n++] = back;
  return n;
}

}  // namespace idroid::isa_compat
