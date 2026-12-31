#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace hwpersonal::platform::linux {

struct PmuEventSpec {
  std::string name;
  std::uint32_t type = 0;
  std::uint64_t config = 0;
};

struct PmuMeasurement {
  std::map<std::string, std::uint64_t> counters;
  std::map<std::string, std::string> unavailable;
};

// Generic Linux perf_event_open memory hierarchy / TLB / bus event set.
// Event semantics follow the Linux perf_event ABI; Intel event naming is
// aligned with intel/pcm and libpfm4 references (BSD-3-Clause), without
// linking either library.
std::vector<PmuEventSpec> default_memory_pmu_events();

// Opens events on the calling thread, runs workload(), and returns scaled
// counts. Returns nullopt when no event can be opened (for example when
// perf_event_paranoid or container permissions deny access).
std::optional<PmuMeasurement> measure_perf_events(
    const std::vector<PmuEventSpec>& events,
    const std::function<void()>& workload);

}  // namespace hwpersonal::platform::linux
