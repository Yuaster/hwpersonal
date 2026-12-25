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

#include "hwpersonal/platform/arm64/cpu_identity.hpp"

#if defined(__aarch64__)
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#endif

namespace hwpersonal::platform::arm64 {
namespace {

#if defined(__aarch64__)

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
      return "hisilicon";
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

// Selected ARM64 part IDs adapted from cpuinfo src/arm/uarch.c.
std::string arm_part_uarch(uint32_t part, uint32_t variant) {
  switch (part) {
    case 0xD01:
      return "cortex_a32";
    case 0xD03:
      return "cortex_a53";
    case 0xD04:
      return "cortex_a35";
    case 0xD05:
      return variant == 0 ? "cortex_a55r0" : "cortex_a55";
    case 0xD06:
      return "cortex_a65";
    case 0xD07:
      return "cortex_a57";
    case 0xD08:
      return "cortex_a72";
    case 0xD09:
      return "cortex_a73";
    case 0xD0A:
      return "cortex_a75";
    case 0xD0B:
      return "cortex_a76";
    case 0xD0C:
      return "neoverse_n1";
    case 0xD0D:
      return "cortex_a77";
    case 0xD0E:
      return "cortex_a76";
    case 0xD40:
      return "neoverse_v1";
    case 0xD41:
    case 0xD4B:
      return "cortex_a78";
    case 0xD44:
      return "cortex_x1";
    case 0xD46:
      return "cortex_a510";
    case 0xD47:
      return "cortex_a710";
    case 0xD48:
      return "cortex_x2";
    case 0xD49:
      return "neoverse_n2";
    case 0xD4A:
      return "neoverse_e1";
    case 0xD4D:
      return "cortex_a715";
    case 0xD4E:
      return "cortex_x3";
    case 0xD4F:
      return "neoverse_v2";
    default:
      return "unknown";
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

bool read_midr_from_proc(uint32_t& midr) {
  std::ifstream in("/proc/cpuinfo");
  if (!in) {
    return false;
  }
  std::string line;
  uint32_t implementer = 0;
  uint32_t variant = 0;
  uint32_t part = 0;
  uint32_t revision = 0;
  bool have_implementer = false;
  bool have_part = false;
  while (std::getline(in, line)) {
    const auto colon = line.find(':');
    if (colon == std::string::npos) {
      continue;
    }
    const std::string key = trim(line.substr(0, colon));
    const std::string value = trim(line.substr(colon + 1));
    if (key == "CPU implementer") {
      implementer = parse_hex(value);
      have_implementer = true;
    } else if (key == "CPU variant") {
      variant = parse_hex(value);
    } else if (key == "CPU part") {
      part = parse_hex(value);
      have_part = true;
    } else if (key == "CPU revision") {
      revision = parse_hex(value);
    }
    if (have_implementer && have_part) {
      midr = (implementer << 24) | (variant << 20) | (part << 4) | (revision & 0xfU);
      return true;
    }
  }
  return false;
}

#endif

}  // namespace

ArmCpuIdentity read_cpu_identity(int cpu) {
  (void)cpu;
  ArmCpuIdentity identity;
#if defined(__aarch64__)
  identity.supported = true;
  uint32_t midr = 0;
  bool have_midr = false;

  const std::string sysfs_path =
      "/sys/devices/system/cpu/cpu" + std::to_string(cpu) +
      "/regs/identification/midr_el1";
  std::ifstream sysfs(sysfs_path);
  std::string text;
  if (sysfs >> text) {
    midr = parse_hex(text);
    have_midr = midr != 0;
    identity.source = "sysfs:" + sysfs_path;
  }
  if (!have_midr && cpu == 0) {
    if (read_midr_from_proc(midr)) {
      have_midr = true;
      identity.source = "procfs:/proc/cpuinfo";
    }
  }

  if (have_midr) {
    identity.midr = midr;
    identity.implementer = static_cast<int>((midr & kMidrImplementerMask) >> 24);
    identity.variant = static_cast<int>((midr & kMidrVariantMask) >> 20);
    identity.part = static_cast<int>((midr & kMidrPartMask) >> 4);
    identity.revision = static_cast<int>(midr & kMidrRevisionMask);
    identity.vendor = vendor_name(static_cast<uint32_t>(identity.implementer));
    if (identity.implementer == 0x41) {
      identity.microarchitecture =
          arm_part_uarch(static_cast<uint32_t>(identity.part),
                         static_cast<uint32_t>(identity.variant));
    }
  }
#endif
  return identity;
}

}  // namespace hwpersonal::platform::arm64
