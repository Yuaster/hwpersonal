#include "hwpersonal/traits_parts.hpp"

namespace hwpersonal::traits {

void append_cpu_mapping(const FactLayer& facts, JsonValue& out) {
  JsonValue mapping = JsonValue::object();
  if (const auto* value = trait_fact_value(facts, "cpu_mapping.allowed_cpuset")) {
    if (value->is_array()) {
      mapping["allowed_cpu_count"] = static_cast<int>(value->size());
    }
  }
  if (const auto* value = trait_fact_value(facts, "cpu_mapping.per_core_details")) {
    if (value->is_array()) {
      mapping["per_core_count"] = static_cast<int>(value->size());
    }
  }
  if (const auto* value = trait_fact_value(facts, "cpu_mapping.thread_siblings")) {
    if (value->is_array()) {
      mapping["logical_cpu_count"] = static_cast<int>(value->size());
    }
  }
  if (const auto* value = trait_fact_value(facts, "cpu_mapping.topology_summary")) {
    mapping["topology_summary"] = *value;
  }
  if (const auto* value =
          trait_fact_value(facts, "cpu_mapping.allowed_topology_summary")) {
    mapping["allowed_topology_summary"] = *value;
  }
  if (!mapping.empty()) {
    out["cpu_mapping"] = std::move(mapping);
  }
}

}  // namespace hwpersonal::traits
