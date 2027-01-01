#include "hwpersonal/utils/disk_summary.hpp"

#include <algorithm>
#include <string>

namespace hwpersonal::utils {

DiskDeviceSummary summarize_disk_devices(const JsonValue* devices) {
  DiskDeviceSummary summary;
  if (devices == nullptr || !devices->is_array()) return summary;

  for (const auto& row : *devices) {
    if (!row.is_object()) continue;
    ++summary.device_count;
    const auto type_it = row.find("device_type");
    const std::string device_type =
        type_it != row.end() && type_it->is_string() ? type_it->get<std::string>()
                                                      : std::string();
    if (device_type == "partition") {
      ++summary.partition_count;
      continue;
    }
    if (device_type == "dm" || device_type == "md") {
      if (device_type == "dm") {
        ++summary.dm_count;
      } else {
        ++summary.md_count;
      }
      if (const auto capacity_it = row.find("capacity_bytes");
          capacity_it != row.end() && capacity_it->is_number_integer()) {
        if (device_type == "dm") {
          summary.dm_capacity_bytes += capacity_it->get<long long>();
        } else {
          summary.md_capacity_bytes += capacity_it->get<long long>();
        }
      }
      continue;
    }
    if (device_type != "disk") continue;

    ++summary.disk_count;
    if (const auto capacity_it = row.find("capacity_bytes");
        capacity_it != row.end() && capacity_it->is_number_integer()) {
      const long long capacity = capacity_it->get<long long>();
      summary.total_capacity_bytes += capacity;
      summary.min_disk_capacity_bytes =
          summary.min_disk_capacity_bytes < 0
              ? capacity
              : std::min(summary.min_disk_capacity_bytes, capacity);
      summary.max_disk_capacity_bytes =
          std::max(summary.max_disk_capacity_bytes, capacity);
    }
    if (const auto rotational_it = row.find("rotational");
        rotational_it != row.end() && rotational_it->is_boolean()) {
      if (rotational_it->get<bool>()) {
        ++summary.rotational_disk_count;
      } else {
        ++summary.non_rotational_disk_count;
      }
    }
    const auto transport_it = row.find("transport");
    const auto controller_it = row.find("controller");
    const bool has_nvme_controller =
        controller_it != row.end() && controller_it->is_string() &&
        controller_it->get<std::string>().rfind("nvme", 0) == 0;
    if (transport_it != row.end() && transport_it->is_string()) {
      const std::string transport = transport_it->get<std::string>();
      ++summary.transport_counts[transport];
      if (transport == "nvme" || has_nvme_controller) ++summary.nvme_disk_count;
    } else if (has_nvme_controller) {
      ++summary.nvme_disk_count;
    }
    if (const auto numa_it = row.find("numa_node");
        numa_it != row.end() && numa_it->is_number_integer()) {
      summary.numa_nodes.insert(numa_it->get<int>());
    }
  }
  return summary;
}

}  // namespace hwpersonal::utils
