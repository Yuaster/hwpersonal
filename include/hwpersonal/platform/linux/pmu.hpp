#pragma once

#include <functional>
#include <optional>
#include <vector>

#include "hwpersonal/platform/pmu.hpp"

namespace hwpersonal::platform::linux {

std::vector<PmuEventSpec> default_memory_pmu_events();
std::optional<PmuMeasurement> measure_perf_events(
    const std::vector<PmuEventSpec>& events,
    const std::function<void()>& workload);

}  // namespace hwpersonal::platform::linux
