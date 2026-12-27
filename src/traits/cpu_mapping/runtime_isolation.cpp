#include "hwpersonal/traits_parts.hpp"
#include "hwpersonal/utils/traits_helpers.hpp"

namespace hwpersonal::traits {

void append_cpu_isolation_runtime(const FactLayer& facts, JsonValue& out) {
  JsonValue isolation = JsonValue::object();
  traits_helpers::copy_trait_fields(
      facts, isolation, "cpu_isolation_runtime",
      {"scheduler_policy", "scheduler_priority", "nice", "smt_active",
       "default_irq_affinity"});
  const auto add_array_count = [&](const char* fact, const char* key) {
    if (const auto* value =
            trait_fact_value(facts, "cpu_isolation_runtime." + std::string(fact));
        value != nullptr && value->is_array()) {
      isolation[key] = static_cast<int>(value->size());
    }
  };
  add_array_count("cpuset_cpus_effective", "cpuset_cpu_count");
  add_array_count("isolated_cpus", "isolated_cpu_count");
  add_array_count("nohz_full_cpus", "nohz_full_cpu_count");
  if (const auto* isolated = trait_fact_value(
          facts, "cpu_isolation_runtime.cpu_isolated");
      isolated != nullptr && isolated->is_object()) {
    int count = 0;
    for (auto it = isolated->begin(); it != isolated->end(); ++it) {
      if (it.value().is_boolean() && it.value().get<bool>()) {
        ++count;
      }
    }
    isolation["runtime_isolated_cpu_count"] = count;
  }
  if (const auto* irq =
          trait_fact_value(facts, "cpu_isolation_runtime.irq_affinity");
      irq != nullptr && irq->is_object()) {
    isolation["irq_count"] = static_cast<int>(irq->size());
  }
  if (!isolation.empty()) {
    out["cpu_isolation_runtime"] = std::move(isolation);
  }
}

}  // namespace hwpersonal::traits
