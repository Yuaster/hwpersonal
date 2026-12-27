#include "hwpersonal/traits_parts.hpp"
#include "hwpersonal/utils/traits_helpers.hpp"

namespace hwpersonal::traits {

void append_cpu_quota_runtime(const FactLayer& facts, JsonValue& out) {
  JsonValue quota = JsonValue::object();
  traits_helpers::copy_trait_fields(
      facts, quota, "cpu_quota_runtime",
      {"sample_window_ms", "cpu_max", "cpu_quota_cores", "cpu_weight", "nr_periods",
       "nr_throttled", "throttled_usec", "throttle_ratio", "psi_some_avg10",
       "psi_some_avg60", "psi_some_avg300", "psi_full_avg10", "psi_full_avg60",
       "psi_full_avg300"});

  if (const auto* cpu_max = trait_fact_value(facts, "cpu_quota_runtime.cpu_max");
      cpu_max != nullptr && cpu_max->is_string()) {
    quota["quota_enabled"] = cpu_max->get<std::string>().rfind("max", 0) != 0;
  } else if (const auto* cores =
                 trait_fact_value(facts, "cpu_quota_runtime.cpu_quota_cores");
             cores != nullptr && cores->is_number()) {
    quota["quota_enabled"] = cores->get<double>() > 0.0;
  }
  if (!quota.empty()) {
    out["cpu_quota_runtime"] = std::move(quota);
  }
}

}  // namespace hwpersonal::traits
