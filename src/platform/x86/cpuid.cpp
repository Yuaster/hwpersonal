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
#include <cstring>
#include <string>

#if defined(__x86_64__) || defined(__i386__)
#include <cpuid.h>
#endif

namespace hwpersonal::platform::x86 {
namespace {

std::map<std::string, bool> empty_flags() {
  const char* const names[] = {
      "fpu",           "tsc",           "cx8",          "clfsh",
      "mmx",           "sse",           "sse2",         "sse3",
      "ssse3",         "sse4_1",        "sse4_2",       "sse4a",
      "avx",           "avx2",          "fma",          "fma4",
      "f16c",          "avx_vnni",      "aes",          "pclmulqdq",
      "sha",           "bmi1",          "bmi2",         "hle",
      "rtm",           "popcnt",        "movbe",        "rdrand",
      "rdseed",        "clflushopt",    "clwb",         "erms",
      "adx",           "lzcnt",         "cx16",         "dca",
      "ss",            "smx",           "sgx",          "vmx",
      "svm",           "smep",          "smap",         "gfni",
      "vaes",          "vpclmulqdq",    "movdiri",      "movdir64b",
      "fs_rep_mov",    "fz_rep_movsb",  "fs_rep_stosb", "fs_rep_cmpsb_scasb",
      "lam",           "uai",           "avx512f",      "avx512dq",
      "avx512bw",      "avx512vl",      "avx512cd",     "avx512er",
      "avx512pf",      "avx512_vnni",   "avx512_bf16",  "avx512_fp16",
      "avx512_ifma",   "avx512_vbmi",   "avx512_vbmi2", "avx512_vpopcntdq",
      "avx512_bitalg", "avx512_4vnniw", "avx512_4vbmi2", "avx512_4fmaps",
      "avx512_second_fma", "avx512_vp2intersect", "amx_tile", "amx_bf16",
      "amx_int8",      "amx_fp16",
  };
  std::map<std::string, bool> flags;
  for (const char* name : names) {
    flags[name] = false;
  }
  return flags;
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
  }
  return kEmptyLeaf;
}

typedef struct {
  uint32_t max_cpuid_leaf;
  Leaf leaf_0;
  Leaf leaf_1;
  Leaf leaf_7;
  Leaf leaf_7_1;
  uint32_t max_cpuid_leaf_ext;
  Leaf leaf_80000001;
  Leaf leaf_80000021;
  Leaf leaf_80000002;
  Leaf leaf_80000003;
  Leaf leaf_80000004;
} Leaves;

static Leaves ReadLeaves(void) {
  const Leaf leaf_0 = GetCpuidLeaf(0, 0);
  const uint32_t max_cpuid_leaf = leaf_0.eax;
  const Leaf leaf_80000000 = GetCpuidLeaf(0x80000000U, 0);
  Leaves leaves{};
  leaves.max_cpuid_leaf = max_cpuid_leaf;
  leaves.leaf_0 = leaf_0;
  leaves.leaf_1 = SafeCpuIdEx(max_cpuid_leaf, 0x00000001, 0);
  leaves.leaf_7 = SafeCpuIdEx(max_cpuid_leaf, 0x00000007, 0);
  leaves.leaf_7_1 = SafeCpuIdEx(max_cpuid_leaf, 0x00000007, 1);
  leaves.max_cpuid_leaf_ext = leaf_80000000.eax;
  leaves.leaf_80000001 = SafeCpuIdEx(leaf_80000000.eax, 0x80000001U, 0);
  leaves.leaf_80000021 = SafeCpuIdEx(leaf_80000000.eax, 0x80000021U, 0);
  leaves.leaf_80000002 = SafeCpuIdEx(leaf_80000000.eax, 0x80000002U, 0);
  leaves.leaf_80000003 = SafeCpuIdEx(leaf_80000000.eax, 0x80000003U, 0);
  leaves.leaf_80000004 = SafeCpuIdEx(leaf_80000000.eax, 0x80000004U, 0);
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
  bool fpu;
  bool tsc;
  bool cx8;
  bool clfsh;
  bool mmx;
  bool aes;
  bool erms;
  bool f16c;
  bool fma4;
  bool fma3;
  bool vaes;
  bool vpclmulqdq;
  bool bmi1;
  bool hle;
  bool bmi2;
  bool rtm;
  bool rdseed;
  bool clflushopt;
  bool clwb;
  bool sse;
  bool sse2;
  bool sse3;
  bool ssse3;
  bool sse4_1;
  bool sse4_2;
  bool sse4a;
  bool avx;
  bool avx_vnni;
  bool avx2;
  bool avx512f;
  bool avx512cd;
  bool avx512er;
  bool avx512pf;
  bool avx512bw;
  bool avx512dq;
  bool avx512vl;
  bool avx512ifma;
  bool avx512vbmi;
  bool avx512vbmi2;
  bool avx512vnni;
  bool avx512bitalg;
  bool avx512vpopcntdq;
  bool avx512_4vnniw;
  bool avx512_4vbmi2;
  bool avx512_second_fma;
  bool avx512_4fmaps;
  bool avx512_bf16;
  bool avx512_vp2intersect;
  bool avx512_fp16;
  bool amx_bf16;
  bool amx_tile;
  bool amx_int8;
  bool amx_fp16;
  bool pclmulqdq;
  bool smx;
  bool sgx;
  bool cx16;
  bool sha;
  bool popcnt;
  bool movbe;
  bool rdrnd;
  bool dca;
  bool ss;
  bool adx;
  bool lzcnt;
  bool gfni;
  bool movdiri;
  bool movdir64b;
  bool fs_rep_mov;
  bool fz_rep_movsb;
  bool fs_rep_stosb;
  bool fs_rep_cmpsb_scasb;
  bool lam;
  bool uai;
  // Project-specific virtualization/security flags in addition to the
  // upstream X86Features fields.
  bool vmx;
  bool svm;
  bool smep;
  bool smap;
} X86Features;

static std::string vendor_from_leaf(const Leaf& leaf_0) {
  char vendor[13] = {};
  std::memcpy(vendor, &leaf_0.ebx, 4);
  std::memcpy(vendor + 4, &leaf_0.edx, 4);
  std::memcpy(vendor + 8, &leaf_0.ecx, 4);
  return vendor;
}

static std::string raw_brand_string(const Leaves& leaves) {
  char brand[49] = {};
  if (leaves.max_cpuid_leaf_ext >= 0x80000004U) {
    const Leaf packed[3] = {
        leaves.leaf_80000002,
        leaves.leaf_80000003,
        leaves.leaf_80000004,
    };
    std::memcpy(brand, &packed, 48);
  }
  return brand;
}

// Copied from cpu_features HasSecondFMA(). The brand string is indexed in the
// same 48-byte CPUID layout as the upstream implementation.
static bool HasSecondFMA(uint32_t model, const std::string& brand) {
  const auto at = [&](size_t index) -> char {
    return index < brand.size() ? brand[index] : '\0';
  };
  // Skylake server
  if (model == 0x55) {
    // detect Xeon
    if (at(9) == 'X') {
      // detect Silver or Bronze
      if (at(17) == 'S' || at(17) == 'B') return false;
      // detect Gold 5_20 and below, except for Gold 53__
      if (at(17) == 'G' && at(22) == '5') {
        return (at(23) == '3') || (at(24) == '2' && at(25) == '2');
      }
      // detect Xeon W 210x
      if (at(17) == 'W' && at(21) == '0') return false;
      // detect Xeon D 2xxx
      if (at(17) == 'D' && at(19) == '2' && at(20) == '1') return false;
    }
    return true;
  }
  // Cannon Lake client
  if (model == 0x66) return false;
  // Ice Lake client
  if (model == 0x7d || model == 0x7e) return false;
  // This is the right default...
  return true;
}

// Subset of cpu_features ParseCpuId() covering all X86Features fields
// exposed by this project's isa_x86 collector.
static void ParseCpuId(const Leaves& leaves,
                       uint32_t family,
                       uint32_t model,
                       const std::string& brand_string,
                       X86Features& info,
                       OsPreserves& os_preserves) {
  const Leaf leaf_1 = leaves.leaf_1;
  const Leaf leaf_7 = leaves.leaf_7;
  const Leaf leaf_7_1 = leaves.leaf_7_1;
  const Leaf leaf_80000001 = leaves.leaf_80000001;

  const bool have_xsave = IsBitSet(leaf_1.ecx, 26);
  const bool have_osxsave = IsBitSet(leaf_1.ecx, 27);
  const bool have_xcr0 = have_xsave && have_osxsave;

  // Scalar and non-vector feature bits.
  info.fpu = IsBitSet(leaf_1.edx, 0);
  info.tsc = IsBitSet(leaf_1.edx, 4);
  info.cx8 = IsBitSet(leaf_1.edx, 8);
  info.clfsh = IsBitSet(leaf_1.edx, 19);
  info.mmx = IsBitSet(leaf_1.edx, 23);
  info.sse = IsBitSet(leaf_1.edx, 25);
  info.sse2 = IsBitSet(leaf_1.edx, 26);
  info.ss = IsBitSet(leaf_1.edx, 27);
  info.sse3 = IsBitSet(leaf_1.ecx, 0);
  info.pclmulqdq = IsBitSet(leaf_1.ecx, 1);
  info.vmx = IsBitSet(leaf_1.ecx, 5);
  info.smx = IsBitSet(leaf_1.ecx, 6);
  info.ssse3 = IsBitSet(leaf_1.ecx, 9);
  info.cx16 = IsBitSet(leaf_1.ecx, 13);
  info.dca = IsBitSet(leaf_1.ecx, 18);
  info.sse4_1 = IsBitSet(leaf_1.ecx, 19);
  info.sse4_2 = IsBitSet(leaf_1.ecx, 20);
  info.movbe = IsBitSet(leaf_1.ecx, 22);
  info.popcnt = IsBitSet(leaf_1.ecx, 23);
  info.aes = IsBitSet(leaf_1.ecx, 25);
  info.f16c = IsBitSet(leaf_1.ecx, 29);
  info.rdrnd = IsBitSet(leaf_1.ecx, 30);
  info.svm = IsBitSet(leaf_80000001.ecx, 2);
  info.lzcnt = IsBitSet(leaf_80000001.ecx, 5);

  info.sgx = IsBitSet(leaf_7.ebx, 2);
  info.bmi1 = IsBitSet(leaf_7.ebx, 3);
  info.hle = IsBitSet(leaf_7.ebx, 4);
  info.smep = IsBitSet(leaf_7.ebx, 7);
  info.bmi2 = IsBitSet(leaf_7.ebx, 8);
  info.erms = IsBitSet(leaf_7.ebx, 9);
  info.rtm = IsBitSet(leaf_7.ebx, 11);
  info.rdseed = IsBitSet(leaf_7.ebx, 18);
  info.adx = IsBitSet(leaf_7.ebx, 19);
  info.smap = IsBitSet(leaf_7.ebx, 20);
  info.clflushopt = IsBitSet(leaf_7.ebx, 23);
  info.clwb = IsBitSet(leaf_7.ebx, 24);
  info.sha = IsBitSet(leaf_7.ebx, 29);
  info.gfni = IsBitSet(leaf_7.ecx, 8);
  info.vaes = IsBitSet(leaf_7.ecx, 9);
  info.vpclmulqdq = IsBitSet(leaf_7.ecx, 10);
  info.movdiri = IsBitSet(leaf_7.ecx, 27);
  info.movdir64b = IsBitSet(leaf_7.ecx, 28);
  info.fs_rep_mov = IsBitSet(leaf_7.edx, 4);
  info.fz_rep_movsb = IsBitSet(leaf_7_1.eax, 10);
  info.fs_rep_stosb = IsBitSet(leaf_7_1.eax, 11);
  info.fs_rep_cmpsb_scasb = IsBitSet(leaf_7_1.eax, 12);
  info.lam = IsBitSet(leaf_7_1.eax, 26);

  // CPU with AVX expose XCR0 which enables checking vector extensions OS
  // support through cpuid.
  if (have_xcr0) {
    const uint32_t xcr0_eax = GetXCR0Eax();
    os_preserves.sse_registers = HasXmmOsXSave(xcr0_eax);
    os_preserves.avx_registers = HasYmmOsXSave(xcr0_eax);
    os_preserves.avx512_registers = HasZmmOsXSave(xcr0_eax);
    os_preserves.amx_registers = HasTmmOsXSave(xcr0_eax);

    if (os_preserves.avx_registers) {
      info.avx = IsBitSet(leaf_1.ecx, 28);
      info.fma3 = IsBitSet(leaf_1.ecx, 12);
      info.avx_vnni = IsBitSet(leaf_7_1.eax, 4);
      info.avx2 = IsBitSet(leaf_7.ebx, 5);
    }
    if (os_preserves.avx512_registers) {
      info.avx512f = IsBitSet(leaf_7.ebx, 16);
      info.avx512cd = IsBitSet(leaf_7.ebx, 28);
      info.avx512er = IsBitSet(leaf_7.ebx, 27);
      info.avx512pf = IsBitSet(leaf_7.ebx, 26);
      info.avx512bw = IsBitSet(leaf_7.ebx, 30);
      info.avx512dq = IsBitSet(leaf_7.ebx, 17);
      info.avx512vl = IsBitSet(leaf_7.ebx, 31);
      info.avx512ifma = IsBitSet(leaf_7.ebx, 21);
      info.avx512vbmi = IsBitSet(leaf_7.ecx, 1);
      info.avx512vbmi2 = IsBitSet(leaf_7.ecx, 6);
      info.avx512vnni = IsBitSet(leaf_7.ecx, 11);
      info.avx512bitalg = IsBitSet(leaf_7.ecx, 12);
      info.avx512vpopcntdq = IsBitSet(leaf_7.ecx, 14);
      info.avx512_4vnniw = IsBitSet(leaf_7.edx, 2);
      info.avx512_4vbmi2 = IsBitSet(leaf_7.edx, 3);
      info.avx512_4fmaps = IsBitSet(leaf_7.edx, 3);
      info.avx512_second_fma = HasSecondFMA(model, brand_string);
      info.avx512_bf16 = IsBitSet(leaf_7_1.eax, 5);
      info.avx512_fp16 = IsBitSet(leaf_7.edx, 23);
      info.avx512_vp2intersect = IsBitSet(leaf_7.edx, 8);
    }
    if (os_preserves.amx_registers) {
      info.amx_bf16 = IsBitSet(leaf_7.edx, 22);
      info.amx_tile = IsBitSet(leaf_7.edx, 24);
      info.amx_int8 = IsBitSet(leaf_7.edx, 25);
      info.amx_fp16 = IsBitSet(leaf_7_1.eax, 21);
    }
  }
  (void)family;
}

static void ParseExtraAMDCpuId(const Leaves& leaves, X86Features& info,
                               const OsPreserves& os_preserves) {
  const Leaf leaf_80000001 = leaves.leaf_80000001;
  if (os_preserves.sse_registers) {
    info.sse4a = IsBitSet(leaf_80000001.ecx, 6);
  }
  if (os_preserves.avx_registers) {
    info.fma4 = IsBitSet(leaf_80000001.ecx, 16);
  }
  info.uai = IsBitSet(leaves.leaf_80000021.eax, 7);
}

#endif  // defined(__x86_64__) || defined(__i386__)

}  // namespace

