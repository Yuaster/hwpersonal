/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Portions of this file are adapted from:
 * pytorch/cpuinfo commit 0d9e8c783663a96e299a6d9ee5ae5bb5ed96e07a
 *   src/arm/uarch.c
 *   src/arm/midr.h
 *   src/arm/linux/init.c (MIDR / CPU implementer/part/variant/revision)
 *
 * Copyright (c) 2019 Google LLC
 * Copyright (c) 2017-2018 Facebook Inc.
 * Copyright (C) 2012-2017 Georgia Institute of Technology
 * Copyright (C) 2010-2012 Marat Dukhan
 * See docs/licenses/cpuinfo-LICENSE.
 */

#include "platform/arm64/cpu_identity.hpp"

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>

namespace hwpersonal::platform::arm64 {
namespace {

constexpr uint32_t kMidrImplementerMask = UINT32_C(0xFF000000);
constexpr uint32_t kMidrVariantMask = UINT32_C(0x00F00000);
constexpr uint32_t kMidrPartMask = UINT32_C(0x0000FFF0);
constexpr uint32_t kMidrRevisionMask = UINT32_C(0x0000000F);

std::string vendor_name(uint32_t implementer) {
  switch (implementer) {
    case 0x41:
      return "arm";
    case 0x42:
      return "broadcom";
    case 0x43:
      return "cavium";
    case 0x44:
      return "dec";
    case 0x46:
      return "fujitsu";
    case 0x48:
      return "huawei";
    case 0x49:
      return "infineon";
    case 0x4d:
      return "motorola";
    case 0x4e:
      return "nvidia";
    case 0x50:
      return "apm";
    case 0x51:
      return "qualcomm";
    case 0x53:
      return "samsung";
    case 0x56:
      return "marvell";
    case 0x61:
      return "apple";
    case 0x66:
      return "faraday";
    case 0x69:
      return "intel";
    case 0x6d:
      return "microsoft";
    case 0x70:
      return "phytium";
    case 0xc0:
      return "ampere";
    default:
      return "unknown";
  }
}

// Adapted from cpuinfo src/arm/uarch.c; the AArch64 branch of
// cpuinfo_arm_decode_vendor_uarch().
void decode_vendor_uarch(uint32_t midr, std::string& vendor, std::string& uarch) {
  const uint32_t implementer = (midr & kMidrImplementerMask) >> 24;
  const uint32_t variant = (midr & kMidrVariantMask) >> 20;
  const uint32_t part = (midr & kMidrPartMask) >> 4;
  vendor = vendor_name(implementer);
  uarch = "unknown";

  switch (implementer) {
    case 'A':
      vendor = "arm";
      switch (part) {
        case 0xD01:
          uarch = "cortex_a32";
          break;
        case 0xD03:
          uarch = "cortex_a53";
          break;
        case 0xD04:
          uarch = "cortex_a35";
          break;
        case 0xD05:
          uarch = variant == 0 ? "cortex_a55r0" : "cortex_a55";
          break;
        case 0xD06:
          uarch = "cortex_a65";
          break;
        case 0xD07:
          uarch = "cortex_a57";
          break;
        case 0xD08:
          uarch = "cortex_a72";
          break;
        case 0xD09:
          uarch = "cortex_a73";
          break;
        case 0xD0A:
          uarch = "cortex_a75";
          break;
        case 0xD0B:
          uarch = "cortex_a76";
          break;
        case 0xD0C:
          uarch = "neoverse_n1";
          break;
        case 0xD0D:
          uarch = "cortex_a77";
          break;
        case 0xD0E:  // Cortex-A76AE
          uarch = "cortex_a76";
          break;
        case 0xD40:  // Neoverse V1
          uarch = "neoverse_v1";
          break;
        case 0xD41:  // Cortex-A78
        case 0xD4B:  // Cortex-A78C
          uarch = "cortex_a78";
          break;
        case 0xD44:  // Cortex-X1
          uarch = "cortex_x1";
          break;
        case 0xD46:  // Cortex-A510
          uarch = "cortex_a510";
          break;
        case 0xD47:  // Cortex-A710
          uarch = "cortex_a710";
          break;
        case 0xD48:  // Cortex-X2
          uarch = "cortex_x2";
          break;
        case 0xD49:  // Neoverse N2
          uarch = "neoverse_n2";
          break;
        case 0xD4A:  // Neoverse E1
          uarch = "neoverse_e1";
          break;
        case 0xD4D:  // Cortex-A715
          uarch = "cortex_a715";
          break;
        case 0xD4E:  // Cortex-X3
          uarch = "cortex_x3";
          break;
        case 0xD4F:  // Neoverse V2
          uarch = "neoverse_v2";
          break;
        case 0xD80:  // Cortex-A520
          uarch = "cortex_a520";
          break;
        case 0xD81:  // Cortex-A720
          uarch = "cortex_a720";
          break;
        case 0xD82:  // Cortex-X4
          uarch = "cortex_x4";
          break;
        case 0xD83:  // Neoverse V3AE
        case 0xD84:  // Neoverse V3
          uarch = "neoverse_v3";
          break;
        case 0xD85:  // Cortex-X925
          uarch = "cortex_x925";
          break;
        case 0xD87:  // Cortex-A725
          uarch = "cortex_a725";
          break;
        case 0xD8A:  // Lumex-C1-Nano
          uarch = "lumex_c1_nano";
          break;
        case 0xD8B:  // Lumex-C1-Pro
          uarch = "lumex_c1_pro";
          break;
        case 0xD8C:  // Lumex-C1-Ultra
          uarch = "lumex_c1_ultra";
          break;
        case 0xD8F:  // Cortex-A320
          uarch = "cortex_a320";
          break;
        case 0xD90:  // Lumex-C1-Premium
          uarch = "lumex_c1_premium";
          break;
        case 0xD96:  // Arm C2-Ultra
          uarch = "lumex_c2_ultra";
          break;
        default:
          break;
      }
      break;
    case 'B':
      vendor = "broadcom";
      switch (part) {
        case 0x00F:
          uarch = "brahma_b15";
          break;
        case 0x100:
          uarch = "brahma_b53";
          break;
        case 0x516:
          vendor = "cavium";
          uarch = "thunderx2";
          break;
        default:
          break;
      }
      break;
    case 'C':
      vendor = "cavium";
      switch (part) {
        case 0x0A0:  // ThunderX
        case 0x0A1:  // ThunderX 88XX
        case 0x0A2:  // ThunderX 81XX
        case 0x0A3:  // ThunderX 83XX
          uarch = "thunderx";
          break;
        case 0x0AF:  // ThunderX2 99XX
          uarch = "thunderx2";
          break;
        default:
          break;
      }
      break;
    case 'H':
      vendor = "huawei";
      switch (part) {
        case 0xD01:  // Kunpeng 920 series
          uarch = "taishan_v110";
          break;
        case 0xD40:  // Kirin 980 Big/Medium cores -> Cortex-A76
          vendor = "arm";
          uarch = "cortex_a76";
          break;
        default:
          break;
      }
      break;
    case 'N':
      vendor = "nvidia";
      switch (part) {
        case 0x000:
          uarch = "denver";
          break;
        case 0x003:
          uarch = "denver2";
          break;
        case 0x004:
          uarch = "carmel";
          break;
        default:
          break;
      }
      break;
    case 'P':
      vendor = "apm";
      if (part == 0x000) {
        uarch = "xgene";
      }
      break;
    case 'Q':
      vendor = "qualcomm";
      switch (part) {
        case 0x201:  // Kryo Silver
        case 0x205:  // Kryo Gold
        case 0x211:  // Kryo Silver
          uarch = "kryo";
          break;
        case 0x800:  // Kryo 260/280 Gold -> Cortex-A73
          vendor = "arm";
          uarch = "cortex_a73";
          break;
        case 0x801:  // Kryo 260/280 Silver -> Cortex-A53
          vendor = "arm";
          uarch = "cortex_a53";
          break;
        case 0x802:  // Kryo 385 Gold -> Cortex-A75
          vendor = "arm";
          uarch = "cortex_a75";
          break;
        case 0x803:  // Kryo 385 Silver -> Cortex-A55r0
          vendor = "arm";
          uarch = "cortex_a55r0";
          break;
        case 0x804:  // Kryo 485 Gold -> Cortex-A76
          vendor = "arm";
          uarch = "cortex_a76";
          break;
        case 0x805:  // Kryo 485 Silver -> Cortex-A55
          vendor = "arm";
          uarch = "cortex_a55";
          break;
        case 0x001:
          uarch = "oryon";
          break;
        case 0x002:
          uarch = "oryon_v3";
          break;
        case 0x003:
          uarch = "oryon_v4";
          break;
        case 0xC00:
          uarch = "falkor";
          break;
        case 0xC01:
          uarch = "saphira";
          break;
        default:
          break;
      }
      break;
    case 'S': {
      vendor = "samsung";
      switch (midr & (kMidrVariantMask | kMidrPartMask)) {
        case 0x00100010:
          uarch = "exynos_m1";
          break;
        case 0x00400010:
          uarch = "exynos_m2";
          break;
        case 0x00100020:
          uarch = "exynos_m3";
          break;
        case 0x00100030:
          uarch = "exynos_m4";
          break;
        case 0x00100040:
          uarch = "exynos_m5";
          break;
        default:
          break;
      }
      break;
    }
    case 'a':
      vendor = "apple";
      switch (part) {
        case 0x022:
        case 0x024:
        case 0x028:
          uarch = "icestorm";
          break;
        case 0x023:
        case 0x025:
        case 0x029:
          uarch = "firestorm";
          break;
        case 0x032:
        case 0x034:
        case 0x038:
          uarch = "blizzard";
          break;
        case 0x033:
        case 0x035:
        case 0x039:
          uarch = "avalanche";
          break;
        case 0x042:
        case 0x044:
        case 0x048:
          uarch = "coll_sawtooth";
          break;
        case 0x043:
        case 0x045:
        case 0x049:
          uarch = "coll_everest";
          break;
        case 0x052:
          uarch = "donan_sawtooth";
          break;
        case 0x053:
          uarch = "donan_everest";
          break;
        default:
          break;
      }
      break;
    default:
      break;
  }
}

uint32_t parse_hex(const std::string& text) {
  char* end = nullptr;
  const unsigned long value = std::strtoul(text.c_str(), &end, 0);
  return end == text.c_str() ? 0 : static_cast<uint32_t>(value);
}

std::string trim(const std::string& text) {
  const size_t first = text.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) {
    return {};
  }
  const size_t last = text.find_last_not_of(" \t\r\n");
  return text.substr(first, last - first + 1);
}

#if defined(__aarch64__)
bool read_midr_from_proc(int cpu, uint32_t& midr) {
  std::ifstream in("/proc/cpuinfo");
  if (!in) {
    return false;
  }
  std::ostringstream buffer;
  buffer << in.rdbuf();
  return parse_cpuinfo_midr(buffer.str(), cpu, midr);
}
#endif

}  // namespace

