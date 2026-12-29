#include "hwpersonal/traits_parts.hpp"

#include <limits>
#include <map>
#include <set>
#include <string>

namespace hwpersonal::traits {

void append_disk_devices(const FactLayer& facts, JsonValue& out) {
  const auto* devices = trait_fact_value(facts, "disk_devices.devices");
  if (devices == nullptr || !devices->is_array() || devices->empty()) return;

  int device_count = 0;
  int disk_count = 0;
  int partition_count = 0;
  int rotational_disk_count = 0;
  int non_rotational_disk_count = 0;
  int nvme_disk_count = 0;
  long long total_capacity_bytes = 0;
  long long min_capacity = std::numeric_limits<long long>::max();
  long long max_capacity = 0;
  std::map<std::string, int> transport_counts;
  std::set<int> numa_nodes;

  for (const auto& row : *devices) {
    if (!row.is_object()) continue;
    ++device_count;
    const auto type_it = row.find("device_type");
    const std::string device_type =
        type_it != row.end() && type_it->is_string() ? type_it->get<std::string>()
                                                      : std::string();
    if (device_type == "partition") {
      ++partition_count;
      continue;
    }
    ++disk_count;
    const auto capacity_it = row.find("capacity_bytes");
    if (capacity_it != row.end() && capacity_it->is_number_integer()) {
      const long long capacity = capacity_it->get<long long>();
      total_capacity_bytes += capacity;
      min_capacity = std::min(min_capacity, capacity);
      max_capacity = std::max(max_capacity, capacity);
    }
    const auto rotational_it = row.find("rotational");
    if (rotational_it != row.end() && rotational_it->is_boolean()) {
      if (rotational_it->get<bool>()) {
        ++rotational_disk_count;
      } else {
        ++non_rotational_disk_count;
      }
    }
    const auto transport_it = row.find("transport");
    if (transport_it != row.end() && transport_it->is_string()) {
      const std::string transport = transport_it->get<std::string>();
      ++transport_counts[transport];
      if (transport == "nvme") ++nvme_disk_count;
    }
    const auto numa_it = row.find("numa_node");
    if (numa_it != row.end() && numa_it->is_number_integer()) {
      numa_nodes.insert(numa_it->get<int>());
    }
  }

  JsonValue summary = JsonValue::object();
  summary["device_count"] = device_count;
  summary["disk_count"] = disk_count;
  summary["partition_count"] = partition_count;
  summary["total_capacity_bytes"] = total_capacity_bytes;
  summary["rotational_disk_count"] = rotational_disk_count;
  summary["non_rotational_disk_count"] = non_rotational_disk_count;
  summary["nvme_disk_count"] = nvme_disk_count;
  if (min_capacity != std::numeric_limits<long long>::max()) {
    summary["min_disk_capacity_bytes"] = min_capacity;
    summary["max_disk_capacity_bytes"] = max_capacity;
  }
  JsonValue transports = JsonValue::object();
  for (const auto& [name, count] : transport_counts) transports[name] = count;
  summary["transport_counts"] = std::move(transports);
  summary["numa_node_count"] = static_cast<int>(numa_nodes.size());
  out["disk_devices"] = std::move(summary);
}

}  // namespace hwpersonal::traits
