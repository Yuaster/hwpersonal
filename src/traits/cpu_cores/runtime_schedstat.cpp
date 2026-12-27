#include "hwpersonal/traits_parts.hpp"
#include "hwpersonal/utils/traits_helpers.hpp"

namespace hwpersonal::traits {

void append_cpu_schedstat_runtime(const FactLayer& facts, JsonValue& out) {
  JsonValue schedstat = JsonValue::object();
  const auto add_summary = [&](const char* fact, const char* key) {
    const auto* value =
        trait_fact_value(facts, "cpu_schedstat_runtime." + std::string(fact));
    JsonValue summary = traits_helpers::numeric_map_summary(value, true);
    if (!summary.empty()) {
      schedstat[key] = std::move(summary);
    }
  };
  add_summary("running_seconds_total", "running_seconds");
  add_summary("waiting_seconds_total", "waiting_seconds");
  add_summary("timeslices_total", "timeslices");

  if (schedstat.contains("running_seconds") && schedstat.contains("waiting_seconds")) {
    const double running = schedstat["running_seconds"]["sum"].get<double>();
    const double waiting = schedstat["waiting_seconds"]["sum"].get<double>();
    if (running > 0.0) {
      schedstat["waiting_to_running_ratio"] = waiting / running;
    }
  }
  if (!schedstat.empty()) {
    out["cpu_schedstat_runtime"] = std::move(schedstat);
  }
}

}  // namespace hwpersonal::traits
