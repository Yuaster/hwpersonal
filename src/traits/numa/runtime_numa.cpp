#include "hwpersonal/traits_parts.hpp"
#include "hwpersonal/utils/traits_helpers.hpp"

#include <string>

namespace hwpersonal::traits {

void append_numa_runtime(const FactLayer& facts, JsonValue& out) {
  JsonValue numa = JsonValue::object();
  traits_helpers::copy_trait_fields(
      facts, numa, "numa_runtime",
      {"numa_available", "numa_policy_mode", "numa_policy_nodemask",
       "numa_preferred_node", "numa_interleave_node", "numa_mems_allowed",
       "numa_run_node_mask", "numa_cpuset_mems_effective", "numa_balancing",
       "numa_node_stats", "process_numa_maps", "numa_weighted_interleave_weights"});

  const auto* node_memory =
      trait_fact_value(facts, "numa_runtime.numa_node_memory_bytes");
  if (node_memory != nullptr && node_memory->is_object() && !node_memory->empty()) {
    double total_bytes = 0.0;
    double free_bytes = 0.0;
    double used_bytes = 0.0;
    bool has_total = false;
    bool has_free = false;
    bool has_used = false;
    for (auto node_it = node_memory->begin(); node_it != node_memory->end(); ++node_it) {
      if (!node_it.value().is_object()) continue;
      if (const auto it = node_it.value().find("total_bytes");
          it != node_it.value().end() && it->is_number()) {
        total_bytes += it->get<double>();
        has_total = true;
      }
      if (const auto it = node_it.value().find("free_bytes");
          it != node_it.value().end() && it->is_number()) {
        free_bytes += it->get<double>();
        has_free = true;
      }
      if (const auto it = node_it.value().find("used_bytes");
          it != node_it.value().end() && it->is_number()) {
        used_bytes += it->get<double>();
        has_used = true;
      }
    }
    numa["node_memory_bytes"] = *node_memory;
    numa["numa_node_count"] = static_cast<int>(node_memory->size());
    if (has_total) numa["total_memory_bytes"] = total_bytes;
    if (has_free) numa["free_memory_bytes"] = free_bytes;
    if (has_used) numa["used_memory_bytes"] = used_bytes;
    if (has_total && has_free && total_bytes > 0.0) {
      numa["free_memory_ratio"] = free_bytes / total_bytes;
    }
  }

  if (const auto* hugepages =
          trait_fact_value(facts, "numa_runtime.numa_node_hugepages");
      hugepages != nullptr && hugepages->is_object() && !hugepages->empty()) {
    double nr_total = 0.0;
    double free_total = 0.0;
    bool has_nr = false;
    bool has_free = false;
    for (auto node_it = hugepages->begin(); node_it != hugepages->end(); ++node_it) {
      if (!node_it.value().is_object()) continue;
      for (auto size_it = node_it.value().begin(); size_it != node_it.value().end();
           ++size_it) {
        if (!size_it.value().is_object()) continue;
        if (const auto it = size_it.value().find("nr_hugepages");
            it != size_it.value().end() && it->is_number()) {
          nr_total += it->get<double>();
          has_nr = true;
        }
        if (const auto it = size_it.value().find("free_hugepages");
            it != size_it.value().end() && it->is_number()) {
          free_total += it->get<double>();
          has_free = true;
        }
      }
    }
    numa["node_hugepages"] = *hugepages;
    if (has_nr) numa["hugepages_total"] = nr_total;
    if (has_free) numa["free_hugepages_total"] = free_total;
  }

  if (!numa.empty()) {
    out["numa_runtime"] = std::move(numa);
  }
}

}  // namespace hwpersonal::traits
