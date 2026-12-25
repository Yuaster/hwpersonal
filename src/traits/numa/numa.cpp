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
  for (const char* key : {"numa_online_nodes", "numa_possible_nodes", "numa_distance_matrix",
                          "numa_memory_total_kb", "numa_node_details"}) {
    if (const auto* value = trait_fact_value(facts, std::string("numa.") + key)) {
      numa[key] = *value;
    }
  }
  if (const auto* totals = trait_fact_value(facts, "numa.numa_memory_total_kb");
      totals != nullptr && totals->is_object()) {
    long long total = 0;
    for (auto it = totals->begin(); it != totals->end(); ++it) {
      if (it.value().is_number_integer()) {
        total += it.value().get<long long>();
      }
    }
    if (total > 0) {
      numa["total_memory_kb"] = total;
    }
  }
  if (!numa.empty()) {
    out["numa"] = std::move(numa);
  }
}

}  // namespace hwpersonal::traits
