#include <sched.h>

#include <vector>

#include "hwpersonal/platform/x86/cpuid_cache.hpp"
#include "hwpersonal/platform/x86/cpuid_topology.hpp"

int main() {
  const auto caches = hwpersonal::platform::x86::read_cpuid_caches();
  if (caches.empty()) {
    return 1;
  }
  for (const auto& cache : caches) {
    if (cache.level < 1 || cache.size_bytes <= 0 || cache.line_bytes <= 0) {
      return 2;
    }
  }

  cpu_set_t set;
  CPU_ZERO(&set);
  if (sched_getaffinity(0, sizeof(set), &set) != 0) {
    return 0;
  }
  int cpu = -1;
  for (int i = 0; i < CPU_SETSIZE; ++i) {
    if (CPU_ISSET(i, &set)) {
      cpu = i;
      break;
    }
  }
  if (cpu < 0) {
    return 3;
  }

  const auto topology = hwpersonal::platform::x86::read_cpuid_topology({cpu});
  if (topology.size() != 1 || topology[0].cpu != cpu) {
    return 4;
  }
  const auto core_types = hwpersonal::platform::x86::read_cpuid_hybrid_core_types({cpu});
  if (core_types.size() != 1 || core_types[0].cpu != cpu) {
    return 5;
  }
  return 0;
}
