#include "hwpersonal/traits_parts.hpp"
#include "hwpersonal/utils/traits_helpers.hpp"

namespace hwpersonal::traits {

void append_cpu_utilization_runtime(const FactLayer& facts, JsonValue& out) {
  JsonValue utilization = JsonValue::object();
  traits_helpers::copy_trait_fields(
      facts, utilization, "cpu_utilization_runtime",
      {"sample_window_ms", "cpu_utilization_percent", "loadavg_1m", "loadavg_5m",
       "loadavg_15m", "processes_running", "processes_blocked",
       "runqueue_per_cpu"});

  const auto add_summary = [&](const char* fact, const char* key, bool include_sum) {
    const auto* value =
        trait_fact_value(facts, "cpu_utilization_runtime." + std::string(fact));
    JsonValue summary = traits_helpers::numeric_map_summary(value, include_sum);
    if (!summary.empty()) {
      utilization[key] = std::move(summary);
    }
  };
  add_summary("per_cpu_user_percent", "per_cpu_user_percent", false);
  add_summary("per_cpu_system_percent", "per_cpu_system_percent", false);
  add_summary("per_cpu_idle_percent", "per_cpu_idle_percent", false);

  bool has_observed_cpus = false;
  if (const auto* online =
          trait_fact_value(facts, "cpu_utilization_runtime.cpu_online");
      online != nullptr && online->is_object()) {
    int count = 0;
    for (auto it = online->begin(); it != online->end(); ++it) {
      if (it.value().is_boolean() && it.value().get<bool>()) {
        ++count;
      }
    }
    utilization["online_cpu_count"] = count;
  }
  if (const auto* seconds =
          trait_fact_value(facts, "cpu_utilization_runtime.cpu_seconds_total");
      seconds != nullptr && seconds->is_object()) {
    utilization["observed_cpu_count"] = static_cast<int>(seconds->size());
    has_observed_cpus = true;
  }
  if (!has_observed_cpus) {
    const auto online_it = utilization.find("online_cpu_count");
    if (online_it != utilization.end() && online_it->is_number_integer() &&
        online_it->get<int>() > 0) {
      utilization["observed_cpu_count"] = online_it->get<int>();
    }
  }
  if (!utilization.empty()) {
    out["cpu_utilization_runtime"] = std::move(utilization);
  }
}

}  // namespace hwpersonal::traits
