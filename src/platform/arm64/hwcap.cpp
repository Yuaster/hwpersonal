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
 * AArch64 HWCAP/HWCAP2 feature table and /proc/self/auxv fallback adapted
 * from google/cpu_features 0.11.0:
 *   include/internal/hwcaps.h
 *   include/cpuinfo_aarch64.h
 *   src/impl_aarch64__base_implementation.inl
 *   src/hwcaps_linux_or_android.c
 * Copyright 2017 Google LLC (Apache-2.0; see docs/licenses/).
 */

#include "hwpersonal/platform/arm64/hwcap.hpp"

#if defined(__aarch64__)
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <elf.h>
#include <fstream>
#include <sstream>
#include <string>
#include <sys/auxv.h>
#include <sys/prctl.h>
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

struct HwcapFeature {
  const char* name;
  int set;  // 1 = AT_HWCAP, 2 = AT_HWCAP2
  int bit;
  const char* proc_alias;
};

// HWCAP/HWCAP2 bits copied from google/cpu_features
// include/internal/hwcaps.h, with cpuinfo-compatible aliases for the
// architecture flags used by this project.
constexpr HwcapFeature kHwcapFeatures[] = {
    {"fp", 1, 0, nullptr},
    {"asimd", 1, 1, nullptr},
    {"evtstrm", 1, 2, nullptr},
    {"aes", 1, 3, nullptr},
    {"pmull", 1, 4, nullptr},
    {"sha1", 1, 5, nullptr},
    {"sha2", 1, 6, nullptr},
    {"crc32", 1, 7, nullptr},
    {"atomics", 1, 8, nullptr},
    {"fphp", 1, 9, nullptr},
    {"asimdhp", 1, 10, nullptr},
    {"cpuid", 1, 11, nullptr},
    {"rdm", 1, 12, "asimdrdm"},
    {"jscvt", 1, 13, nullptr},
    {"fcma", 1, 14, nullptr},
    {"lrcpc", 1, 15, nullptr},
    {"dcpop", 1, 16, nullptr},
    {"sha3", 1, 17, nullptr},
    {"sm3", 1, 18, nullptr},
    {"sm4", 1, 19, nullptr},
    {"asimddp", 1, 20, "dotprod"},
    {"sha512", 1, 21, nullptr},
    {"sve", 1, 22, nullptr},
    {"fhm", 1, 23, "asimdfhm"},
    {"dit", 1, 24, nullptr},
    {"uscat", 1, 25, nullptr},
    {"ilrcpc", 1, 26, nullptr},
    {"flagm", 1, 27, nullptr},
    {"ssbs", 1, 28, nullptr},
    {"sb", 1, 29, nullptr},
    {"paca", 1, 30, nullptr},
    {"pacg", 1, 31, nullptr},
    {"f8mm", 1, 35, nullptr},
    {"sme_mop4", 1, 47, nullptr},
    {"dcpodp", 2, 0, nullptr},
    {"sve2", 2, 1, nullptr},
    {"sveaes", 2, 2, nullptr},
    {"svepmull", 2, 3, nullptr},
    {"svebitperm", 2, 4, nullptr},
    {"svesha3", 2, 5, nullptr},
    {"svesm4", 2, 6, nullptr},
    {"flagm2", 2, 7, nullptr},
    {"frint", 2, 8, nullptr},
    {"svei8mm", 2, 9, nullptr},
    {"svef32mm", 2, 10, nullptr},
    {"svef64mm", 2, 11, nullptr},
    {"svebf16", 2, 12, nullptr},
    {"i8mm", 2, 13, nullptr},
    {"bf16", 2, 14, "svebf16"},
    {"dgh", 2, 15, nullptr},
    {"rng", 2, 16, nullptr},
    {"bti", 2, 17, nullptr},
    {"mte", 2, 18, nullptr},
    {"ecv", 2, 19, nullptr},
    {"afp", 2, 20, nullptr},
    {"rpres", 2, 21, nullptr},
    {"mte3", 2, 22, nullptr},
    {"sme", 2, 23, nullptr},
    {"smei16i64", 2, 24, nullptr},
    {"smef64f64", 2, 25, nullptr},
    {"smei8i32", 2, 26, nullptr},
    {"smef16f32", 2, 27, nullptr},
    {"smeb16f32", 2, 28, nullptr},
    {"smef32f32", 2, 29, nullptr},
    {"smefa64", 2, 30, nullptr},
    {"wfxt", 2, 31, nullptr},
    {"ebf16", 2, 32, nullptr},
    {"sveebf16", 2, 33, nullptr},
    {"cssc", 2, 34, nullptr},
    {"rprfm", 2, 35, nullptr},
    {"sve2p1", 2, 36, nullptr},
    {"sme2", 2, 37, nullptr},
    {"sme2p1", 2, 38, nullptr},
    {"smei16i32", 2, 39, nullptr},
    {"smebi32i32", 2, 40, nullptr},
    {"smeb16b16", 2, 41, nullptr},
    {"smef16f16", 2, 42, nullptr},
    {"mops", 2, 43, nullptr},
    {"hbc", 2, 44, nullptr},
    {"sveb16b16", 2, 45, nullptr},
    {"lrcpc3", 2, 46, nullptr},
    {"lse128", 2, 47, nullptr},
    {"fpmr", 2, 48, nullptr},
    {"lut", 2, 49, nullptr},
    {"faminmax", 2, 50, nullptr},
    {"f8cvt", 2, 51, nullptr},
    {"f8fma", 2, 52, nullptr},
    {"f8dp4", 2, 53, nullptr},
    {"f8dp2", 2, 54, nullptr},
    {"f8e4m3", 2, 55, nullptr},
    {"f8e5m2", 2, 56, nullptr},
    {"smelutv2", 2, 57, nullptr},
    {"smef8f16", 2, 58, nullptr},
    {"smef8f32", 2, 59, nullptr},
    {"smesf8fma", 2, 60, nullptr},
    {"smesf8dp4", 2, 61, nullptr},
    {"smesf8dp2", 2, 62, nullptr},
    {"poe", 2, 63, nullptr},
};

