/*
 * Allowed CPU-set reading adapted from hwloc 2.16.0
 * hwloc_linux_find_kernel_nr_cpus() and hwloc_linux_get_tid_cpubind()
 * in hwloc/topology-linux.c (BSD-3-Clause; see docs/licenses/hwloc-COPYING).
 */

#include "hwpersonal/platform/linux/affinity.hpp"

#include <sched.h>

#include <sched.h>

#include <fstream>
#include <string>
#include <vector>

#include "hwpersonal/platform/linux/sysfs.hpp"

namespace hwpersonal::platform::linux {

bool bind_current_thread_to_cpu(int cpu) {
#if defined(__linux__)
  if (cpu < 0) return false;
  const int ncpus = cpu + 1;
  const size_t setsize = CPU_ALLOC_SIZE(ncpus);
  cpu_set_t* set = CPU_ALLOC(ncpus);
  if (set == nullptr) return false;
  CPU_ZERO_S(setsize, set);
  CPU_SET_S(cpu, setsize, set);
  const int rc = sched_setaffinity(0, setsize, set);
  CPU_FREE(set);
  return rc == 0;
#else
  (void)cpu;
  return false;
#endif
}

std::vector<int> read_allowed_cpus() {
  // hwloc sizes the CPU set dynamically so it also works on systems with
  // more CPUs than the compile-time CPU_SETSIZE.
  int nr_cpus = 1;
  if (const auto possible =
          read_path_as_cpulist("/sys/devices/system/cpu/possible");
      !possible.empty()) {
    nr_cpus = possible.back() + 1;
  }

  while (nr_cpus > 0) {
    const size_t setsize = CPU_ALLOC_SIZE(nr_cpus);
    cpu_set_t* set = CPU_ALLOC(nr_cpus);
    if (set == nullptr) {
      break;
    }
    const int err = sched_getaffinity(0, setsize, set);
    if (err == 0) {
      std::vector<int> cpus;
      for (int cpu = 0; cpu < nr_cpus; ++cpu) {
        if (CPU_ISSET_S(cpu, setsize, set)) {
          cpus.push_back(cpu);
        }
      }
      CPU_FREE(set);
      return cpus;
    }
    CPU_FREE(set);
    nr_cpus *= 2;
    if (nr_cpus > 65536) {
      break;
    }
  }

  std::ifstream in("/proc/self/status");
  std::string line;
  while (std::getline(in, line)) {
    if (line.rfind("Cpus_allowed_list:", 0) == 0) {
      return parse_cpu_list(line.substr(18));
    }
  }
  return {};
}

}  // namespace hwpersonal::platform::linux
