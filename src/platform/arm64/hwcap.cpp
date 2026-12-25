/*
 * SPDX-License-Identifier: BSD-2-Clause AND Apache-2.0
 *
 * Portions of this file are adapted from:
 * pytorch/cpuinfo commit 0d9e8c783663a96e299a6d9ee5ae5bb5ed96e07a
 *   src/arm/linux/hwcap.c
 *   src/arm/linux/aarch64-isa.c
 *   src/arm/linux/api.h
 *   src/arm/midr.h
 * Copyright (c) 2019 Google LLC
 * Copyright (c) 2017-2018 Facebook Inc.
 * Copyright (C) 2012-2017 Georgia Institute of Technology
 * Copyright (C) 2010-2012 Marat Dukhan
 *
 * /proc/self/auxv fallback pattern adapted from google/cpu_features 0.11.0
 * src/hwcaps_linux_or_android.c:
 * Copyright 2023 Google LLC (Apache-2.0; see docs/licenses/).
 */

#include "hwpersonal/platform/arm64/hwcap.hpp"

#if defined(__aarch64__)
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <sys/auxv.h>
#include <sys/prctl.h>
#include <elf.h>
#include <vector>

#ifndef PR_SVE_GET_VL
#define PR_SVE_GET_VL 51
#endif
#ifndef PR_SVE_VL_LEN_MASK
#define PR_SVE_VL_LEN_MASK 0xffff
#endif
#ifndef PR_SME_GET_VL
#define PR_SME_GET_VL 64
#endif
#ifndef PR_SME_VL_LEN_MASK
#define PR_SME_VL_LEN_MASK 0xffff
#endif
#endif

