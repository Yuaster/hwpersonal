#include "hwpersonal/traits_parts.hpp"

#include <string>

namespace hwpersonal::traits {

void append_memory_topology(const FactLayer& facts, JsonValue& out) {
  JsonValue memory = JsonValue::object();
  if (const auto* value =
          trait_fact_value(facts, "memory_topology.memory_access_attributes")) {
    if (value->is_object()) {
      memory["access_node_count"] = static_cast<int>(value->size());
      memory["memory_access_attributes"] = *value;
    }
  }
  if (const auto* value = trait_fact_value(facts, "memory_topology.memory_side_cache")) {
    if (value->is_object()) {
      memory["memory_side_cache_node_count"] = static_cast<int>(value->size());
      memory["memory_side_cache"] = *value;
    }
  }
  if (const auto* value = trait_fact_value(facts, "memory_topology.memory_tiers")) {
    if (value->is_object()) {
      const auto tiers = value->find("tiers");
      if (tiers != value->end() && tiers->is_array()) {
        memory["memory_tier_count"] = static_cast<int>(tiers->size());
        memory["memory_tiers"] = *tiers;
        if (const auto source = value->find("source");
            source != value->end() && source->is_string()) {
          memory["memory_tiers_source"] = *source;
        }
      }
    }
  }
  if (const auto* value = trait_fact_value(facts, "memory_topology.cxl_devices")) {
    if (value->is_array() && !value->empty()) {
      memory["cxl_device_count"] = static_cast<int>(value->size());
      memory["cxl_devices"] = *value;
    }
  }
  if (!memory.empty()) out["memory_topology"] = std::move(memory);
}

}  // namespace hwpersonal::traits
