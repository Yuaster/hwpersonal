#include "hwpersonal/traits_parts.hpp"

#include <algorithm>
#include <limits>
#include <string>

namespace hwpersonal::traits {

void append_cpu_thermal_runtime(const FactLayer& facts, JsonValue& out) {
  JsonValue thermal = JsonValue::object();
  if (const auto* zones =
          trait_fact_value(facts, "cpu_thermal_runtime.thermal_zone_temp_celsius");
      zones != nullptr && zones->is_object() && !zones->empty()) {
    int count = 0;
    double minimum = std::numeric_limits<double>::max();
    double maximum = -std::numeric_limits<double>::max();
    double sum = 0.0;
    for (auto it = zones->begin(); it != zones->end(); ++it) {
      if (!it.value().is_object()) continue;
      const auto temp_it = it.value().find("temp_celsius");
      if (temp_it == it.value().end() || !temp_it->is_number()) continue;
      const double temp = temp_it->get<double>();
      minimum = std::min(minimum, temp);
      maximum = std::max(maximum, temp);
      sum += temp;
      ++count;
    }
    if (count > 0) {
      thermal["thermal_zone_count"] = count;
      thermal["min_temp_celsius"] = minimum;
      thermal["max_temp_celsius"] = maximum;
      thermal["avg_temp_celsius"] = sum / static_cast<double>(count);
    }
  }
  if (const auto* states =
          trait_fact_value(facts, "cpu_thermal_runtime.cooling_device_cur_state");
      states != nullptr && states->is_object() && !states->empty()) {
    int active = 0;
    int count = 0;
    for (auto it = states->begin(); it != states->end(); ++it) {
      if (!it.value().is_object()) continue;
      ++count;
      const auto state_it = it.value().find("cur_state");
      if (state_it != it.value().end() && state_it->is_number() &&
          state_it->get<double>() > 0.0) {
        ++active;
      }
    }
    thermal["cooling_device_count"] = count;
    thermal["cooling_device_active_count"] = active;
  }
  if (!thermal.empty()) {
    out["cpu_thermal_runtime"] = std::move(thermal);
  }
}

}  // namespace hwpersonal::traits