ArmCpuIdentity decode_midr(uint32_t midr) {
  ArmCpuIdentity identity;
  if (midr == 0) {
    return identity;
  }
  identity.supported = true;
  identity.midr = midr;
  identity.implementer = static_cast<int>((midr & kMidrImplementerMask) >> 24);
  identity.variant = static_cast<int>((midr & kMidrVariantMask) >> 20);
  identity.part = static_cast<int>((midr & kMidrPartMask) >> 4);
  identity.revision = static_cast<int>(midr & kMidrRevisionMask);
  decode_vendor_uarch(midr, identity.vendor, identity.microarchitecture);
  return identity;
}

bool parse_cpuinfo_midr(const std::string& cpuinfo, int cpu, uint32_t& midr) {
  if (cpu < 0) {
    return false;
  }
  std::istringstream in(cpuinfo);
  std::string line;
  int current_cpu = -1;
  bool have_current = false;
  uint32_t implementer = 0;
  uint32_t variant = 0;
  uint32_t part = 0;
  uint32_t revision = 0;
  bool have_implementer = false;
  bool have_part = false;
  int architecture = -1;
  bool have_architecture = false;

  auto reset = [&]() {
    current_cpu = -1;
    have_current = false;
    implementer = 0;
    variant = 0;
    part = 0;
    revision = 0;
    have_implementer = false;
    have_part = false;
    architecture = -1;
    have_architecture = false;
  };
  auto finish = [&]() -> bool {
    if (have_current && current_cpu == cpu && have_implementer && have_part &&
        (!have_architecture || architecture == 8)) {
      // AArch64 MIDR_EL1.Architecture occupies bits [19:16] and is 0xF for
      // ARMv8; /proc/cpuinfo reports it separately as "CPU architecture: 8".
      midr = (implementer << 24) | (variant << 20) | (UINT32_C(0xF) << 16) |
             (part << 4) | (revision & 0xfU);
      return true;
    }
    reset();
    return false;
  };

  while (std::getline(in, line)) {
    if (trim(line).empty()) {
      if (finish()) {
        return true;
      }
      continue;
    }
    const auto colon = line.find(':');
    if (colon == std::string::npos) {
      continue;
    }
    const std::string key = trim(line.substr(0, colon));
    const std::string value = trim(line.substr(colon + 1));
    if (key == "processor") {
      if (finish()) {
        return true;
      }
      char* end = nullptr;
      const unsigned long parsed = std::strtoul(value.c_str(), &end, 10);
      if (end != value.c_str() && end != nullptr && *end == '\0') {
        current_cpu = static_cast<int>(parsed);
        have_current = true;
      }
      continue;
    }
    if (!have_current) {
      continue;
    }
    if (key == "CPU implementer") {
      implementer = parse_hex(value);
      have_implementer = true;
    } else if (key == "CPU architecture") {
      char* end = nullptr;
      const unsigned long parsed = std::strtoul(value.c_str(), &end, 10);
      have_architecture = true;
      architecture = (end != value.c_str() && end != nullptr && *end == '\0')
                         ? static_cast<int>(parsed)
                         : -1;
    } else if (key == "CPU variant") {
      variant = parse_hex(value);
    } else if (key == "CPU part") {
      part = parse_hex(value);
      have_part = true;
    } else if (key == "CPU revision") {
      revision = parse_hex(value);
    }
  }
  return finish();
}

ArmCpuIdentity read_cpu_identity(int cpu) {
  ArmCpuIdentity identity;
#if defined(__aarch64__)
  uint32_t midr = 0;
  std::string source;

  const std::string sysfs_path =
      "/sys/devices/system/cpu/cpu" + std::to_string(cpu) +
      "/regs/identification/midr_el1";
  std::ifstream sysfs(sysfs_path);
  std::string text;
  if (sysfs >> text) {
    midr = parse_hex(text);
    if (midr != 0) {
      source = "sysfs:" + sysfs_path;
    }
  }
  if (midr == 0 && read_midr_from_proc(cpu, midr)) {
    source = "procfs:/proc/cpuinfo";
  }

  if (midr != 0) {
    identity = decode_midr(midr);
    identity.source = std::move(source);
  } else {
    identity.supported = true;
    identity.source = "platform:aarch64";
  }
#else
  (void)cpu;
#endif
  return identity;
}

}  // namespace hwpersonal::platform::arm64
