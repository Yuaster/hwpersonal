/*
 * NUMA node enumeration, distance matrix and node memory capacity adapted
 * from hwloc 2.16.0 list_sysfsnode() in hwloc/topology-linux.c
 * (BSD-3-Clause). See docs/licenses/hwloc-COPYING.
 */

#include "hwpersonal/collectors.hpp"

#include <algorithm>
#include <cstdlib>
#include <sstream>
#include <string>

#include "hwpersonal/platform/linux/sysfs.hpp"
#include "hwpersonal/utils/json_helpers.hpp"

namespace hwpersonal {
namespace {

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

std::vector<int> parse_distance_row(const std::string& text) {
  std::vector<int> values;
  std::istringstream in(text);
  long long value = 0;
  while (in >> value) {
    values.push_back(static_cast<int>(value));
  }
  return values;
}

std::optional<long long> read_node_mem_total_kb(int node) {
  const std::string path =
      "/sys/devices/system/node/node" + std::to_string(node) + "/meminfo";
  const auto text = platform::linux::read_text_file(path);
  if (!text) {
    return std::nullopt;
  }
  std::istringstream in(*text);
  std::string line;
  while (std::getline(in, line)) {
    const auto pos = line.find("MemTotal:");
    if (pos == std::string::npos) {
      continue;
    }
    std::istringstream value_stream(line.substr(pos + 9));
    long long kb = 0;
    if (value_stream >> kb) {
      return kb;
    }
  }
  return std::nullopt;
}

}  // namespace

NumaCollector::NumaCollector() : CollectorBase("numa") {}

FactList NumaCollector::run(const CollectionConfig& config) const {
  FactList facts;
  JsonValue membership = JsonValue::object();
  JsonValue distances = JsonValue::object();
  JsonValue memory_totals = JsonValue::object();
  JsonValue node_details = JsonValue::array();

  const auto online_nodes = read_numa_nodes();
  const auto possible_nodes =
      platform::linux::read_path_as_cpulist("/sys/devices/system/node/possible");

  for (int node : online_nodes) {
    const std::string entry = "node" + std::to_string(node);
    const auto cpus_text = platform::linux::read_text_file(
        "/sys/devices/system/node/" + entry + "/cpulist");
    if (!cpus_text) {
      continue;
    }
    // Keep memory-only nodes: hwloc enumerates all online NUMA nodes even
    // when their cpulist is empty.
    const std::vector<int> cpus = platform::linux::parse_cpu_list(*cpus_text);
    membership[entry] = int_vector_to_json(cpus);

    JsonValue details = JsonValue::object();
    details["node"] = node;
    details["cpus"] = int_vector_to_json(cpus);

    if (const auto distance_text = platform::linux::read_text_file(
            "/sys/devices/system/node/" + entry + "/distance")) {
      const auto row = parse_distance_row(*distance_text);
      if (!row.empty()) {
        distances[entry] = int_vector_to_json(row);
        details["distance"] = int_vector_to_json(row);
      }
    }
    if (const auto memory_kb = read_node_mem_total_kb(node)) {
      memory_totals[entry] = *memory_kb;
      details["memory_total_kb"] = *memory_kb;
    }
    node_details.push_back(std::move(details));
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

  if (config.enabled("numa", "numa_online_nodes")) {
    add_fact(facts, "numa", "numa_online_nodes", int_vector_to_json(online_nodes), "list",
             online_nodes.empty() ? FactStatus::NotAvailable : FactStatus::Ok,
             "sysfs:/sys/devices/system/node/online");
  }
  if (config.enabled("numa", "numa_possible_nodes")) {
    add_fact(facts, "numa", "numa_possible_nodes", int_vector_to_json(possible_nodes), "list",
             possible_nodes.empty() ? FactStatus::NotAvailable : FactStatus::Ok,
             "sysfs:/sys/devices/system/node/possible");
  }
  const bool has_distances = !distances.empty();
  const bool has_memory_totals = !memory_totals.empty();
  if (config.enabled("numa", "numa_distance_matrix")) {
    add_fact(facts, "numa", "numa_distance_matrix", std::move(distances), "table",
             has_distances ? FactStatus::Ok : FactStatus::NotAvailable,
             "sysfs:/sys/devices/system/node/node*/distance");
  }
  if (config.enabled("numa", "numa_memory_total_kb")) {
    add_fact(facts, "numa", "numa_memory_total_kb", std::move(memory_totals), "kb",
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