#if defined(__aarch64__)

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
  return name != nullptr &&
         std::find(features.begin(), features.end(), name) != features.end();
}

// Read the MIDR used by cpuinfo's fp16arith/RDM fallback heuristic.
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
  // Initialize every feature to false so non-AArch64 builds still expose a
  // deterministic unsupported fact set through isa_arm.
  for (const auto& feature : kHwcapFeatures) {
    info.flags[feature.name] = false;
  }
  info.flags["fp16"] = false;

#if defined(__aarch64__)
  uint64_t hwcap = 0;
  uint64_t hwcap2 = 0;
  info.supported = read_hwcap(hwcap, hwcap2);

  const std::vector<std::string> proc_features = read_proc_features();

  for (const auto& feature : kHwcapFeatures) {
    const uint64_t mask = UINT64_C(1) << feature.bit;
    bool enabled = false;
    if (feature.set == 1) {
      enabled = (hwcap & mask) != 0;
    } else {
      enabled = (hwcap2 & mask) != 0;
    }
    if (!enabled) {
      enabled = has_feature(proc_features, feature.name) ||
                has_feature(proc_features, feature.proc_alias);
    }
    info.flags[feature.name] = enabled;
  }

  // Adapted from cpuinfo src/arm/linux/aarch64-isa.c.
  const uint32_t midr = read_midr();
  bool fp16 = info.flags["fphp"] && info.flags["asimdhp"];
  bool rdm = info.flags["rdm"];
  if (midr != 0) {
    // cpuinfo whitelist of cores known to support FP16 arithmetic and RDM
    // even when old kernels omit one/both HWCAP bits.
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
        fp16 = true;
        rdm = true;
        break;
      default:
        break;
    }
  }
  info.flags["fp16"] = fp16;
  info.flags["rdm"] = rdm;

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
  if (!info.flags["sme"] || sme_length == 0) {
    info.flags["sme"] = false;
    info.flags["sme2"] = false;
  } else {
    info.sme_vl_bytes = sme_length;
  }
#endif
  return info;
}

}  // namespace hwpersonal::platform::arm64
