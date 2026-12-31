/*
 * Generic Linux perf_event_open reader for memory-hierarchy contention
 * counters. Uses only the Linux perf_event UAPI; event selection and naming
 * follow intel/pcm and libpfm4 (both BSD-3-Clause) concepts without linking or
 * copying them.
 */

#include "hwpersonal/platform/linux/pmu.hpp"

#include <cerrno>
#include <cstring>
#include <string>
#include <utility>

#ifdef __linux__
#include <linux/perf_event.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace hwpersonal::platform::linux {

std::vector<PmuEventSpec> default_memory_pmu_events() {
  std::vector<PmuEventSpec> events;
#ifdef __linux__
  events.push_back({"cpu_cycles", PERF_TYPE_HARDWARE, PERF_COUNT_HW_CPU_CYCLES});
  events.push_back({"instructions", PERF_TYPE_HARDWARE, PERF_COUNT_HW_INSTRUCTIONS});
  events.push_back({"cache_references", PERF_TYPE_HARDWARE,
                    PERF_COUNT_HW_CACHE_REFERENCES});
  events.push_back({"cache_misses", PERF_TYPE_HARDWARE, PERF_COUNT_HW_CACHE_MISSES});
  events.push_back({"bus_cycles", PERF_TYPE_HARDWARE, PERF_COUNT_HW_BUS_CYCLES});
  events.push_back({"stalled_cycles_frontend", PERF_TYPE_HARDWARE,
                    PERF_COUNT_HW_STALLED_CYCLES_FRONTEND});
  events.push_back({"stalled_cycles_backend", PERF_TYPE_HARDWARE,
                    PERF_COUNT_HW_STALLED_CYCLES_BACKEND});
  events.push_back({"branch_instructions", PERF_TYPE_HARDWARE,
                    PERF_COUNT_HW_BRANCH_INSTRUCTIONS});
  events.push_back({"branch_misses", PERF_TYPE_HARDWARE,
                    PERF_COUNT_HW_BRANCH_MISSES});

  const auto cache_config = [](std::uint64_t cache, std::uint64_t op,
                               std::uint64_t result) {
    return cache | (op << 8) | (result << 16);
  };
  events.push_back({"llc_load_access", PERF_TYPE_HW_CACHE,
                    cache_config(PERF_COUNT_HW_CACHE_LL, PERF_COUNT_HW_CACHE_OP_READ,
                                 PERF_COUNT_HW_CACHE_RESULT_ACCESS)});
  events.push_back({"llc_load_misses", PERF_TYPE_HW_CACHE,
                    cache_config(PERF_COUNT_HW_CACHE_LL, PERF_COUNT_HW_CACHE_OP_READ,
                                 PERF_COUNT_HW_CACHE_RESULT_MISS)});
  events.push_back({"l1d_load_access", PERF_TYPE_HW_CACHE,
                    cache_config(PERF_COUNT_HW_CACHE_L1D, PERF_COUNT_HW_CACHE_OP_READ,
                                 PERF_COUNT_HW_CACHE_RESULT_ACCESS)});
  events.push_back({"l1d_load_misses", PERF_TYPE_HW_CACHE,
                    cache_config(PERF_COUNT_HW_CACHE_L1D, PERF_COUNT_HW_CACHE_OP_READ,
                                 PERF_COUNT_HW_CACHE_RESULT_MISS)});
  events.push_back({"dtlb_load_access", PERF_TYPE_HW_CACHE,
                    cache_config(PERF_COUNT_HW_CACHE_DTLB, PERF_COUNT_HW_CACHE_OP_READ,
                                 PERF_COUNT_HW_CACHE_RESULT_ACCESS)});
  events.push_back({"dtlb_load_misses", PERF_TYPE_HW_CACHE,
                    cache_config(PERF_COUNT_HW_CACHE_DTLB, PERF_COUNT_HW_CACHE_OP_READ,
                                 PERF_COUNT_HW_CACHE_RESULT_MISS)});
  events.push_back({"itlb_load_misses", PERF_TYPE_HW_CACHE,
                    cache_config(PERF_COUNT_HW_CACHE_ITLB, PERF_COUNT_HW_CACHE_OP_READ,
                                 PERF_COUNT_HW_CACHE_RESULT_MISS)});
#endif
  return events;
}

std::optional<PmuMeasurement> measure_perf_events(
    const std::vector<PmuEventSpec>& events,
    const std::function<void()>& workload) {
#ifdef __linux__
#if defined(__NR_perf_event_open)
  struct OpenEvent {
    const PmuEventSpec* spec = nullptr;
    int fd = -1;
  };
  std::vector<OpenEvent> opened;
  PmuMeasurement measurement;
  for (const auto& spec : events) {
    perf_event_attr attr{};
    attr.size = sizeof(attr);
    attr.type = spec.type;
    attr.config = spec.config;
    attr.disabled = 1;
    attr.exclude_kernel = 1;
    attr.exclude_hv = 1;
    attr.read_format = PERF_FORMAT_TOTAL_TIME_ENABLED |
                       PERF_FORMAT_TOTAL_TIME_RUNNING;
    const long fd = syscall(__NR_perf_event_open, &attr, 0, -1, -1, 0);
    if (fd < 0) {
      measurement.unavailable[spec.name] = std::strerror(errno);
      continue;
    }
    opened.push_back({&spec, static_cast<int>(fd)});
  }
  if (opened.empty()) return std::nullopt;

  for (const auto& event : opened) {
    ioctl(event.fd, PERF_EVENT_IOC_RESET, 0);
    ioctl(event.fd, PERF_EVENT_IOC_ENABLE, 0);
  }
  if (workload) workload();
  for (const auto& event : opened) {
    ioctl(event.fd, PERF_EVENT_IOC_DISABLE, 0);
  }
  for (const auto& event : opened) {
    struct Counts {
      std::uint64_t value = 0;
      std::uint64_t time_enabled = 0;
      std::uint64_t time_running = 0;
    } counts;
    const ssize_t bytes = read(event.fd, &counts, sizeof(counts));
    close(event.fd);
    if (bytes != static_cast<ssize_t>(sizeof(counts))) {
      measurement.unavailable[event.spec->name] = "read_failed";
      continue;
    }
    std::uint64_t value = counts.value;
    if (counts.time_running > 0 && counts.time_enabled > counts.time_running) {
      const __uint128_t scaled = static_cast<__uint128_t>(counts.value) *
                                 counts.time_enabled / counts.time_running;
      value = static_cast<std::uint64_t>(scaled);
    }
    measurement.counters[event.spec->name] = value;
  }
  if (measurement.counters.empty()) return std::nullopt;
  return measurement;
#else
  (void)events;
  (void)workload;
  return std::nullopt;
#endif
#else
  (void)events;
  (void)workload;
  return std::nullopt;
#endif
}

}  // namespace hwpersonal::platform::linux
