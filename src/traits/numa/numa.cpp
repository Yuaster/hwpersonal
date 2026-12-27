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
  for (const char* key : {"numa_cpu_to_node", "numa_online_nodes",
                          "numa_possible_nodes", "numa_distance_matrix",
                          "numa_memory_total_kb", "numa_memory_total_bytes",
                          "numa_node_details"}) {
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
  if (const auto* totals_bytes =
          trait_fact_value(facts, "numa.numa_memory_total_bytes");
      totals_bytes != nullptr && totals_bytes->is_object()) {
    long long total = 0;
    for (auto it = totals_bytes->begin(); it != totals_bytes->end(); ++it) {
      if (it.value().is_number_integer()) {
        total += it.value().get<long long>();
      }
    }
    if (total > 0) {
      numa["total_memory_bytes"] = total;
    }
  }
  const auto* node_count = trait_fact_value(facts, "numa.numa_node_count");
  const auto* topology_summary =
      trait_fact_value(facts, "cpu_mapping.topology_summary");
  if (node_count != nullptr && node_count->is_number_integer() &&
      topology_summary != nullptr && topology_summary->is_object()) {
    const auto package_it = topology_summary->find("package_count");
    if (package_it != topology_summary->end() && package_it->is_number_integer() &&
        package_it->get<int>() > 0) {
      const int nodes = node_count->get<int>();
      const int packages = package_it->get<int>();
      numa["nodes_per_socket"] =
          static_cast<double>(nodes) / static_cast<double>(packages);
      if (nodes <= 1) {
        numa["numa_mode"] = "uma";
      } else if (nodes == packages) {
        numa["numa_mode"] = "numa";
      } else if (nodes > packages) {
        numa["numa_mode"] = "subnuma_or_snc";
      } else {
        numa["numa_mode"] = "unknown";
      }
    }
  }
  if (!numa.empty()) {
    out["numa"] = std::move(numa);
  }
}

}  // namespace hwpersonal::traits
