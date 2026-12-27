#include "hwpersonal/traits_parts.hpp"
#include "hwpersonal/utils/traits_helpers.hpp"

namespace hwpersonal::traits {

void append_cpu_softnet_runtime(const FactLayer& facts, JsonValue& out) {
  JsonValue softnet = JsonValue::object();
  const char* metrics[] = {
      "processed_total",         "dropped_total",          "times_squeezed_total",
      "cpu_collision_total",     "received_rps_total",     "flow_limit_count_total",
      "backlog_len",
  };
  for (const char* metric : metrics) {
    const auto* value =
        trait_fact_value(facts, "cpu_softnet_runtime." + std::string(metric));
    JsonValue summary = traits_helpers::numeric_map_summary(value, true);
    if (!summary.empty()) {
      softnet[metric] = std::move(summary);
    }
  }
  if (softnet.contains("processed_total") && softnet.contains("dropped_total")) {
    const double processed = softnet["processed_total"]["sum"].get<double>();
    const double dropped = softnet["dropped_total"]["sum"].get<double>();
    if (processed > 0.0) {
      softnet["dropped_to_processed_ratio"] = dropped / processed;
    }
  }
  if (!softnet.empty()) {
    out["cpu_softnet_runtime"] = std::move(softnet);
  }
}

}  // namespace hwpersonal::traits
