#include "hwpersonal/traits_parts.hpp"

namespace hwpersonal::traits {

void append_memory_performance_runtime(const FactLayer& facts, JsonValue& out) {
  JsonValue performance = JsonValue::object();
  const auto* value =
      trait_fact_value(facts, "memory_performance_runtime.memory_performance");
  if (value != nullptr && !value->is_null()) {
    performance["memory_performance"] = *value;
  }
  const auto* pmu = trait_fact_value(facts, "memory_performance_runtime.memory_pmu");
  if (pmu != nullptr && !pmu->is_null()) {
    performance["memory_pmu"] = *pmu;
  }
  if (!performance.empty()) out["memory_performance_runtime"] = std::move(performance);
}

}  // namespace hwpersonal::traits
