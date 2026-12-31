#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace hwpersonal::platform {

struct PmuEventSpec {
  std::string name;
  std::uint32_t type = 0;
  std::uint64_t config = 0;
};

struct PmuMeasurement {
  std::map<std::string, std::uint64_t> counters;
  std::map<std::string, std::string> unavailable;
};

std::vector<PmuEventSpec> default_memory_pmu_events();
std::optional<PmuMeasurement> measure_perf_events(
    const std::vector<PmuEventSpec>& events,
    const std::function<void()>& workload);

}  // namespace hwpersonal::platform