std::map<std::string, bool> read_isa_flags() {
  auto flags = empty_flags();

#if defined(__x86_64__) || defined(__i386__)
  const Leaves leaves = ReadLeaves();
  const Leaf leaf_1 = leaves.leaf_1;
  const uint32_t family = ExtractBitRange(leaf_1.eax, 11, 8) +
                          ExtractBitRange(leaf_1.eax, 27, 20);
  const uint32_t model = (ExtractBitRange(leaf_1.eax, 19, 16) << 4) +
                         ExtractBitRange(leaf_1.eax, 7, 4);
  const std::string brand_string = raw_brand_string(leaves);
  const std::string vendor = vendor_from_leaf(leaves.leaf_0);
  const bool is_amd = vendor == "AuthenticAMD";
  const bool is_hygon = vendor == "HygonGenuine";

  X86Features info{};
  OsPreserves os_preserves{};
  ParseCpuId(leaves, family, model, brand_string, info, os_preserves);
  if (is_amd || is_hygon) {
    ParseExtraAMDCpuId(leaves, info, os_preserves);
  }

  flags["fpu"] = info.fpu;
  flags["tsc"] = info.tsc;
  flags["cx8"] = info.cx8;
  flags["clfsh"] = info.clfsh;
  flags["mmx"] = info.mmx;
  flags["sse"] = info.sse;
  flags["sse2"] = info.sse2;
  flags["sse3"] = info.sse3;
  flags["ssse3"] = info.ssse3;
  flags["sse4_1"] = info.sse4_1;
  flags["sse4_2"] = info.sse4_2;
  flags["avx"] = info.avx;
  flags["avx2"] = info.avx2;
  flags["fma"] = info.fma3;
  flags["f16c"] = info.f16c;
  flags["avx_vnni"] = info.avx_vnni;
  flags["aes"] = info.aes;
  flags["pclmulqdq"] = info.pclmulqdq;
  flags["sha"] = info.sha;
  flags["bmi1"] = info.bmi1;
  flags["bmi2"] = info.bmi2;
  flags["popcnt"] = info.popcnt;
  flags["movbe"] = info.movbe;
  flags["rdrand"] = info.rdrnd;
  flags["rdseed"] = info.rdseed;
  flags["vmx"] = info.vmx;
  flags["svm"] = info.svm;
  flags["smep"] = info.smep;
  flags["smap"] = info.smap;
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
  flags["avx512cd"] = info.avx512cd;
  flags["avx512er"] = info.avx512er;
  flags["avx512pf"] = info.avx512pf;
  flags["avx512_4vnniw"] = info.avx512_4vnniw;
  flags["avx512_4vbmi2"] = info.avx512_4vbmi2;
  flags["avx512_4fmaps"] = info.avx512_4fmaps;
  flags["avx512_second_fma"] = info.avx512_second_fma;
  flags["avx512_vp2intersect"] = info.avx512_vp2intersect;
  flags["amx_tile"] = info.amx_tile;
  flags["amx_bf16"] = info.amx_bf16;
  flags["amx_int8"] = info.amx_int8;
  flags["amx_fp16"] = info.amx_fp16;
  flags["fma4"] = info.fma4;
  flags["sse4a"] = info.sse4a;
  flags["erms"] = info.erms;
  flags["hle"] = info.hle;
  flags["rtm"] = info.rtm;
  flags["clflushopt"] = info.clflushopt;
  flags["clwb"] = info.clwb;
  flags["smx"] = info.smx;
  flags["sgx"] = info.sgx;
  flags["cx16"] = info.cx16;
  flags["dca"] = info.dca;
  flags["ss"] = info.ss;
  flags["adx"] = info.adx;
  flags["lzcnt"] = info.lzcnt;
  flags["movdiri"] = info.movdiri;
  flags["movdir64b"] = info.movdir64b;
  flags["fs_rep_mov"] = info.fs_rep_mov;
  flags["fz_rep_movsb"] = info.fz_rep_movsb;
  flags["fs_rep_stosb"] = info.fs_rep_stosb;
  flags["fs_rep_cmpsb_scasb"] = info.fs_rep_cmpsb_scasb;
  flags["lam"] = info.lam;
  flags["uai"] = info.uai;
#endif

  return flags;
}

