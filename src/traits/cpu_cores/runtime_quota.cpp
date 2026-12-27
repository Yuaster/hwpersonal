#include "hwpersonal/traits_parts.hpp"
#include "hwpersonal/utils/traits_helpers.hpp"

namespace hwpersonal::traits {

void append_cpu_quota_runtime(const FactLayer& facts, JsonValue& out) {
  JsonValue quota = JsonValue::object();
  traits_helpers::copy_trait_fields(
      facts, quota, "cpu_quota_runtime",
      {"sample_window_ms", "cgroup_path", "cpu_max", "cpu_max_quota_us",
       "cpu_max_period_us", "cpu_quota_cores", "cpu_weight", "nr_periods",
       "nr_throttled", "throttled_usec", "usage_usec", "user_usec", "system_usec",
       "throttle_ratio", "psi_some_avg10", "psi_some_avg60", "psi_some_avg300",
       "psi_some_total_us", "psi_full_avg10", "psi_full_avg60", "psi_full_avg300",
       "psi_full_total_us", "pressure_cpu_waiting_seconds_total"});

  if (const auto* quota_us =
          trait_fact_value(facts, "cpu_quota_runtime.cpu_max_quota_us");
      quota_us != nullptr && quota_us->is_number()) {
    quota["quota_enabled"] = quota_us->get<double>() > 0.0;
  } else if (const auto* cpu_max = trait_fact_value(facts, "cpu_quota_runtime.cpu_max");
             cpu_max != nullptr && cpu_max->is_string() &&
             cpu_max->get<std::string>().rfind("max", 0) == 0) {
    quota["quota_enabled"] = false;
  }

  const auto* usage = trait_fact_value(facts, "cpu_quota_runtime.usage_usec");
  const auto* user = trait_fact_value(facts, "cpu_quota_runtime.user_usec");
  const auto* system = trait_fact_value(facts, "cpu_quota_runtime.system_usec");
  if (usage != nullptr && usage->is_number() && usage->get<double>() > 0.0) {
    const double usage_usec = usage->get<double>();
    if (user != nullptr && user->is_number()) {
      quota["user_usage_ratio"] = user->get<double>() / usage_usec;
    }
    if (system != nullptr && system->is_number()) {
      quota["system_usage_ratio"] = system->get<double>() / usage_usec;
    }
  }
  if (!quota.empty()) {
    out["cpu_quota_runtime"] = std::move(quota);
  }
}

}  // namespace hwpersonal::traits
