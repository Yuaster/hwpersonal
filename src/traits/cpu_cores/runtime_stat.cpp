#include "hwpersonal/traits_parts.hpp"
#include "hwpersonal/utils/traits_helpers.hpp"

namespace hwpersonal::traits {

void append_cpu_stat_runtime(const FactLayer& facts, JsonValue& out) {
  JsonValue stat = JsonValue::object();
  traits_helpers::copy_trait_fields(
      facts, stat, "cpu_stat_runtime",
      {"intr_total", "context_switches_total", "forks_total", "boot_time_seconds",
       "procs_running", "procs_blocked"});
  if (const auto* softirqs =
          trait_fact_value(facts, "cpu_stat_runtime.softirqs_total");
      softirqs != nullptr && softirqs->is_object()) {
    stat["softirq_vector_count"] = static_cast<int>(softirqs->size());
    double total = 0.0;
    for (auto it = softirqs->begin(); it != softirqs->end(); ++it) {
      if (it.value().is_number()) total += it.value().get<double>();
    }
    stat["softirq_call_total"] = total;
  }
  if (!stat.empty()) {
    out["cpu_stat_runtime"] = std::move(stat);
  }
}

}  // namespace hwpersonal::traits