AmxTileInfo read_amx_tile_info() {
  AmxTileInfo info;
#if defined(__x86_64__) || defined(__i386__)
  const Leaf leaf_0 = GetCpuidLeaf(0, 0);
  if (leaf_0.eax < 0x1DU) {
    return info;
  }
  const Leaf main = GetCpuidLeaf(0x1DU, 0);
  info.max_palette = static_cast<int>(main.eax);
  if (main.eax < 1U) {
    return info;
  }
  const Leaf palette = GetCpuidLeaf(0x1DU, 1);
  info.total_tile_bytes = static_cast<int>(palette.eax & 0xFFFFU);
  info.bytes_per_tile = static_cast<int>((palette.eax >> 16) & 0xFFFFU);
  info.bytes_per_row = static_cast<int>(palette.ebx & 0xFFFFU);
  info.tile_registers = static_cast<int>((palette.ebx >> 16) & 0xFFFFU);
  info.max_rows = static_cast<int>(palette.ecx & 0xFFFFU);
  info.supported = info.tile_registers > 0 && info.max_rows > 0 &&
                   info.bytes_per_row > 0 && info.bytes_per_tile > 0 &&
                   info.total_tile_bytes > 0;
#endif
  return info;
}

}  // namespace hwpersonal::platform::x86
