/*
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Topology fallback adapted from hwloc 2.16.0 hwloc/topology-x86.c:
 *   read_extended_topo(), read_amd_cores_legacy(),
 *   read_amd_cores_topoext(), look_proc() hierarchy selection and
 *   look_procs() per-CPU binding/restore pattern.
 *
 * Copyright © 2009 CNRS
 * Copyright © 2009-2026 Inria.  All rights reserved.
 * Copyright © 2009-2013, 2015, 2020 Université Bordeaux
 * Copyright © 2009-2018 Cisco Systems, Inc.  All rights reserved.
 * Copyright © 2015 Intel, Inc.  All rights reserved.
 * Copyright © 2010 IBM
 * See docs/licenses/hwloc-COPYING.
 */

#include "hwpersonal/platform/x86/cpuid_topology.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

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

// Same Intel 0x0B/0x1F, AMD 0x80000026 and AMD 0x8000001E hierarchy
// selection as hwloc look_proc().
bool read_extended_topo(uint32_t leaf, CpuidTopologyEntry& out) {
  uint32_t apic_packageshift = 0;
  uint32_t levels = 0;

  for (uint32_t level = 0; level < 32; ++level) {
    const Leaf l = cpuid_leaf(leaf, level);
    // Intel stops on invalid domain; AMD stops when no thread is present at
    // this level. hwloc accepts either condition.
    if (!(l.ebx & 0xffffU) || !(l.ecx & 0xff00U)) {
      break;
    }
    apic_packageshift = l.eax & 0x1fU;
    levels = level + 1;
  }
  if (levels == 0) {
    return false;
  }

  uint32_t apic_shift = 0;
  uint32_t apic_id = 0;
  for (uint32_t level = 0; level < levels; ++level) {
    const Leaf l = cpuid_leaf(leaf, level);
    if (!(l.ebx & 0xffffU) || !(l.ecx & 0xff00U)) {
      break;
    }
    const uint32_t next_shift = l.eax & 0x1fU;
    const uint32_t type = (l.ecx & 0xff00U) >> 8;
    apic_id = l.edx;
    uint32_t id = 0;
    if (apic_packageshift > apic_shift) {
      const uint32_t width = apic_packageshift - apic_shift;
      id = width >= 32 ? 0 : ((apic_id >> apic_shift) & ((UINT32_C(1) << width) - 1));
    }

    switch (type) {
      case 1:  // thread (SMT) level
        break;
      case 2:  // core level
        out.core = static_cast<int>(id);
        break;
      case 3:
        // Intel module/tile; AMD 0x80000026 complex.
        out.cluster = static_cast<int>(id);
        break;
      case 4:
        // Intel tile; AMD 0x80000026 die.
        if (leaf == 0x80000026U) {
          out.die = static_cast<int>(id);
        } else {
          out.cluster = static_cast<int>(id);
        }
        break;
      case 5:
        if (leaf != 0x80000026U) {
          out.die = static_cast<int>(id);
        }
        break;
      default:
        break;
    }
    apic_shift = next_shift;
  }

  out.package = static_cast<int>(apic_id >> apic_shift);
  return true;
}

// Adapted from hwloc read_amd_cores_legacy().
void read_amd_cores_legacy(const Leaf& leaf_1, CpuidTopologyEntry& out) {
  const Leaf leaf_80000008 = cpuid_leaf(0x80000008, 0);
  const uint32_t coreidsize = (leaf_80000008.ecx >> 12) & 0xfU;
  uint32_t max_nbcores = 0;
  if (coreidsize == 0) {
    max_nbcores = (leaf_80000008.ecx & 0xffU) + 1;
  } else {
    max_nbcores = UINT32_C(1) << coreidsize;
  }
  if (max_nbcores == 0) {
    max_nbcores = 1;
  }
  const uint32_t apicid = (leaf_1.ebx >> 24) & 0xffU;
  out.package = static_cast<int>(apicid / max_nbcores);
  out.core = static_cast<int>(apicid % max_nbcores);
}

