#include "hwpersonal/traits_parts.hpp"

#include <string>

namespace hwpersonal::traits {

void append_memory_devices(const FactLayer& facts, JsonValue& out) {
  JsonValue memory = JsonValue::object();
  if (const auto* value = trait_fact_value(facts, "memory_devices.memory_summary")) {
    if (value->is_object()) memory = *value;
  }
  if (const auto* devices = trait_fact_value(facts, "memory_devices.memory_devices")) {
    if (devices->is_array() && !memory.contains("dimm_count")) {
      memory["dimm_count"] = static_cast<int>(devices->size());
    }
  }

  // Per-NUMA-node theoretical peak is derived by capacity weighting only for a
  // single memory tier; heterogeneous tier systems rely on memory_topology.
  const auto peak_it = memory.find("theoretical_peak_bandwidth_gbps");
  const auto* node_details = trait_fact_value(facts, "numa.numa_node_details");
  const auto* tiers = trait_fact_value(facts, "memory_topology.memory_tiers");
  bool single_tier = true;
  if (tiers != nullptr && tiers->is_object()) {
    const auto tier_list = tiers->find("tiers");
    if (tier_list != tiers->end() && tier_list->is_array() && tier_list->size() > 1) {
      single_tier = false;
    }
  }
  if (single_tier && peak_it != memory.end() && peak_it->is_number() &&
      node_details != nullptr && node_details->is_array()) {
    long long total_capacity = 0;
    for (const auto& node : *node_details) {
      if (!node.is_object()) continue;
      const auto mem_it = node.find("memory_total_bytes");
      if (mem_it != node.end() && mem_it->is_number_integer() && mem_it->get<long long>() > 0) {
        total_capacity += mem_it->get<long long>();
      }
    }
    if (total_capacity > 0) {
      JsonValue per_node = JsonValue::object();
      const double peak = peak_it->get<double>();
      for (const auto& node : *node_details) {
        if (!node.is_object()) continue;
        const auto node_it = node.find("node");
        const auto mem_it = node.find("memory_total_bytes");
        if (node_it == node.end() || !node_it->is_number_integer() ||
            mem_it == node.end() || !mem_it->is_number_integer() ||
            mem_it->get<long long>() <= 0) {
          continue;
        }
        const double share = static_cast<double>(mem_it->get<long long>()) /
                             static_cast<double>(total_capacity);
        per_node["node" + std::to_string(node_it->get<int>())] = peak * share;
      }
      if (!per_node.empty()) {
        memory["theoretical_peak_bandwidth_gbps_per_node"] = std::move(per_node);
        memory["per_node_peak_method"] = "capacity_weighted_single_tier_estimate";
      }
    }
  }

  if (!memory.empty()) out["memory_devices"] = std::move(memory);
}

}  // namespace hwpersonal::traits
