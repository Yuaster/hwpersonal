#include "hwpersonal/traits_parts.hpp"

#include <algorithm>
#include <map>
#include <optional>
#include <string>

namespace hwpersonal::traits {
namespace {

std::optional<double> number_field(const JsonValue* object, const char* key) {
  if (object == nullptr || !object->is_object()) return std::nullopt;
  const auto it = object->find(key);
  if (it == object->end() || !it->is_number()) return std::nullopt;
  return it->get<double>();
}

}  // namespace

void append_memory_capacity_runtime(const FactLayer& facts, JsonValue& out) {
  JsonValue summary = JsonValue::object();
  const auto* meminfo = trait_fact_value(facts, "memory_capacity_runtime.meminfo");
  double mem_total = 0.0;
  double mem_available = 0.0;
  bool has_total = false;
  bool has_available = false;
  if (meminfo != nullptr && meminfo->is_object()) {
    if (const auto value = number_field(meminfo, "mem_total_bytes")) {
      mem_total = *value;
      has_total = true;
      summary["mem_total_bytes"] = *value;
    }
    if (const auto value = number_field(meminfo, "mem_available_bytes")) {
      mem_available = *value;
      has_available = true;
      summary["mem_available_bytes"] = *value;
    }
    if (const auto value = number_field(meminfo, "mem_free_bytes")) {
      summary["mem_free_bytes"] = *value;
    }
    if (const auto value = number_field(meminfo, "swap_total_bytes")) {
      summary["swap_total_bytes"] = *value;
    }
    if (const auto value = number_field(meminfo, "swap_free_bytes")) {
      summary["swap_free_bytes"] = *value;
    }
    if (const auto value = number_field(meminfo, "shmem_bytes")) {
      summary["shmem_bytes"] = *value;
    }
    if (const auto value = number_field(meminfo, "anon_pages_bytes")) {
      summary["anon_pages_bytes"] = *value;
    }
    if (const auto value = number_field(meminfo, "cached_bytes")) {
      summary["cached_bytes"] = *value;
    }
    if (has_total && has_available && mem_total > 0.0) {
      summary["available_ratio"] = mem_available / mem_total;
    }
    const auto swap_total = number_field(meminfo, "swap_total_bytes");
    const auto swap_free = number_field(meminfo, "swap_free_bytes");
    if (swap_total && swap_free && *swap_total > 0.0) {
      summary["swap_used_bytes"] = *swap_total - *swap_free;
      summary["swap_free_ratio"] = *swap_free / *swap_total;
    }
  }

  double effective_budget = 0.0;
  bool has_budget = false;
  if (has_available) {
    effective_budget = mem_available;
    has_budget = true;
  }
  const auto* cgroup = trait_fact_value(facts, "memory_capacity_runtime.cgroup_memory");
  if (cgroup != nullptr && cgroup->is_object()) {
    summary["cgroup_memory"] = *cgroup;
    const auto max_bytes = number_field(cgroup, "max_bytes");
    const auto current_bytes = number_field(cgroup, "current_bytes");
    const auto high_bytes = number_field(cgroup, "high_bytes");
    if (max_bytes && current_bytes) {
      const double cgroup_budget = std::max(0.0, *max_bytes - *current_bytes);
      if (!has_budget || cgroup_budget < effective_budget) effective_budget = cgroup_budget;
      has_budget = true;
    }
    if (high_bytes && current_bytes && has_budget) {
      const double high_budget = std::max(0.0, *high_bytes - *current_bytes);
      effective_budget = std::min(effective_budget, high_budget);
    }
  }
  if (has_budget) summary["effective_memory_budget_bytes"] = effective_budget;
  if (const auto* stat =
          trait_fact_value(facts, "memory_capacity_runtime.cgroup_memory_stat");
      stat != nullptr && stat->is_object()) {
    for (const char* key : {"anon", "file", "kernel", "slab", "sock", "shmem",
                            "file_mapped", "file_dirty", "file_writeback"}) {
      if (const auto it = stat->find(key); it != stat->end() && it->is_number()) {
        summary[std::string("cgroup_") + key + "_bytes"] = it->get<double>();
      }
    }
  }
  if (const auto* oom =
          trait_fact_value(facts, "memory_capacity_runtime.oom_policy");
      oom != nullptr && oom->is_object()) {
    summary["oom_policy"] = *oom;
  }
  if (const auto* events =
          trait_fact_value(facts, "memory_capacity_runtime.cgroup_memory_events");
      events != nullptr && events->is_object()) {
    summary["cgroup_memory_events"] = *events;
  }
  if (const auto* events = trait_fact_value(
          facts, "memory_capacity_runtime.cgroup_memory_events_local");
      events != nullptr && events->is_object()) {
    summary["cgroup_memory_events_local"] = *events;
  }

  // Per-NUMA-node budget uses node free memory minus zone high watermarks when
  // both numa_runtime and memory_vm_runtime facts are present in this layer.
  const auto* node_memory = trait_fact_value(facts, "numa_runtime.numa_node_memory_bytes");
  const auto* zone_watermarks = trait_fact_value(facts, "memory_vm_runtime.zone_watermarks");
  if (node_memory != nullptr && node_memory->is_object()) {
    std::map<std::string, double> high_by_node;
    double global_high = 0.0;
    bool has_global_high = false;
    if (zone_watermarks != nullptr && zone_watermarks->is_array()) {
      for (const auto& zone : *zone_watermarks) {
        if (!zone.is_object()) continue;
        const auto node_it = zone.find("node");
        const auto high_it = zone.find("high_bytes");
        if (node_it == zone.end() || high_it == zone.end() ||
            !node_it->is_string() || !high_it->is_number()) {
          continue;
        }
        const double high = high_it->get<double>();
        high_by_node[node_it->get<std::string>()] += high;
        global_high += high;
        has_global_high = true;
      }
    }
    if (has_global_high) {
      summary["watermark_reserve_bytes"] = global_high;
      if (has_budget) {
        summary["conservative_memory_budget_bytes"] =
            std::max(0.0, effective_budget - global_high);
      }
    }
    JsonValue node_budget = JsonValue::object();
    for (auto it = node_memory->begin(); it != node_memory->end(); ++it) {
      if (!it.value().is_object()) continue;
      const auto free_it = it.value().find("free_bytes");
      const auto used_it = it.value().find("used_bytes");
      if (free_it == it.value().end() || !free_it->is_number()) continue;
      const double free_bytes = free_it->get<double>();
      const double high = high_by_node[it.key()];
      JsonValue row = JsonValue::object();
      row["free_bytes"] = free_bytes;
      if (used_it != it.value().end() && used_it->is_number()) {
        row["used_bytes"] = used_it->get<double>();
      }
      if (const auto huge_it = it.value().find("anon_hugepages_bytes");
          huge_it != it.value().end() && huge_it->is_number()) {
        row["anon_hugepages_bytes"] = huge_it->get<double>();
      }
      row["watermark_reserve_bytes"] = high;
      row["budget_bytes"] = std::max(0.0, free_bytes - high);
      node_budget[it.key()] = std::move(row);
    }
    if (!node_budget.empty()) summary["numa_node_budget_bytes"] = std::move(node_budget);
  }
  if (!summary.empty()) out["memory_capacity_runtime"] = std::move(summary);
}

}  // namespace hwpersonal::traits
