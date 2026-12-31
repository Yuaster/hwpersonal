/*
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Cache fallback adapted from hwloc 2.16.0 hwloc/topology-x86.c:
 *   setup__amd_cache_legacy(), read_amd_caches_legacy(),
 *   read_amd_caches_topoext(), read_intel_caches().
 *
 * Copyright © 2009 CNRS
 * Copyright © 2009-2026 Inria.  All rights reserved.
 * Copyright © 2009-2013, 2015, 2020 Université Bordeaux
 * Copyright © 2009-2018 Cisco Systems, Inc.  All rights reserved.
 * Copyright © 2015 Intel, Inc.  All rights reserved.
 * Copyright © 2010 IBM
 * See docs/licenses/hwloc-COPYING.
 */

#include "hwpersonal/platform/x86/cpuid_cache.hpp"

#include <cstdint>
#include <cstring>
#include <string>

#include "hwpersonal/platform/x86/cpuid_portable.hpp"

namespace hwpersonal::platform::x86 {
namespace {

#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)

struct Leaf {
  uint32_t eax, ebx, ecx, edx;
};

Leaf cpuid_leaf(uint32_t leaf_id, uint32_t subleaf) {
  Leaf leaf{};
  detail::cpuid_count(leaf_id, subleaf, leaf.eax, leaf.ebx, leaf.ecx, leaf.edx);
  return leaf;
}

std::string read_vendor() {
  const Leaf leaf = cpuid_leaf(0, 0);
  char vendor[13] = {};
  std::memcpy(vendor, &leaf.ebx, 4);
  std::memcpy(vendor + 4, &leaf.edx, 4);
  std::memcpy(vendor + 8, &leaf.ecx, 4);
  return vendor;
}

std::string cache_type_name(uint32_t code) {
  switch (code) {
    case 1:
      return "Data";
    case 2:
      return "Instruction";
    default:
      return "Unified";
  }
}

// Adapted from hwloc setup__amd_cache_legacy().
void add_amd_legacy_cache(std::vector<CpuidCacheInfo>& caches,
                          int level,
                          const std::string& type,
                          int shared_threads,
                          uint32_t cpuid_value) {
  long long size = 0;
  if (level == 1) {
    size = static_cast<long long>((cpuid_value >> 24) & 0xffU) << 10;
  } else if (level == 2) {
    size = static_cast<long long>((cpuid_value >> 16) & 0xffffU) << 10;
  } else if (level == 3) {
    size = static_cast<long long>((cpuid_value >> 18) & 0x3fffU) << 19;
  }
  if (size == 0) {
    return;
  }

  CpuidCacheInfo cache;
  cache.level = level;
  cache.type = type;
  cache.line_bytes = static_cast<long long>(cpuid_value & 0xffU);
  cache.ways = -1;
  cache.sets = -1;
  cache.size_bytes = size;
  cache.shared_threads = shared_threads;
  cache.source = "cpuid:amd-legacy";

  if (level == 1) {
    cache.ways = static_cast<long long>((cpuid_value >> 16) & 0xffU);
    if (cache.ways == 0xff) {
      cache.ways = -1;
    }
  } else {
    static const int ways_tab[] = {0, 1, 2, 0, 4, 0, 8, 0, 16, 0, 32, 48, 64, 96, 128, -1};
    const unsigned ways = (cpuid_value >> 12) & 0xfU;
    cache.ways = ways_tab[ways];
  }
  caches.push_back(std::move(cache));
}

// Adapted from hwloc read_amd_caches_legacy().
void read_amd_caches_legacy(std::vector<CpuidCacheInfo>& caches) {
  const Leaf leaf_80000005 = cpuid_leaf(0x80000005, 0);
  add_amd_legacy_cache(caches, 1, "Data", 1, leaf_80000005.ecx);
  add_amd_legacy_cache(caches, 1, "Instruction", 1, leaf_80000005.edx);

  const Leaf leaf_80000006 = cpuid_leaf(0x80000006, 0);
  if (leaf_80000006.ecx & 0xf000U) {
    add_amd_legacy_cache(caches, 2, "Unified", 1, leaf_80000006.ecx);
  }
  if (leaf_80000006.edx & 0xf000U) {
    add_amd_legacy_cache(caches, 3, "Unified", 1, leaf_80000006.edx);
  }
}

void add_deterministic_cache(std::vector<CpuidCacheInfo>& caches,
                             uint32_t eax,
                             uint32_t ebx,
                             uint32_t ecx,
                             uint32_t edx,
                             const std::string& source) {
  const uint32_t type = eax & 0x1fU;
  const long long linesize = static_cast<long long>(ebx & 0xfffU) + 1;
  const long long linepart = static_cast<long long>((ebx >> 12) & 0x3ffU) + 1;
  const long long raw_ways = static_cast<long long>((ebx >> 22) & 0x3ffU) + 1;
  const long long sets = static_cast<long long>(ecx) + 1;

  CpuidCacheInfo cache;
  cache.level = static_cast<int>((eax >> 5) & 0x7U);
  cache.type = cache_type_name(type);
  cache.shared_threads = static_cast<int>(((eax >> 14) & 0xfffU) + 1);
  cache.line_bytes = linesize;
  cache.sets = sets;
  // Fully associative caches use bit 9 of CPUID.04H.EAX.
  cache.ways = (eax & (1U << 9)) != 0 ? -1 : raw_ways;
  cache.size_bytes = linesize * linepart * raw_ways * sets;
  cache.inclusive = (edx & 0x2U) != 0;
  cache.source = source;
  caches.push_back(std::move(cache));
}

// Adapted from hwloc read_amd_caches_topoext().
void read_amd_caches_topoext(std::vector<CpuidCacheInfo>& caches) {
  for (uint32_t index = 0; index < 16; ++index) {
    const Leaf leaf = cpuid_leaf(0x8000001d, index);
    if ((leaf.eax & 0x1fU) == 0) {
      break;
    }
    add_deterministic_cache(caches, leaf.eax, leaf.ebx, leaf.ecx, leaf.edx,
                            "cpuid:0x8000001d");
  }
}

// Adapted from hwloc read_intel_caches().
void read_intel_caches(std::vector<CpuidCacheInfo>& caches, bool is_knl) {
  for (uint32_t index = 0; index < 16; ++index) {
    const Leaf leaf = cpuid_leaf(0x04, index);
    if ((leaf.eax & 0x1fU) == 0) {
      break;
    }
    const int level = static_cast<int>((leaf.eax >> 5) & 0x7U);
    // hwloc ignores KNL's L3, which reports size=0 and a full-machine
    // cpuset.
    if (is_knl && level == 3) {
      break;
    }
    add_deterministic_cache(caches, leaf.eax, leaf.ebx, leaf.ecx, leaf.edx,
                            "cpuid:0x04");
  }
}

#endif

}  // namespace

std::vector<CpuidCacheInfo> read_cpuid_caches() {
  std::vector<CpuidCacheInfo> caches;
#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
  const Leaf leaf_0 = cpuid_leaf(0, 0);
  const uint32_t highest_cpuid = leaf_0.eax;
  const std::string vendor = read_vendor();

  const Leaf leaf_80000000 = cpuid_leaf(0x80000000, 0);
  const uint32_t highest_ext_cpuid = leaf_80000000.eax;
  const Leaf leaf_80000001 = highest_ext_cpuid >= 0x80000001
                                 ? cpuid_leaf(0x80000001, 0)
                                 : Leaf{0, 0, 0, 0};

  const bool on_amd = vendor == "AuthenticAMD" || vendor == "HygonGenuine";
  const bool on_intel_like = !on_amd;
  const bool has_topoext = (leaf_80000001.ecx & (1U << 22)) != 0;

  // hwloc look_proc(): identify Knights Landing/Landing-like Xeon Phi where
  // CPUID leaf 4 reports an unusable L3 cache.
  bool is_knl = false;
  if (vendor == "GenuineIntel" && highest_cpuid >= 1) {
    const Leaf leaf_1 = cpuid_leaf(1, 0);
    const uint32_t family = ((leaf_1.eax >> 8) & 0xfU) + ((leaf_1.eax >> 20) & 0xffU);
    const uint32_t base_family = (leaf_1.eax >> 8) & 0xfU;
    const uint32_t effective_family = base_family == 0xfU ? family : base_family;
    const uint32_t model = ((leaf_1.eax >> 16) & 0xfU) << 4 | ((leaf_1.eax >> 4) & 0xfU);
    is_knl = effective_family == 0x6 && (model == 0x57 || model == 0x85);
  }

  // Same vendor routing as hwloc look_proc()/cache selection:
  // - AMD/Hygon with topoext: CPUID 0x8000001D
  // - AMD/Hygon without topoext: legacy 0x80000005/0x80000006
  // - Intel/Zhaoxin: CPUID leaf 4
  if (on_amd && has_topoext) {
    read_amd_caches_topoext(caches);
  } else if (on_amd && highest_ext_cpuid >= 0x80000006) {
    read_amd_caches_legacy(caches);
  }
  if (on_intel_like && highest_cpuid >= 0x04) {
    read_intel_caches(caches, is_knl);
  }
#endif
  return caches;
}

}  // namespace hwpersonal::platform::x86
