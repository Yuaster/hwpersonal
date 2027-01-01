/*
 * Static block-device facts. Device enumeration and attribute discovery follow
 * the Linux sysfs interfaces used by prometheus/node_exporter diskstats
 * collector (Apache-2.0; see docs/licenses/node-exporter-LICENSE and
 * docs/sources.md).
 */

#include "hwpersonal/collectors.hpp"

#include <string>
#include <vector>

#include "hwpersonal/utils/json_helpers.hpp"
#include "hwpersonal/platform/api.hpp"
#include "hwpersonal/platform/linux_capabilities.hpp"

namespace hwpersonal {
namespace {

JsonValue optional_number(const std::optional<long long>& value) {
  return value ? JsonValue(*value) : JsonValue(nullptr);
}

JsonValue optional_int(const std::optional<int>& value) {
  return value ? JsonValue(*value) : JsonValue(nullptr);
}

JsonValue optional_bool(const std::optional<bool>& value) {
  return value ? JsonValue(*value) : JsonValue(nullptr);
}

JsonValue optional_string(const std::optional<std::string>& value) {
  return value ? JsonValue(*value) : JsonValue(nullptr);
}

JsonValue device_to_json(const platform::BlockDeviceInfo& device) {
  JsonValue row = JsonValue::object();
  row["name"] = device.name;
  row["path"] = device.path;
  row["device_type"] = device.device_type;
  row["parent"] = device.parent.empty() ? JsonValue(nullptr) : JsonValue(device.parent);
  row["major"] = device.major;
  row["minor"] = device.minor;
  if (device.partition_number >= 0) row["partition_number"] = device.partition_number;
  row["capacity_bytes"] = optional_number(device.capacity_bytes);
  row["logical_block_size"] = optional_number(device.logical_block_size);
  row["physical_block_size"] = optional_number(device.physical_block_size);
  row["minimum_io_size"] = optional_number(device.minimum_io_size);
  row["optimal_io_size"] = optional_number(device.optimal_io_size);
  row["rotational"] = optional_bool(device.rotational);
  row["transport"] = device.transport.empty() ? JsonValue(nullptr) : JsonValue(device.transport);
  row["controller"] = device.controller.empty() ? JsonValue(nullptr) : JsonValue(device.controller);
  row["model"] = device.model.empty() ? JsonValue(nullptr) : JsonValue(device.model);
  row["vendor"] = device.vendor.empty() ? JsonValue(nullptr) : JsonValue(device.vendor);
  row["serial"] = device.serial.empty() ? JsonValue(nullptr) : JsonValue(device.serial);
  row["wwid"] = device.wwid.empty() ? JsonValue(nullptr) : JsonValue(device.wwid);
  row["firmware_revision"] =
      device.firmware_revision.empty() ? JsonValue(nullptr) : JsonValue(device.firmware_revision);
  row["discard_max_bytes"] = optional_number(device.discard_max_bytes);
  row["discard_granularity"] = optional_number(device.discard_granularity);
  row["read_ahead_kb"] = optional_number(device.read_ahead_kb);
  row["nr_requests"] = optional_number(device.nr_requests);
  row["scheduler"] = optional_string(device.scheduler);
  row["write_cache"] = optional_string(device.write_cache);
  row["io_poll"] = optional_bool(device.io_poll);
  row["zoned"] = optional_string(device.zoned);
  row["chunk_sectors"] = optional_number(device.chunk_sectors);
  row["pci_address"] =
      device.pci_address.empty() ? JsonValue(nullptr) : JsonValue(device.pci_address);
  row["numa_node"] = optional_int(device.numa_node);
  row["pcie_link_speed"] = optional_string(device.pcie_link_speed);
  row["pcie_link_width"] = optional_int(device.pcie_link_width);
  JsonValue backing = JsonValue::array();
  for (const auto& item : device.backing_devices) backing.push_back(item);
  row["backing_devices"] = std::move(backing);
  JsonValue partitions = JsonValue::array();
  for (const auto& item : device.partitions) partitions.push_back(item);
  row["partitions"] = std::move(partitions);
  return row;
}

}  // namespace

DiskDevicesCollector::DiskDevicesCollector() : CollectorBase("disk_devices") {}

FactList DiskDevicesCollector::run(const CollectionConfig& config) const {
  FactList facts;
  if (!config.enabled("disk_devices", "device_count") &&
      !config.enabled("disk_devices", "devices") &&
      !config.enabled("disk_devices", "device_mapping")) {
    return facts;
  }
  const auto devices = platform::read_block_devices();
  const char* source = "sysfs:/sys/block,sysfs:/sys/class/block,sysfs:/sys/bus/pci";

  if (config.enabled("disk_devices", "device_count")) {
    if (!devices.empty()) {
      add_fact(facts, "disk_devices", "device_count", static_cast<int>(devices.size()),
               "count", FactStatus::Ok, source);
    } else {
      add_fact(facts, "disk_devices", "device_count", nullptr, "count",
               FactStatus::NotAvailable, source);
    }
  }

  if (config.enabled("disk_devices", "devices")) {
    if (!devices.empty()) {
      JsonValue rows = JsonValue::array();
      for (const auto& device : devices) rows.push_back(device_to_json(device));
      add_fact(facts, "disk_devices", "devices", std::move(rows), "table", FactStatus::Ok,
               source);
    } else {
      add_fact(facts, "disk_devices", "devices", nullptr, "table",
               FactStatus::NotAvailable, source);
    }
  }

  if (config.enabled("disk_devices", "device_mapping")) {
    if (!devices.empty()) {
      JsonValue rows = JsonValue::array();
      for (const auto& device : devices) {
        if (device.parent.empty() && device.backing_devices.empty() &&
            device.partitions.empty()) {
          continue;
        }
        JsonValue row = JsonValue::object();
        row["device"] = device.name;
        row["device_type"] = device.device_type;
        row["parent"] =
            device.parent.empty() ? JsonValue(nullptr) : JsonValue(device.parent);
        JsonValue backing = JsonValue::array();
        for (const auto& item : device.backing_devices) backing.push_back(item);
        row["backing_devices"] = std::move(backing);
        JsonValue partitions = JsonValue::array();
        for (const auto& item : device.partitions) partitions.push_back(item);
        row["partitions"] = std::move(partitions);
        rows.push_back(std::move(row));
      }
      if (!rows.empty()) {
        add_fact(facts, "disk_devices", "device_mapping", std::move(rows), "table",
                 FactStatus::Ok, source);
      } else {
        add_fact(facts, "disk_devices", "device_mapping", nullptr, "table",
                 FactStatus::NotAvailable, source);
      }
    } else {
      add_fact(facts, "disk_devices", "device_mapping", nullptr, "table",
               FactStatus::NotAvailable, source);
    }
  }
  return facts;
}

}  // namespace hwpersonal