namespace hwpersonal::platform::arm64 {
namespace {

#if defined(__aarch64__)

// Feature bit values copied from cpuinfo src/arm/linux/api.h
// (arch/arm64/include/uapi/asm/hwcap.h).
constexpr uint64_t kFeatureFp = UINT64_C(0x00000001);
constexpr uint64_t kFeatureAsimd = UINT64_C(0x00000002);
constexpr uint64_t kFeatureAes = UINT64_C(0x00000008);
constexpr uint64_t kFeaturePmull = UINT64_C(0x00000010);
constexpr uint64_t kFeatureSha1 = UINT64_C(0x00000020);
constexpr uint64_t kFeatureSha2 = UINT64_C(0x00000040);
constexpr uint64_t kFeatureCrc32 = UINT64_C(0x00000080);
constexpr uint64_t kFeatureAtomics = UINT64_C(0x00000100);
constexpr uint64_t kFeatureFphp = UINT64_C(0x00000200);
constexpr uint64_t kFeatureAsimdhp = UINT64_C(0x00000400);
constexpr uint64_t kFeatureJscvt = UINT64_C(0x00002000);
constexpr uint64_t kFeatureFcma = UINT64_C(0x00004000);
constexpr uint64_t kFeatureSha3 = UINT64_C(0x00020000);
constexpr uint64_t kFeatureSm3 = UINT64_C(0x00040000);
constexpr uint64_t kFeatureSm4 = UINT64_C(0x00080000);
constexpr uint64_t kFeatureAsimddp = UINT64_C(0x00100000);
constexpr uint64_t kFeatureAsimdfhm = UINT64_C(0x00800000);
constexpr uint64_t kFeatureSve = UINT64_C(0x00400000);

constexpr uint64_t kFeature2Sve2 = UINT64_C(0x00000002);
constexpr uint64_t kFeature2SveBf16 = UINT64_C(0x00001000);
constexpr uint64_t kFeature2I8mm = UINT64_C(0x00002000);
constexpr uint64_t kFeature2Bf16 = UINT64_C(0x00004000);
constexpr uint64_t kFeature2Sme = UINT64_C(0x00800000);
constexpr uint64_t kFeature2Sme2 = UINT64_C(0x0000002000000000);

// Adapted from cpuinfo src/arm/midr.h.
constexpr uint32_t kMidrImplementerMask = UINT32_C(0xFF000000);
constexpr uint32_t kMidrPartMask = UINT32_C(0x0000FFF0);
constexpr uint32_t kMidrCoreMask = kMidrImplementerMask | kMidrPartMask;

// Fallback from cpu_features GetElfHwcapFromProcSelfAuxv(), using the
// 64-bit ELF auxv layout on AArch64.
bool read_auxv_value(uint32_t type, uint64_t& value) {
  std::ifstream in("/proc/self/auxv", std::ios::binary);
  if (!in) {
    return false;
  }
  Elf64_auxv_t entry{};
  while (in.read(reinterpret_cast<char*>(&entry), sizeof(entry))) {
    if (entry.a_type == AT_NULL) {
      break;
    }
    if (entry.a_type == type) {
      value = static_cast<uint64_t>(entry.a_un.a_val);
      return true;
    }
  }
  return false;
}

// Adapted from cpuinfo src/arm/linux/hwcap.c:
// cpuinfo_arm64_linux_hwcap_from_getauxval().
bool read_hwcap(uint64_t& hwcap, uint64_t& hwcap2) {
  hwcap = static_cast<uint64_t>(getauxval(AT_HWCAP));
  hwcap2 = static_cast<uint64_t>(getauxval(AT_HWCAP2));
  // In sandboxed/non-glibc environments getauxval may return 0; parse
  // /proc/self/auxv as a fallback.
  if (hwcap == 0) {
    read_auxv_value(AT_HWCAP, hwcap);
  }
  if (hwcap2 == 0) {
    read_auxv_value(AT_HWCAP2, hwcap2);
  }
  return true;
}

// /proc/cpuinfo Features fallback adapted from cpu_features
// impl_aarch64_linux_or_android.c / CPUFeaturesFillProcCpuInfoData.
std::vector<std::string> read_proc_features() {
  std::vector<std::string> features;
  std::ifstream in("/proc/cpuinfo");
  std::string line;
  while (std::getline(in, line)) {
    const auto colon = line.find(':');
    if (colon == std::string::npos) {
      continue;
    }
    const std::string key = line.substr(0, colon);
    if (key.find("Features") == std::string::npos) {
      continue;
    }
    std::istringstream values(line.substr(colon + 1));
    std::string value;
    while (values >> value) {
      features.push_back(value);
    }
    break;
  }
  return features;
}

bool has_feature(const std::vector<std::string>& features, const char* name) {
  return std::find(features.begin(), features.end(), name) != features.end();
}

// Read the MIDR used by cpuinfo's fp16arith fallback heuristic.
uint32_t read_midr() {
  std::ifstream in("/sys/devices/system/cpu/cpu0/regs/identification/midr_el1");
  std::string text;
  if (in >> text) {
    char* end = nullptr;
    const unsigned long long value = std::strtoull(text.c_str(), &end, 0);
    if (end != text.c_str()) {
      return static_cast<uint32_t>(value);
    }
  }

  // Older kernels may not expose MIDR sysfs; parse the CPU implementer/part
  // fields exposed by cpuinfo's arm/linux/cpuinfo.c format.
  std::ifstream cpuinfo("/proc/cpuinfo");
  std::string line;
  uint32_t implementer = 0;
  uint32_t part = 0;
  bool have_implementer = false;
  bool have_part = false;
  while (std::getline(cpuinfo, line)) {
    const auto colon = line.find(':');
    if (colon == std::string::npos) {
      continue;
    }
    const std::string key = line.substr(0, colon);
    const std::string value = line.substr(colon + 1);
    char* end = nullptr;
    if (key.find("CPU implementer") != std::string::npos) {
      implementer = static_cast<uint32_t>(std::strtoul(value.c_str(), &end, 0));
      have_implementer = end != value.c_str();
    } else if (key.find("CPU part") != std::string::npos) {
      part = static_cast<uint32_t>(std::strtoul(value.c_str(), &end, 0));
      have_part = end != value.c_str();
    }
    if (have_implementer && have_part) {
      return (implementer << 24) | (part << 4);
    }
  }
  return 0;
}

#endif

}  // namespace

ArmIsaInfo read_isa_info() {
  ArmIsaInfo info;
#if defined(__aarch64__)
  uint64_t hwcap = 0;
  uint64_t hwcap2 = 0;
  info.supported = read_hwcap(hwcap, hwcap2);

  const std::vector<std::string> proc_features = read_proc_features();

  info.fp = (hwcap & kFeatureFp) != 0 || has_feature(proc_features, "fp");
  info.asimd = (hwcap & kFeatureAsimd) != 0 || has_feature(proc_features, "asimd");
  info.aes = (hwcap & kFeatureAes) != 0 || has_feature(proc_features, "aes");
  info.pmull = (hwcap & kFeaturePmull) != 0 || has_feature(proc_features, "pmull");
  info.sha1 = (hwcap & kFeatureSha1) != 0 || has_feature(proc_features, "sha1");
  info.sha2 = (hwcap & kFeatureSha2) != 0 || has_feature(proc_features, "sha2");
  info.crc32 = (hwcap & kFeatureCrc32) != 0 || has_feature(proc_features, "crc32");
  info.atomics = (hwcap & kFeatureAtomics) != 0 || has_feature(proc_features, "atomics");
  info.fhm = (hwcap & kFeatureAsimdfhm) != 0 || has_feature(proc_features, "asimdfhm");
  info.jscvt = (hwcap & kFeatureJscvt) != 0 || has_feature(proc_features, "jscvt");
  info.fcma = (hwcap & kFeatureFcma) != 0 || has_feature(proc_features, "fcma");
  info.sha3 = (hwcap & kFeatureSha3) != 0 || has_feature(proc_features, "sha3");
  info.sm3 = (hwcap & kFeatureSm3) != 0 || has_feature(proc_features, "sm3");
  info.sm4 = (hwcap & kFeatureSm4) != 0 || has_feature(proc_features, "sm4");
  info.asimddp = (hwcap & kFeatureAsimddp) != 0 || has_feature(proc_features, "asimddp");
  info.sve = (hwcap & kFeatureSve) != 0 || has_feature(proc_features, "sve");

  // Adapted from cpuinfo src/arm/linux/aarch64-isa.c.
  const uint32_t midr = read_midr();
  const uint64_t fp16arith_mask = kFeatureFphp | kFeatureAsimdhp;
  if ((hwcap & fp16arith_mask) == fp16arith_mask ||
      (has_feature(proc_features, "fphp") && has_feature(proc_features, "asimdhp"))) {
    info.fp16 = true;
  } else if (midr != 0) {
    // cpuinfo whitelist of cores known to support FP16 arithmetic even when
    // old kernels omit one/both HWCAP bits.
    switch (midr & kMidrCoreMask) {
      case UINT32_C(0x4100D050):  // Cortex-A55
      case UINT32_C(0x4100D060):  // Cortex-A65
      case UINT32_C(0x4100D0A0):  // Cortex-A75
      case UINT32_C(0x4100D0B0):  // Cortex-A76
      case UINT32_C(0x4100D0C0):  // Neoverse N1
      case UINT32_C(0x4100D0D0):  // Cortex-A77
      case UINT32_C(0x4100D0E0):  // Cortex-A76AE
      case UINT32_C(0x4100D400):  // Neoverse V1
      case UINT32_C(0x4100D490):  // Neoverse N2
      case UINT32_C(0x4100D4F0):  // Neoverse V2
      case UINT32_C(0x4100D830):  // Neoverse V3AE
      case UINT32_C(0x4100D840):  // Neoverse V3
      case UINT32_C(0x4800D400):  // Cortex-A76 (HiSilicon)
      case UINT32_C(0x51008020):  // Kryo 385 Gold (Cortex-A75)
      case UINT32_C(0x51008030):  // Kryo 385 Silver (Cortex-A55)
      case UINT32_C(0x51008040):  // Kryo 485 Gold (Cortex-A76)
      case UINT32_C(0x51008050):  // Kryo 485 Silver (Cortex-A55)
      case UINT32_C(0x53000030):  // Exynos M4
      case UINT32_C(0x53000040):  // Exynos M5
        info.fp16 = true;
        break;
      default:
        break;
    }
  }

  info.sve2 = (hwcap2 & kFeature2Sve2) != 0 || has_feature(proc_features, "sve2");
  // cpuinfo enables BF16 when either BF16 or SVEBF16 is advertised.
  info.bf16 = (hwcap2 & (kFeature2Bf16 | kFeature2SveBf16)) != 0 ||
              has_feature(proc_features, "bf16") || has_feature(proc_features, "svebf16");
  info.i8mm = (hwcap2 & kFeature2I8mm) != 0 || has_feature(proc_features, "i8mm");
  info.sme = (hwcap2 & kFeature2Sme) != 0 || has_feature(proc_features, "sme");
  info.sme2 = (hwcap2 & kFeature2Sme2) != 0 || has_feature(proc_features, "sme2");

  // SVE vector length handling adapted from cpuinfo
  // src/arm/linux/aarch64-isa.c.
  const int sve_result = prctl(PR_SVE_GET_VL);
  if (sve_result >= 0) {
    info.sve_vl_bytes = static_cast<int>(sve_result) & PR_SVE_VL_LEN_MASK;
  }

  // cpuinfo reports SME/SME2 only when base SME is enabled and
  // PR_SME_GET_VL succeeds.
  int sme_length = 0;
  const int sme_result = prctl(PR_SME_GET_VL);
  if (sme_result >= 0) {
    sme_length = static_cast<int>(sme_result) & PR_SME_VL_LEN_MASK;
  }
  if (!info.sme || sme_length == 0) {
    info.sme = false;
    info.sme2 = false;
  }
#endif
  return info;
}

}  // namespace hwpersonal::platform::arm64