// Adapted from hwloc read_amd_cores_topoext() for family >= 0x17.
void read_amd_cores_topoext(const Leaf& leaf_1, CpuidTopologyEntry& out) {
  const Leaf topo = cpuid_leaf(0x8000001e, 0);
  // Package id stays from the legacy leaf; topoext ecx[7:0] is the NUMA
  // node id (hwloc stores it as NODE rather than PKG).
  read_amd_cores_legacy(leaf_1, out);

  uint32_t family = (leaf_1.eax >> 8) & 0xfU;
  if (family == 0xfU) {
    family += (leaf_1.eax >> 20) & 0xffU;
  }
  if (family <= 0x16U) {
    // Families 0x15/0x16: ebx[7:0] is the compute-unit id; core id comes
    // from the legacy 0x80000008 fallback above (hwloc read_amd_cores_topoext).
    out.cluster = static_cast<int>(topo.ebx & 0xffU);
  } else {
    // Family >= 0x17: ebx[7:0] is the core id.
    out.core = static_cast<int>(topo.ebx & 0xffU);
  }
}

// Intel/Zhaoxin CPUID.04H.0 reports the maximum number of cores sharing the
// package; hwloc uses it for the legacy fallback when extended topology is
// unavailable.
void read_intel_cores_legacy(const Leaf& leaf_1, CpuidTopologyEntry& out) {
  const uint32_t apicid = (leaf_1.ebx >> 24) & 0xffU;
  const uint32_t ebx_16_23 = (leaf_1.ebx >> 16) & 0xffU;

  uint32_t legacy_max_log_proc = 1;
  if ((leaf_1.edx & (UINT32_C(1) << 28)) != 0 && ebx_16_23 != 0) {
    while (legacy_max_log_proc < ebx_16_23) {
      legacy_max_log_proc <<= 1;
    }
  }

  out.package = static_cast<int>(apicid / legacy_max_log_proc);
  const uint32_t log_proc_id = apicid % legacy_max_log_proc;

  const Leaf leaf_4 = cpuid_leaf(0x04, 0);
  if ((leaf_4.eax & 0x1fU) != 0) {
    const uint32_t max_nbcores = ((leaf_4.eax >> 26) & 0x3fU) + 1;
    if (max_nbcores != 0 && legacy_max_log_proc >= max_nbcores) {
      const uint32_t max_nbthreads = legacy_max_log_proc / max_nbcores;
      if (max_nbthreads != 0) {
        out.core = static_cast<int>(log_proc_id / max_nbthreads);
      }
    }
  }
  if (out.core < 0) {
    out.core = static_cast<int>(log_proc_id);
  }
}

bool read_current_cpu_topology(CpuidTopologyEntry& out) {
  const Leaf leaf_0 = cpuid_leaf(0, 0);
  const Leaf leaf_1 = cpuid_leaf(1, 0);
  const Leaf leaf_80000000 = cpuid_leaf(0x80000000, 0);
  const Leaf leaf_80000001 = leaf_80000000.eax >= 0x80000001
                                 ? cpuid_leaf(0x80000001, 0)
                                 : Leaf{0, 0, 0, 0};
  const std::string vendor = read_vendor();
  const bool on_amd = vendor == "AuthenticAMD" || vendor == "HygonGenuine";
  const bool has_topoext = (leaf_80000001.ecx & (1U << 22)) != 0;
  const bool has_x2apic = (leaf_1.ecx & (1U << 21)) != 0;

  bool got_extended = false;
  if (on_amd && leaf_80000000.eax >= 0x80000026U) {
    got_extended = read_extended_topo(0x80000026U, out);
    const Leaf leaf_8000002a = cpuid_leaf(0x80000026U, 0);
    if (got_extended && (leaf_8000002a.eax & (UINT32_C(1) << 31)) != 0) {
      // AMD 0x80000026 AsymmetricCores/heterogeneous marker is consumed by
      // the core_type collector through cpu_capacity/frequency fallback.
    }
  } else if (leaf_0.eax >= 0x1fU) {
    got_extended = read_extended_topo(0x1fU, out);
  } else if (leaf_0.eax >= 0x0bU && has_x2apic) {
    got_extended = read_extended_topo(0x0bU, out);
  }

  if (!got_extended) {
    if (on_amd && leaf_80000000.eax >= 0x80000008U) {
      read_amd_cores_legacy(leaf_1, out);
    } else {
      read_intel_cores_legacy(leaf_1, out);
    }
    if (on_amd && has_topoext && leaf_80000000.eax >= 0x8000001eU) {
      read_amd_cores_topoext(leaf_1, out);
    }
  }
  return true;
}

#endif

}  // namespace

