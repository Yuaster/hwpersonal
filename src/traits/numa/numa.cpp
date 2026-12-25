#include "hwpersonal/traits_parts.hpp"

namespace hwpersonal::traits {

void append_numa(const FactLayer& facts, JsonValue& out) {
  JsonValue numa = JsonValue::object();
  if (const auto* value = trait_fact_value(facts, "numa.numa_node_count")) {
    numa["numa_node_count"] = *value;
  }
  if (const auto* value = trait_fact_value(facts, "numa.numa_cpu_membership")) {
    numa["numa_cpu_membership"] = *value;
  }
  if (!numa.empty()) {
    out["numa"] = std::move(numa);
  }
}

}  // namespace hwpersonal::traits
