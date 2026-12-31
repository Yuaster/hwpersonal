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
  int dm_count = 0;
  int md_count = 0;
  int rotational_disk_count = 0;
  int non_rotational_disk_count = 0;
  int nvme_disk_count = 0;
  long long total_capacity_bytes = 0;
  long long dm_capacity_bytes = 0;
  long long md_capacity_bytes = 0;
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
    if (device_type == "dm" || device_type == "md") {
      if (device_type == "dm") {
        ++dm_count;
      } else {
        ++md_count;
      }
      if (const auto capacity_it = row.find("capacity_bytes");
          capacity_it != row.end() && capacity_it->is_number_integer()) {
        if (device_type == "dm") {
          dm_capacity_bytes += capacity_it->get<long long>();
        } else {
          md_capacity_bytes += capacity_it->get<long long>();
        }
      }
      continue;
    }
    if (device_type != "disk") continue;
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
    const auto controller_it = row.find("controller");
    const bool has_nvme_controller =
        controller_it != row.end() && controller_it->is_string() &&
        controller_it->get<std::string>().rfind("nvme", 0) == 0;
    if (transport_it != row.end() && transport_it->is_string()) {
      const std::string transport = transport_it->get<std::string>();
      ++transport_counts[transport];
      if (transport == "nvme" || has_nvme_controller) ++nvme_disk_count;
    } else if (has_nvme_controller) {
      ++nvme_disk_count;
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
  summary["dm_count"] = dm_count;
  summary["md_count"] = md_count;
  summary["total_capacity_bytes"] = total_capacity_bytes;
  summary["dm_capacity_bytes"] = dm_capacity_bytes;
  summary["md_capacity_bytes"] = md_capacity_bytes;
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
