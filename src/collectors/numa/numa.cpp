/*
 * NUMA node enumeration, distance matrix and node memory capacity adapted
 * from hwloc 2.16.0 list_sysfsnode() in hwloc/topology-linux.c
 * (BSD-3-Clause; see docs/licenses/hwloc-COPYING), with node memory/policy
 * parsing helpers further aligned with numactl/numactl libnuma (LGPL-2.1;
 * see docs/licenses/numactl-LICENSE.LGPL2.1 and docs/sources.md).
 */

#include "hwpersonal/collectors.hpp"

#include <string>
#include <utility>

#include "hwpersonal/platform/linux/numa.hpp"
#include "hwpersonal/utils/json_helpers.hpp"

namespace hwpersonal {

NumaCollector::NumaCollector() : CollectorBase("numa") {}

FactList NumaCollector::run(const CollectionConfig& config) const {
  FactList facts;
  JsonValue membership = JsonValue::object();
  JsonValue distances = JsonValue::object();
  JsonValue memory_totals_kb = JsonValue::object();
  JsonValue memory_totals_bytes = JsonValue::object();
  JsonValue cpu_to_node = JsonValue::object();
  JsonValue node_details = JsonValue::array();

  const auto online_nodes = platform::linux::read_numa_online_nodes();
  const auto possible_nodes = platform::linux::read_numa_possible_nodes();
  const auto nodes = platform::linux::read_numa_nodes();

  for (const auto& info : nodes) {
    const std::string entry = "node" + std::to_string(info.node);
    membership[entry] = int_vector_to_json(info.cpus);

    JsonValue details = JsonValue::object();
    details["node"] = info.node;
    details["cpus"] = int_vector_to_json(info.cpus);
    details["cpu_count"] = static_cast<int>(info.cpus.size());
    if (!info.distance.empty()) {
      distances[entry] = int_vector_to_json(info.distance);
      details["distance"] = int_vector_to_json(info.distance);
    }
    if (info.memory.total_bytes >= 0) {
      const long long total_kb = info.memory.total_bytes / 1024LL;
      memory_totals_kb[entry] = total_kb;
      memory_totals_bytes[entry] = info.memory.total_bytes;
      details["memory_total_kb"] = total_kb;
      details["memory_total_bytes"] = info.memory.total_bytes;
    }
    for (int cpu : info.cpus) {
      cpu_to_node["cpu" + std::to_string(cpu)] = info.node;
    }
    node_details.push_back(std::move(details));
  }

  if (config.enabled("numa", "numa_node_count")) {
    if (!membership.empty()) {
      add_fact(facts, "numa", "numa_node_count", static_cast<int>(membership.size()),
               "count", FactStatus::Ok, "sysfs:/sys/devices/system/node");
    } else {
      add_fact(facts, "numa", "numa_node_count", nullptr, "count",
               FactStatus::NotAvailable, "sysfs:/sys/devices/system/node");
    }
  }

  if (config.enabled("numa", "numa_cpu_membership")) {
    if (!membership.empty()) {
      add_fact(facts, "numa", "numa_cpu_membership", std::move(membership), "table",
               FactStatus::Ok, "sysfs:/sys/devices/system/node/node*/cpulist");
    } else {
      add_fact(facts, "numa", "numa_cpu_membership", nullptr, "table",
               FactStatus::NotAvailable,
               "sysfs:/sys/devices/system/node/node*/cpulist");
    }
  }

  if (config.enabled("numa", "numa_cpu_to_node")) {
    if (!cpu_to_node.empty()) {
      add_fact(facts, "numa", "numa_cpu_to_node", std::move(cpu_to_node), "table",
               FactStatus::Ok,
               "sysfs:/sys/devices/system/node/node*/{cpumap,cpulist}");
    } else {
      add_fact(facts, "numa", "numa_cpu_to_node", nullptr, "table",
               FactStatus::NotAvailable,
               "sysfs:/sys/devices/system/node/node*/{cpumap,cpulist}");
    }
  }

  if (config.enabled("numa", "numa_online_nodes")) {
    add_fact(facts, "numa", "numa_online_nodes", int_vector_to_json(online_nodes),
             "list",
             online_nodes.empty() ? FactStatus::NotAvailable : FactStatus::Ok,
             "sysfs:/sys/devices/system/node/online");
  }
  if (config.enabled("numa", "numa_possible_nodes")) {
    add_fact(facts, "numa", "numa_possible_nodes", int_vector_to_json(possible_nodes),
             "list",
             possible_nodes.empty() ? FactStatus::NotAvailable : FactStatus::Ok,
             "sysfs:/sys/devices/system/node/possible");
  }
  const bool has_distances = !distances.empty();
  const bool has_memory_totals = !memory_totals_kb.empty();
  if (config.enabled("numa", "numa_distance_matrix")) {
    add_fact(facts, "numa", "numa_distance_matrix", std::move(distances), "table",
             has_distances ? FactStatus::Ok : FactStatus::NotAvailable,
             "sysfs:/sys/devices/system/node/node*/distance");
  }
  if (config.enabled("numa", "numa_memory_total_kb")) {
    add_fact(facts, "numa", "numa_memory_total_kb", std::move(memory_totals_kb), "kb",
             has_memory_totals ? FactStatus::Ok : FactStatus::NotAvailable,
             "sysfs:/sys/devices/system/node/node*/meminfo");
  }
  if (config.enabled("numa", "numa_memory_total_bytes")) {
    add_fact(facts, "numa", "numa_memory_total_bytes",
             std::move(memory_totals_bytes), "bytes",
             has_memory_totals ? FactStatus::Ok : FactStatus::NotAvailable,
             "sysfs:/sys/devices/system/node/node*/meminfo");
  }
  if (config.enabled("numa", "numa_node_details")) {
    add_fact(facts, "numa", "numa_node_details", std::move(node_details), "table",
             online_nodes.empty() ? FactStatus::NotAvailable : FactStatus::Ok,
             "sysfs:/sys/devices/system/node/node*");
  }

  return facts;
}

}  // namespace hwpersonal
