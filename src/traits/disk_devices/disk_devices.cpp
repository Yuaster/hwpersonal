#include "hwpersonal/traits_parts.hpp"
#include "hwpersonal/utils/disk_summary.hpp"

#include <string>

namespace hwpersonal::traits {

void append_disk_devices(const FactLayer& facts, JsonValue& out) {
  const auto* devices = trait_fact_value(facts, "disk_devices.devices");
  if (devices == nullptr || !devices->is_array() || devices->empty()) return;

  const auto summary = utils::summarize_disk_devices(devices);
  if (summary.device_count == 0) return;

  JsonValue result = JsonValue::object();
  result["device_count"] = summary.device_count;
  result["disk_count"] = summary.disk_count;
  result["partition_count"] = summary.partition_count;
  result["dm_count"] = summary.dm_count;
  result["md_count"] = summary.md_count;
  result["total_capacity_bytes"] = summary.total_capacity_bytes;
  result["dm_capacity_bytes"] = summary.dm_capacity_bytes;
  result["md_capacity_bytes"] = summary.md_capacity_bytes;
  result["rotational_disk_count"] = summary.rotational_disk_count;
  result["non_rotational_disk_count"] = summary.non_rotational_disk_count;
  result["nvme_disk_count"] = summary.nvme_disk_count;
  if (summary.min_disk_capacity_bytes >= 0) {
    result["min_disk_capacity_bytes"] = summary.min_disk_capacity_bytes;
    result["max_disk_capacity_bytes"] = summary.max_disk_capacity_bytes;
  }
  JsonValue transports = JsonValue::object();
  for (const auto& [name, count] : summary.transport_counts) {
    transports[name] = count;
  }
  result["transport_counts"] = std::move(transports);
  result["numa_node_count"] = static_cast<int>(summary.numa_nodes.size());
  out["disk_devices"] = std::move(result);
}

}  // namespace hwpersonal::traits
