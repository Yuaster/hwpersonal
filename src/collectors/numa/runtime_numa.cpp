/*
 * Runtime NUMA policy and node memory facts. The policy/mems-allowed/run-node
 * queries and node meminfo/hugepage readers are adapted from
 * numactl/numactl libnuma (libnuma.c, sysfs.c, distance.c; LGPL-2.1; see
 * docs/licenses/numactl-LICENSE.LGPL2.1 and docs/sources.md).
 */

#include "hwpersonal/runtime_collectors.hpp"

#include <unistd.h>

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "hwpersonal/platform/linux/memory.hpp"
#include "hwpersonal/platform/linux/numa.hpp"
#include "hwpersonal/utils/json_helpers.hpp"

namespace hwpersonal {
namespace {

void add_int_list_fact(FactList& facts,
                       const std::string& collector,
                       const char* metric,
                       const std::optional<std::vector<int>>& values,
                       const char* source) {
  if (values && !values->empty()) {
    add_fact(facts, collector, metric, int_vector_to_json(*values), "list",
             FactStatus::Ok, source);
  } else {
    add_fact(facts, collector, metric, nullptr, "list", FactStatus::NotAvailable,
             source);
  }
}

}  // namespace

NumaRuntimeCollector::NumaRuntimeCollector()
    : RuntimeCollectorBase("numa_runtime") {}

FactList NumaRuntimeCollector::run(const CollectionConfig& config,
                                   const RuntimeCollectionContext& context) const {
  FactList facts;
  const std::string collector = "numa_runtime";

  if (config.enabled(collector, "sample_window_ms")) {
    add_fact(facts, collector, "sample_window_ms", context.sample_window_ms, "ms",
             FactStatus::Ok, "runtime");
  }

  const auto policy = platform::linux::read_numa_policy();

  if (config.enabled(collector, "numa_available")) {
    add_fact(facts, collector, "numa_available", policy.available, "bool",
             FactStatus::Ok, "get_mempolicy()");
  }
  if (config.enabled(collector, "numa_policy_mode")) {
    if (policy.available && policy.mode != "unknown" && policy.mode != "unavailable") {
      add_fact(facts, collector, "numa_policy_mode", policy.mode, "enum",
               FactStatus::Ok, "get_mempolicy()");
    } else {
      add_fact(facts, collector, "numa_policy_mode", nullptr, "enum",
               FactStatus::NotAvailable, "get_mempolicy()");
    }
  }
  if (config.enabled(collector, "numa_policy_nodemask")) {
    if (policy.available && !policy.nodes.empty()) {
      add_fact(facts, collector, "numa_policy_nodemask",
               int_vector_to_json(policy.nodes), "list", FactStatus::Ok,
               "get_mempolicy()");
    } else {
      add_fact(facts, collector, "numa_policy_nodemask", nullptr, "list",
               FactStatus::NotAvailable, "get_mempolicy()");
    }
  }
  if (config.enabled(collector, "numa_preferred_node")) {
    if (policy.preferred_node) {
      add_fact(facts, collector, "numa_preferred_node", *policy.preferred_node, "count",
               FactStatus::Ok, "get_mempolicy()");
    } else {
      add_fact(facts, collector, "numa_preferred_node", nullptr, "count",
               FactStatus::NotAvailable, "get_mempolicy()");
    }
  }
  if (config.enabled(collector, "numa_interleave_node")) {
    if (policy.interleave_node) {
      add_fact(facts, collector, "numa_interleave_node", *policy.interleave_node,
               "count", FactStatus::Ok, "get_mempolicy(MPOL_F_NODE)");
    } else {
      add_fact(facts, collector, "numa_interleave_node", nullptr, "count",
               FactStatus::NotAvailable, "get_mempolicy(MPOL_F_NODE)");
    }
  }

  if (config.enabled(collector, "numa_mems_allowed")) {
    add_int_list_fact(facts, collector, "numa_mems_allowed",
                      platform::linux::read_numa_mems_allowed(),
                      "get_mempolicy(MPOL_F_MEMS_ALLOWED),/proc/self/status");
  }
  if (config.enabled(collector, "numa_run_node_mask")) {
    add_int_list_fact(facts, collector, "numa_run_node_mask",
                      platform::linux::read_numa_run_node_mask(),
                      "node*/cpumap,sched_getaffinity(0)");
  }
  if (config.enabled(collector, "numa_cpuset_mems_effective")) {
    add_int_list_fact(facts, collector, "numa_cpuset_mems_effective",
                      platform::linux::read_numa_cpuset_mems_effective(),
                      "cgroup:cpuset.mems.effective");
  }
  if (config.enabled(collector, "numa_balancing")) {
    const auto balancing = platform::linux::read_numa_balancing();
    if (balancing) {
      add_fact(facts, collector, "numa_balancing", *balancing, "bool", FactStatus::Ok,
               "/proc/sys/kernel/numa_balancing");
    } else {
      add_fact(facts, collector, "numa_balancing", nullptr, "bool",
               FactStatus::NotAvailable, "/proc/sys/kernel/numa_balancing");
    }
  }

  if (config.enabled(collector, "numa_node_memory_bytes")) {
    const auto nodes = platform::linux::read_numa_nodes();
    JsonValue table = JsonValue::object();
    for (const auto& node : nodes) {
      JsonValue row = JsonValue::object();
      if (node.memory.total_bytes >= 0) row["total_bytes"] = node.memory.total_bytes;
      if (node.memory.free_bytes >= 0) row["free_bytes"] = node.memory.free_bytes;
      if (node.memory.used_bytes >= 0) row["used_bytes"] = node.memory.used_bytes;
      if (node.memory.anon_hugepages_bytes >= 0) {
        row["anon_hugepages_bytes"] = node.memory.anon_hugepages_bytes;
      }
      if (!row.empty()) table["node" + std::to_string(node.node)] = std::move(row);
    }
    if (!table.empty()) {
      add_fact(facts, collector, "numa_node_memory_bytes", std::move(table), "table",
               FactStatus::Ok, "sysfs:/sys/devices/system/node/node*/meminfo");
    } else {
      add_fact(facts, collector, "numa_node_memory_bytes", nullptr, "table",
               FactStatus::NotAvailable,
               "sysfs:/sys/devices/system/node/node*/meminfo");
    }
  }

  if (config.enabled(collector, "numa_node_hugepages")) {
    const auto pools = platform::linux::read_numa_hugepage_pools();
    JsonValue table = JsonValue::object();
    for (const auto& pool : pools) {
      JsonValue row = JsonValue::object();
      if (pool.nr_hugepages >= 0) row["nr_hugepages"] = pool.nr_hugepages;
      if (pool.free_hugepages >= 0) row["free_hugepages"] = pool.free_hugepages;
      if (pool.resv_hugepages >= 0) row["resv_hugepages"] = pool.resv_hugepages;
      if (pool.surplus_hugepages >= 0) row["surplus_hugepages"] = pool.surplus_hugepages;
      if (row.empty()) continue;
      const std::string page_key =
          pool.page_size_kb >= 0 ? std::to_string(pool.page_size_kb) + "kB" : "unknown";
      table["node" + std::to_string(pool.node)][page_key] = std::move(row);
    }
    if (!table.empty()) {
      add_fact(facts, collector, "numa_node_hugepages", std::move(table), "table",
               FactStatus::Ok,
               "sysfs:/sys/devices/system/node/node*/hugepages/hugepages-*");
    } else {
      add_fact(facts, collector, "numa_node_hugepages", nullptr, "table",
               FactStatus::NotAvailable,
               "sysfs:/sys/devices/system/node/node*/hugepages/hugepages-*");
    }
  }

  if (config.enabled(collector, "numa_node_stats")) {
    const auto stats = platform::linux::read_numa_node_stats();
    JsonValue table = JsonValue::object();
    for (const auto& [node, values] : stats) {
      JsonValue row = JsonValue::object();
      for (const auto& [key, value] : values) row[key] = value;
      table["node" + std::to_string(node)] = std::move(row);
    }
    if (!table.empty()) {
      add_fact(facts, collector, "numa_node_stats", std::move(table), "table",
               FactStatus::Ok, "sysfs:/sys/devices/system/node/node*/numastat");
    } else {
      add_fact(facts, collector, "numa_node_stats", nullptr, "table",
               FactStatus::NotAvailable,
               "sysfs:/sys/devices/system/node/node*/numastat");
    }
  }

  if (config.enabled(collector, "process_numa_maps")) {
    const auto pages = platform::linux::read_process_numa_maps_pages();
    if (pages) {
      const long page_bytes = sysconf(_SC_PAGESIZE);
      JsonValue table = JsonValue::object();
      for (const auto& [node, count] : *pages) {
        JsonValue row = JsonValue::object();
        row["pages"] = count;
        if (page_bytes > 0) row["bytes"] = count * page_bytes;
        table["node" + std::to_string(node)] = std::move(row);
      }
      add_fact(facts, collector, "process_numa_maps", std::move(table), "table",
               FactStatus::Ok, "procfs:/proc/self/numa_maps");
    } else {
      add_fact(facts, collector, "process_numa_maps", nullptr, "table",
               FactStatus::NotAvailable, "procfs:/proc/self/numa_maps");
    }
  }

  if (config.enabled(collector, "numa_weighted_interleave_weights")) {
    const auto weights = platform::linux::read_numa_weighted_interleave_weights();
    JsonValue table = JsonValue::object();
    if (weights) {
      for (const auto& [node, weight] : *weights) {
        table["node" + std::to_string(node)] = weight;
      }
    }
    if (!table.empty()) {
      add_fact(facts, collector, "numa_weighted_interleave_weights", std::move(table),
               "table", FactStatus::Ok,
               "sysfs:/sys/kernel/mm/mempolicy/weighted_interleave/node*");
    } else {
      add_fact(facts, collector, "numa_weighted_interleave_weights", nullptr, "table",
               FactStatus::NotAvailable,
               "sysfs:/sys/kernel/mm/mempolicy/weighted_interleave/node*");
    }
  }

  return facts;
}

}  // namespace hwpersonal
