/*
 * NUMA node enumeration adapted from hwloc 2.16.0 list_sysfsnode() in
 * hwloc/topology-linux.c (BSD-3-Clause).
 * See docs/licenses/hwloc-COPYING.
 */

#include "hwpersonal/collectors.hpp"

#include <algorithm>
#include <cstdlib>

#include "hwpersonal/platform/linux/sysfs.hpp"

namespace hwpersonal {
namespace {

JsonValue ints(const std::vector<int>& values) {
  JsonValue out = JsonValue::array();
  for (int value : values) {
    out.push_back(value);
  }
  return out;
}

std::vector<int> read_numa_nodes() {
  // hwloc first reads /sys/devices/system/node/online; if that is missing it
  // scans /sys/devices/system/node for node<N> entries.
  auto nodes = platform::linux::read_path_as_cpulist("/sys/devices/system/node/online");
  if (!nodes.empty()) {
    return nodes;
  }

  for (const auto& entry : platform::linux::list_directory("/sys/devices/system/node")) {
    if (entry.rfind("node", 0) != 0) {
      continue;
    }
    const char* name = entry.c_str() + 4;
    char* end = nullptr;
    const unsigned long node = std::strtoul(name, &end, 0);
    if (end == name) {
      continue;
    }
    nodes.push_back(static_cast<int>(node));
  }
  std::sort(nodes.begin(), nodes.end());
  nodes.erase(std::unique(nodes.begin(), nodes.end()), nodes.end());
  return nodes;
}

}  // namespace

FactList collect_numa(const CollectionConfig& config) {
  FactList facts;
  JsonValue membership = JsonValue::object();

  for (int node : read_numa_nodes()) {
    const std::string entry = "node" + std::to_string(node);
    const auto cpus_text = platform::linux::read_text_file(
        "/sys/devices/system/node/" + entry + "/cpulist");
    if (!cpus_text) {
      continue;
    }
    // Keep memory-only nodes: hwloc enumerates all online NUMA nodes even
    // when their cpulist is empty.
    membership[entry] = ints(platform::linux::parse_cpu_list(*cpus_text));
  }

  if (config.enabled("numa", "numa_node_count")) {
    if (!membership.empty()) {
      add_fact(facts, "numa", "numa_node_count", static_cast<int>(membership.size()), "count",
               FactStatus::Ok, "sysfs:/sys/devices/system/node");
    } else {
      add_fact(facts, "numa", "numa_node_count", nullptr, "count", FactStatus::NotAvailable,
               "sysfs:/sys/devices/system/node");
    }
  }

  if (config.enabled("numa", "numa_cpu_membership")) {
    if (!membership.empty()) {
      add_fact(facts, "numa", "numa_cpu_membership", std::move(membership), "table",
               FactStatus::Ok, "sysfs:/sys/devices/system/node/node*/cpulist");
    } else {
      add_fact(facts, "numa", "numa_cpu_membership", nullptr, "table", FactStatus::NotAvailable,
               "sysfs:/sys/devices/system/node/node*/cpulist");
    }
  }

  return facts;
}

}  // namespace hwpersonal
