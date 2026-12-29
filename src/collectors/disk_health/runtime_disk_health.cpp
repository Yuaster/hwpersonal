/*
 * Runtime disk health facts. The smartctl JSON mapping follows
 * prometheus-community/smartctl_exporter (Apache-2.0) and smartmontools
 * `smartctl --json` output. smartctl is treated as an optional external
 * tool: when it is unavailable or lacks permission the collector reports an
 * unavailable row instead of failing the whole collection.
 */

#include "hwpersonal/runtime_collectors.hpp"

#include <string>
#include <utility>
#include <vector>

#include "hwpersonal/platform/linux/storage.hpp"
#include "hwpersonal/platform/linux/sysfs.hpp"

namespace hwpersonal {
namespace {

std::optional<double> json_number(const JsonValue& object, const char* key) {
  if (!object.is_object()) return std::nullopt;
  const auto it = object.find(key);
  if (it == object.end()) return std::nullopt;
  if (it->is_number()) return it->get<double>();
  if (it->is_number_integer()) return static_cast<double>(it->get<long long>());
  if (it->is_number_unsigned()) return static_cast<double>(it->get<unsigned long long>());
  if (it->is_string()) {
    try {
      size_t used = 0;
      const double value = std::stod(it->get<std::string>(), &used);
      if (used > 0) return value;
    } catch (...) {
      return std::nullopt;
    }
  }
  return std::nullopt;
}

std::optional<bool> json_bool(const JsonValue& object, const char* key) {
  if (!object.is_object()) return std::nullopt;
  const auto it = object.find(key);
  if (it == object.end() || !it->is_boolean()) return std::nullopt;
  return it->get<bool>();
}

const JsonValue* json_object(const JsonValue& object, const char* key) {
  if (!object.is_object()) return nullptr;
  const auto it = object.find(key);
  if (it == object.end() || !it->is_object()) return nullptr;
  return &*it;
}

const JsonValue* json_array(const JsonValue& object, const char* key) {
  if (!object.is_object()) return nullptr;
  const auto it = object.find(key);
  if (it == object.end() || !it->is_array()) return nullptr;
  return &*it;
}

void put_optional(JsonValue& row, const char* key, const std::optional<double>& value) {
  if (value) row[key] = *value;
}

void parse_nvme_log(const JsonValue& root, JsonValue& row) {
  const auto* log = json_object(root, "nvme_smart_health_information_log");
  if (log == nullptr) return;
  row["nvme_smart_health_information_log"] = *log;
  put_optional(row, "critical_warning", json_number(*log, "critical_warning"));
  put_optional(row, "available_spare_percent", json_number(*log, "available_spare"));
  put_optional(row, "available_spare_threshold_percent",
               json_number(*log, "available_spare_threshold"));
  put_optional(row, "percentage_used", json_number(*log, "percentage_used"));
  put_optional(row, "data_units_read", json_number(*log, "data_units_read"));
  put_optional(row, "data_units_written", json_number(*log, "data_units_written"));
  put_optional(row, "host_read_commands", json_number(*log, "host_read_commands"));
  put_optional(row, "host_write_commands", json_number(*log, "host_write_commands"));
  put_optional(row, "controller_busy_time_minutes",
               json_number(*log, "controller_busy_time"));
  put_optional(row, "power_cycles", json_number(*log, "power_cycles"));
  put_optional(row, "power_on_hours", json_number(*log, "power_on_hours"));
  put_optional(row, "unsafe_shutdowns", json_number(*log, "unsafe_shutdowns"));
  put_optional(row, "media_errors", json_number(*log, "media_errors"));
  put_optional(row, "num_err_log_entries", json_number(*log, "num_err_log_entries"));
  put_optional(row, "warning_temp_time_minutes",
               json_number(*log, "warning_temp_time"));
  put_optional(row, "critical_comp_time_minutes",
               json_number(*log, "critical_comp_time"));
}

void parse_ata_attributes(const JsonValue& root, JsonValue& row) {
  const auto* attributes = json_object(root, "ata_smart_attributes");
  const auto* table = attributes ? json_array(*attributes, "table") : nullptr;
  if (table == nullptr) return;
  for (const auto& item : *table) {
    if (!item.is_object()) continue;
    const auto name_it = item.find("name");
    if (name_it == item.end() || !name_it->is_string()) continue;
    const std::string name = name_it->get<std::string>();
    const auto* raw = json_object(item, "raw");
    if (raw == nullptr) continue;
    const auto value = json_number(*raw, "value");
    if (!value) continue;
    if (name == "Reallocated_Sector_Ct") {
      row["reallocated_sector_count"] = *value;
    } else if (name == "Current_Pending_Sector") {
      row["current_pending_sector_count"] = *value;
    } else if (name == "Offline_Uncorrectable") {
      row["offline_uncorrectable_sector_count"] = *value;
    } else if (name == "Wear_Leveling_Count") {
      row["wear_leveling_count"] = *value;
    } else if (name == "Media_Wearout_Indicator") {
      row["media_wearout_indicator"] = *value;
    } else if (name == "Total_LBAs_Written") {
      row["total_lba_written"] = *value;
    }
  }
}

JsonValue probe_device(const platform::linux::BlockDeviceInfo& device,
                       const std::string& smartctl_path) {
  JsonValue row = JsonValue::object();
  row["available"] = false;
  row["probe_tool"] = "smartctl";
  if (smartctl_path.empty()) {
    row["reason"] = "smartctl not found";
    return row;
  }
  if (!platform::linux::path_exists(device.path)) {
    row["reason"] = "device node missing";
    return row;
  }
  const auto output =
      platform::linux::run_command_capture({smartctl_path, "--json", "-a", device.path});
  if (!output || output->empty()) {
    row["reason"] = "smartctl failed";
    return row;
  }
  JsonValue parsed;
  try {
    parsed = JsonValue::parse(*output);
  } catch (const JsonValue::exception&) {
    row["reason"] = "invalid smartctl JSON";
    return row;
  }
  if (!parsed.is_object()) {
    row["reason"] = "invalid smartctl JSON";
    return row;
  }
  const bool has_health_data =
      json_object(parsed, "smart_status") != nullptr ||
      json_object(parsed, "nvme_smart_health_information_log") != nullptr ||
      json_object(parsed, "ata_smart_attributes") != nullptr ||
      json_object(parsed, "temperature") != nullptr ||
      json_object(parsed, "power_on_time") != nullptr;
  row["available"] = has_health_data;
  if (!has_health_data) {
    row["reason"] = "smartctl returned no health data";
    return row;
  }
  const auto* smart_status = json_object(parsed, "smart_status");
  if (smart_status != nullptr) {
    if (const auto passed = json_bool(*smart_status, "passed")) {
      row["smart_passed"] = *passed;
    }
  }
  const auto* temperature = json_object(parsed, "temperature");
  if (temperature != nullptr) {
    put_optional(row, "temperature_celsius", json_number(*temperature, "current"));
  }
  const auto* power_on_time = json_object(parsed, "power_on_time");
  if (power_on_time != nullptr) {
    put_optional(row, "power_on_hours", json_number(*power_on_time, "hours"));
  }
  put_optional(row, "power_cycle_count", json_number(parsed, "power_cycle_count"));
  if (const auto model = parsed.find("model_name");
      model != parsed.end() && model->is_string()) {
    row["model_name"] = *model;
  }
  if (const auto serial = parsed.find("serial_number");
      serial != parsed.end() && serial->is_string()) {
    row["serial_number"] = *serial;
  }
  parse_nvme_log(parsed, row);
  if (!row.contains("temperature_celsius")) {
    const auto* nvme = json_object(parsed, "nvme_smart_health_information_log");
    if (nvme != nullptr) {
      put_optional(row, "temperature_celsius", json_number(*nvme, "temperature"));
    }
  }
  parse_ata_attributes(parsed, row);
  const auto* error_log = json_object(parsed, "ata_smart_error_log");
  const auto* summary = error_log ? json_object(*error_log, "summary") : nullptr;
  if (summary != nullptr) {
    put_optional(row, "ata_error_log_count", json_number(*summary, "count"));
  }
  return row;
}

}  // namespace

DiskHealthRuntimeCollector::DiskHealthRuntimeCollector()
    : RuntimeCollectorBase("disk_health_runtime") {}

FactList DiskHealthRuntimeCollector::run(
    const CollectionConfig& config,
    const RuntimeCollectionContext& context) const {
  (void)context;
  FactList facts;
  const std::string collector = "disk_health_runtime";
  if (!config.enabled(collector, "disk_health")) return facts;

  const auto devices = platform::linux::read_block_devices();
  std::vector<const platform::linux::BlockDeviceInfo*> targets;
  for (const auto& device : devices) {
    if (device.device_type == "partition" || device.device_type == "dm" ||
        device.device_type == "md") {
      continue;
    }
    targets.push_back(&device);
  }

  const auto smartctl = platform::linux::find_executable("smartctl");
  JsonValue table = JsonValue::object();
  for (const auto* device : targets) {
    table[device->name] = probe_device(*device, smartctl.value_or(""));
  }
  if (!table.empty()) {
    add_fact(facts, collector, "disk_health", std::move(table), "table", FactStatus::Ok,
             "smartmontools:smartctl --json");
  } else {
    add_fact(facts, collector, "disk_health", nullptr, "table",
             FactStatus::NotAvailable, "smartmontools:smartctl --json");
  }
  return facts;
}

}  // namespace hwpersonal
