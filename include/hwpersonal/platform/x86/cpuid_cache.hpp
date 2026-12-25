#pragma once

#include <string>
#include <vector>

namespace hwpersonal::platform::x86 {

struct CpuidCacheInfo {
  int level = 0;
  std::string type;
  long long size_bytes = -1;
  long long ways = -1;
  long long sets = -1;
  long long line_bytes = -1;
  int shared_threads = 1;
  bool inclusive = false;
  std::string source;
};

// x86 CPUID cache fallback adapted from hwloc topology-x86.c.
// Returns an empty vector on non-x86 builds.
std::vector<CpuidCacheInfo> read_cpuid_caches();

}  // namespace hwpersonal::platform::x86
