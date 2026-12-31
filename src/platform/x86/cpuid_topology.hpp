#pragma once

#include <vector>

namespace hwpersonal::platform::x86 {

struct CpuidTopologyEntry {
  int cpu = -1;
  int package = -1;
  int die = -1;
  int core = -1;
  int cluster = -1;
};

struct CpuidCoreTypeEntry {
  int cpu = -1;
  // 1 = performance, 2 = efficiency (includes Intel Atom and AMD E/LP cores)
  int core_type = 0;
};

// x86 CPUID topology fallback adapted from hwloc topology-x86.c.
// The collector only uses this when sysfs topology information is missing.
std::vector<CpuidTopologyEntry> read_cpuid_topology(const std::vector<int>& cpus);

// x86 CPUID hybrid core-type fallback adapted from hwloc topology-x86.c
// (CPUID.1AH on Intel and CPUID.80000026H on AMD).
std::vector<CpuidCoreTypeEntry> read_cpuid_hybrid_core_types(const std::vector<int>& cpus);

}  // namespace hwpersonal::platform::x86
