/*
 * Portions of this file are adapted from google/cpu_features v0.11.0:
 *   src/impl_x86__base_implementation.inl
 *   include/internal/bit_utils.h
 *   include/internal/cpuid_x86.h
 *
 * Copyright 2017 Google LLC
 * Copyright 2020 Intel Corporation
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *    http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 * See docs/licenses/cpu-features-LICENSE.
 */

#include "hwpersonal/platform/x86/cpuid.hpp"

#include <cassert>
#include <cstdint>

#if defined(__x86_64__) || defined(__i386__)
#include <cpuid.h>
#endif

namespace hwpersonal::platform::x86 {
namespace {

std::map<std::string, bool> empty_flags() {
  return {
      {"avx2", false},
      {"fma", false},
      {"f16c", false},
      {"avx_vnni", false},
      {"avx512f", false},
      {"avx512dq", false},
      {"avx512bw", false},
      {"avx512vl", false},
      {"avx512_vnni", false},
      {"avx512_bf16", false},
      {"avx512_fp16", false},
      {"avx512_ifma", false},
      {"avx512_vbmi", false},
      {"avx512_vbmi2", false},
      {"avx512_vpopcntdq", false},
      {"avx512_bitalg", false},
      {"gfni", false},
      {"vaes", false},
      {"vpclmulqdq", false},
      {"amx_tile", false},
      {"amx_bf16", false},
      {"amx_int8", false},
      {"amx_fp16", false},
  };
}

#if defined(__x86_64__) || defined(__i386__)

// ---------------------------------------------------------------------------
// Copied from cpu_features include/internal/bit_utils.h.
// ---------------------------------------------------------------------------

inline bool IsBitSet(uint32_t reg, uint32_t bit) {
  return (reg >> bit) & 0x1;
}

inline uint32_t ExtractBitRange(uint32_t reg, uint32_t msb, uint32_t lsb) {
  const uint64_t bits = msb - lsb + 1ULL;
  const uint64_t mask = (1ULL << bits) - 1ULL;
  assert(msb >= lsb);
  return (reg >> lsb) & mask;
}

// ---------------------------------------------------------------------------
// Copied from cpu_features src/impl_x86__base_implementation.inl.
// ---------------------------------------------------------------------------

struct Leaf {
  uint32_t eax, ebx, ecx, edx;
};

Leaf GetCpuidLeaf(uint32_t leaf_id, int ecx) {
  Leaf leaf;
  __cpuid_count(leaf_id, ecx, leaf.eax, leaf.ebx, leaf.ecx, leaf.edx);
  return leaf;
}

uint32_t GetXCR0Eax(void) {
  uint32_t eax, edx;
  /* named form of xgetbv not supported on OSX, so must use byte form, see:
     https://github.com/asmjit/asmjit/issues/78
   */
  __asm(".byte 0x0F, 0x01, 0xd0" : "=a"(eax), "=d"(edx) : "c"(0));
  return eax;
}

static const Leaf kEmptyLeaf{};

static Leaf SafeCpuIdEx(uint32_t max_cpuid_leaf, uint32_t leaf_id, int ecx) {
  if (leaf_id <= max_cpuid_leaf) {
    return GetCpuidLeaf(leaf_id, ecx);
  } else {
    return kEmptyLeaf;
  }
}

typedef struct {
  uint32_t max_cpuid_leaf;
  Leaf leaf_1;    // Family, Model, Stepping
  Leaf leaf_7;    // Features
  Leaf leaf_7_1;  // Features
} Leaves;

static Leaves ReadLeaves(void) {
  const Leaf leaf_0 = GetCpuidLeaf(0, 0);
  const uint32_t max_cpuid_leaf = leaf_0.eax;
  Leaves leaves{};
  leaves.max_cpuid_leaf = max_cpuid_leaf;
  leaves.leaf_1 = SafeCpuIdEx(max_cpuid_leaf, 0x00000001, 0);
  leaves.leaf_7 = SafeCpuIdEx(max_cpuid_leaf, 0x00000007, 0);
  leaves.leaf_7_1 = SafeCpuIdEx(max_cpuid_leaf, 0x00000007, 1);
  return leaves;
}

// ---------------------------------------------------------------------------
// OS XSAVE masks copied from cpu_features
// src/impl_x86__base_implementation.inl.
// ---------------------------------------------------------------------------

#define MASK_XMM 0x2
#define MASK_YMM 0x4
#define MASK_MASKREG 0x20
#define MASK_ZMM0_15 0x40
#define MASK_ZMM16_31 0x80
#define MASK_XTILECFG 0x20000
#define MASK_XTILEDATA 0x40000

static bool HasMask(uint32_t value, uint32_t mask) {
  return (value & mask) == mask;
}

static bool HasXmmOsXSave(uint32_t xcr0_eax) {
  return HasMask(xcr0_eax, MASK_XMM);
}

static bool HasYmmOsXSave(uint32_t xcr0_eax) {
  return HasMask(xcr0_eax, MASK_XMM | MASK_YMM);
}

static bool HasZmmOsXSave(uint32_t xcr0_eax) {
  return HasMask(xcr0_eax, MASK_XMM | MASK_YMM | MASK_MASKREG | MASK_ZMM0_15 |
                               MASK_ZMM16_31);
}

static bool HasTmmOsXSave(uint32_t xcr0_eax) {
  return HasMask(xcr0_eax, MASK_XMM | MASK_YMM | MASK_MASKREG | MASK_ZMM0_15 |
                               MASK_ZMM16_31 | MASK_XTILECFG | MASK_XTILEDATA);
}

typedef struct {
  bool sse_registers;
  bool avx_registers;
  bool avx512_registers;
  bool amx_registers;
} OsPreserves;

typedef struct {
  bool f16c;
  bool gfni;
  bool vaes;
  bool vpclmulqdq;
  bool fma3;
  bool avx_vnni;
  bool avx2;
  bool avx512f;
  bool avx512cd;
  bool avx512bw;
  bool avx512dq;
  bool avx512vl;
  bool avx512ifma;
  bool avx512vbmi;
  bool avx512vbmi2;
  bool avx512vnni;
  bool avx512bitalg;
  bool avx512vpopcntdq;
  bool avx512_bf16;
  bool avx512_fp16;
  bool amx_bf16;
  bool amx_tile;
  bool amx_int8;
  bool amx_fp16;
} X86Features;

// Subset of cpu_features ParseCpuId() covering the fields exposed by
// this project's isa_x86 collector.
static void ParseCpuId(const Leaves& leaves, X86Features& info, OsPreserves& os_preserves) {
  const Leaf leaf_1 = leaves.leaf_1;
  const Leaf leaf_7 = leaves.leaf_7;
  const Leaf leaf_7_1 = leaves.leaf_7_1;

  const bool have_xsave = IsBitSet(leaf_1.ecx, 26);
  const bool have_osxsave = IsBitSet(leaf_1.ecx, 27);
  const bool have_xcr0 = have_xsave && have_osxsave;

  // Non-vector feature bits.
  info.f16c = IsBitSet(leaf_1.ecx, 29);
  info.gfni = IsBitSet(leaf_7.ecx, 8);
  info.vaes = IsBitSet(leaf_7.ecx, 9);
  info.vpclmulqdq = IsBitSet(leaf_7.ecx, 10);

  // CPU with AVX expose XCR0 which enables checking vector extensions OS
  // support through cpuid.
  if (have_xcr0) {
    const uint32_t xcr0_eax = GetXCR0Eax();
    os_preserves.sse_registers = HasXmmOsXSave(xcr0_eax);
    os_preserves.avx_registers = HasYmmOsXSave(xcr0_eax);
    os_preserves.avx512_registers = HasZmmOsXSave(xcr0_eax);
    os_preserves.amx_registers = HasTmmOsXSave(xcr0_eax);

    if (os_preserves.avx_registers) {
      info.fma3 = IsBitSet(leaf_1.ecx, 12);
      info.avx_vnni = IsBitSet(leaf_7_1.eax, 4);
      info.avx2 = IsBitSet(leaf_7.ebx, 5);
    }
    if (os_preserves.avx512_registers) {
      info.avx512f = IsBitSet(leaf_7.ebx, 16);
      info.avx512cd = IsBitSet(leaf_7.ebx, 28);
      info.avx512bw = IsBitSet(leaf_7.ebx, 30);
      info.avx512dq = IsBitSet(leaf_7.ebx, 17);
      info.avx512vl = IsBitSet(leaf_7.ebx, 31);
      info.avx512ifma = IsBitSet(leaf_7.ebx, 21);
      info.avx512vbmi = IsBitSet(leaf_7.ecx, 1);
      info.avx512vbmi2 = IsBitSet(leaf_7.ecx, 6);
      info.avx512vnni = IsBitSet(leaf_7.ecx, 11);
      info.avx512bitalg = IsBitSet(leaf_7.ecx, 12);
      info.avx512vpopcntdq = IsBitSet(leaf_7.ecx, 14);
      info.avx512_bf16 = IsBitSet(leaf_7_1.eax, 5);
      info.avx512_fp16 = IsBitSet(leaf_7.edx, 23);
    }
    if (os_preserves.amx_registers) {
      info.amx_bf16 = IsBitSet(leaf_7.edx, 22);
      info.amx_tile = IsBitSet(leaf_7.edx, 24);
      info.amx_int8 = IsBitSet(leaf_7.edx, 25);
      info.amx_fp16 = IsBitSet(leaf_7_1.eax, 21);
    }
  }
}

#endif  // defined(__x86_64__) || defined(__i386__)

}  // namespace

std::map<std::string, bool> read_isa_flags() {
  auto flags = empty_flags();

#if defined(__x86_64__) || defined(__i386__)
  const Leaves leaves = ReadLeaves();
  X86Features info{};
  OsPreserves os_preserves{};
  ParseCpuId(leaves, info, os_preserves);

  flags["f16c"] = info.f16c;
  flags["fma"] = info.fma3;
  flags["avx2"] = info.avx2;
  flags["avx_vnni"] = info.avx_vnni;
  flags["gfni"] = info.gfni;
  flags["vaes"] = info.vaes;
  flags["vpclmulqdq"] = info.vpclmulqdq;
  flags["avx512f"] = info.avx512f;
  flags["avx512dq"] = info.avx512dq;
  flags["avx512bw"] = info.avx512bw;
  flags["avx512vl"] = info.avx512vl;
  flags["avx512_vnni"] = info.avx512vnni;
  flags["avx512_bf16"] = info.avx512_bf16;
  flags["avx512_fp16"] = info.avx512_fp16;
  flags["avx512_ifma"] = info.avx512ifma;
  flags["avx512_vbmi"] = info.avx512vbmi;
  flags["avx512_vbmi2"] = info.avx512vbmi2;
  flags["avx512_vpopcntdq"] = info.avx512vpopcntdq;
  flags["avx512_bitalg"] = info.avx512bitalg;
  flags["amx_tile"] = info.amx_tile;
  flags["amx_bf16"] = info.amx_bf16;
  flags["amx_int8"] = info.amx_int8;
  flags["amx_fp16"] = info.amx_fp16;
  (void)ExtractBitRange;  // retained from upstream bit_utils.h for parity
#endif

  return flags;
}

}  // namespace hwpersonal::platform::x86