std::vector<CpuidTopologyEntry> read_cpuid_topology(const std::vector<int>& cpus) {
  std::vector<CpuidTopologyEntry> entries;
#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
  if (cpus.empty()) {
    return entries;
  }
  const int max_cpu = *std::max_element(cpus.begin(), cpus.end());
  const int nr_cpus = std::max(1, max_cpu + 1);
  const size_t setsize = CPU_ALLOC_SIZE(nr_cpus);
  cpu_set_t* original = CPU_ALLOC(nr_cpus);
  if (original == nullptr) {
    return entries;
  }
  if (sched_getaffinity(0, setsize, original) != 0) {
    CPU_FREE(original);
    return entries;
  }

  for (int cpu : cpus) {
    if (cpu < 0 || cpu >= nr_cpus) {
      continue;
    }
    cpu_set_t* one = CPU_ALLOC(nr_cpus);
    if (one == nullptr) {
      continue;
    }
    CPU_ZERO_S(setsize, one);
    CPU_SET_S(cpu, setsize, one);
    if (sched_setaffinity(0, setsize, one) != 0) {
      CPU_FREE(one);
      continue;
    }
    CPU_FREE(one);

    CpuidTopologyEntry entry;
    entry.cpu = cpu;
    read_current_cpu_topology(entry);
    entries.push_back(entry);
  }

  // Restore the original affinity mask.
  sched_setaffinity(0, setsize, original);
  CPU_FREE(original);
#endif
  return entries;
}

std::vector<CpuidCoreTypeEntry> read_cpuid_hybrid_core_types(const std::vector<int>& cpus) {
  std::vector<CpuidCoreTypeEntry> entries;
#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
  if (cpus.empty()) {
    return entries;
  }
  const int max_cpu = *std::max_element(cpus.begin(), cpus.end());
  const int nr_cpus = std::max(1, max_cpu + 1);
  const size_t setsize = CPU_ALLOC_SIZE(nr_cpus);
  cpu_set_t* original = CPU_ALLOC(nr_cpus);
  if (original == nullptr) {
    return entries;
  }
  if (sched_getaffinity(0, setsize, original) != 0) {
    CPU_FREE(original);
    return entries;
  }

  for (int cpu : cpus) {
    if (cpu < 0 || cpu >= nr_cpus) {
      continue;
    }
    cpu_set_t* one = CPU_ALLOC(nr_cpus);
    if (one == nullptr) {
      continue;
    }
    CPU_ZERO_S(setsize, one);
    CPU_SET_S(cpu, setsize, one);
    if (sched_setaffinity(0, setsize, one) != 0) {
      CPU_FREE(one);
      continue;
    }
    CPU_FREE(one);

    CpuidCoreTypeEntry entry;
    entry.cpu = cpu;

    const Leaf leaf_0 = cpuid_leaf(0, 0);
    const Leaf leaf_7 = leaf_0.eax >= 7 ? cpuid_leaf(7, 0) : Leaf{0, 0, 0, 0};
    const Leaf leaf_80000000 = cpuid_leaf(0x80000000, 0);

    // Intel hybrid CPUs expose CoreType in CPUID.1AH.EAX[31:24]:
    // 0x20 = Atom (efficiency), 0x40 = Core (performance).
    const bool intel_hybrid = (leaf_7.edx & (UINT32_C(1) << 15)) != 0;
    if (intel_hybrid && leaf_0.eax >= 0x1aU) {
      const Leaf leaf_1a = cpuid_leaf(0x1a, 0);
      const uint32_t type = (leaf_1a.eax >> 24) & 0xffU;
      if (type == 0x20U) {
        entry.core_type = 2;
      } else if (type == 0x40U) {
        entry.core_type = 1;
      }
    }

    // AMD hybrid CPUs expose CoreType in CPUID.80000026H.EBX[31:28]
    // at the thread level when EAX[30] (HeterogeneousCoreTopology) is set:
    // 0 = P-core, 1 = E-core, 2 = LP-core.
    if (entry.core_type == 0 && leaf_80000000.eax >= 0x80000026U) {
      for (uint32_t level = 0; level < 32; ++level) {
        const Leaf l = cpuid_leaf(0x80000026U, level);
        if (!(l.ebx & 0xffffU) || !(l.ecx & 0xff00U)) {
          break;
        }
        const uint32_t apic_type = (l.ecx & 0xff00U) >> 8;
        if (apic_type != 1) {
          continue;
        }
        if ((l.eax & (UINT32_C(1) << 30)) != 0) {
          const uint32_t type = (l.ebx >> 28) & 0xfU;
          if (type == 0) {
            entry.core_type = 1;
          } else if (type == 1 || type == 2) {
            entry.core_type = 2;
          }
        }
        break;
      }
    }

    entries.push_back(entry);
  }

  sched_setaffinity(0, setsize, original);
  CPU_FREE(original);
#endif
  return entries;
}

}  // namespace hwpersonal::platform::x86
