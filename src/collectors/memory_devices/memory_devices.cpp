/*
 * Static memory module/channel facts from SMBIOS (Types 16/17/37) and
 * theoretical bandwidth derivation. SMBIOS layout follows DMTF SMBIOS 3.x;
 * field naming references MIT-licensed smbios-lib. Inventory strings
 * (manufacturer, part/serial number, locator labels) are intentionally not
 * collected because they do not affect hardware decisions.
 */

#include "hwpersonal/collectors.hpp"

#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "hwpersonal/platform/linux/memory.hpp"
#include "hwpersonal/platform/linux/sysfs.hpp"

namespace hwpersonal {
namespace {

JsonValue optional_number(const std::optional<int>& value) {
  return value ? JsonValue(*value) : JsonValue(nullptr);
}

JsonValue optional_long(const std::optional<long long>& value) {
  return value ? JsonValue(*value) : JsonValue(nullptr);
}

}  // namespace

MemoryDevicesCollector::MemoryDevicesCollector()
    : CollectorBase("memory_devices") {}

FactList MemoryDevicesCollector::run(const CollectionConfig& config) const {
  FactList facts;
  const bool need_devices = config.enabled("memory_devices", "memory_devices");
  const bool need_summary = config.enabled("memory_devices", "memory_summary");
  if (!need_devices && !need_summary) return facts;

  const auto dimms = platform::linux::read_smbios_memory_devices();
  const char* source =
      "sysfs:/sys/firmware/dmi/tables/DMI,SMBIOS:type16/type17/type37";

  if (need_devices) {
    if (!dimms) {
      add_fact(facts, "memory_devices", "memory_devices", nullptr, "table",
               FactStatus::NotAvailable, source);
    } else {
      JsonValue rows = JsonValue::array();
      for (const auto& dimm : *dimms) {
        JsonValue row = JsonValue::object();
        row["size_bytes"] = optional_long(dimm.size_bytes);
        row["device_type_id"] = dimm.device_type_id >= 0
                                    ? JsonValue(dimm.device_type_id)
                                    : JsonValue(nullptr);
        row["device_type_name"] = dimm.device_type_name.empty()
                                      ? JsonValue(nullptr)
                                      : JsonValue(dimm.device_type_name);
        row["data_width_bits"] = dimm.data_width_bits >= 0
                                     ? JsonValue(dimm.data_width_bits)
                                     : JsonValue(nullptr);
        row["speed_mtps"] = optional_number(dimm.speed_mtps);
        row["configured_speed_mtps"] = optional_number(dimm.configured_speed_mtps);
        row["memory_technology"] = optional_number(dimm.memory_technology);
        row["non_volatile_size_bytes"] = optional_long(dimm.non_volatile_size_bytes);
        row["volatile_size_bytes"] = optional_long(dimm.volatile_size_bytes);
        rows.push_back(std::move(row));
      }
      add_fact(facts, "memory_devices", "memory_devices", std::move(rows), "table",
               FactStatus::Ok, source);
    }
  }

  if (need_summary) {
    if (!dimms) {
      add_fact(facts, "memory_devices", "memory_summary", nullptr, "table",
               FactStatus::NotAvailable, source);
    } else {
      long long total_capacity = 0;
      int speed_max = 0;
      int configured_speed_min = 0;
      int configured_speed_max = 0;
      int data_width_max = 0;
      double dimm_bandwidth_sum_gbps = 0.0;
      bool has_dimm_bandwidth = false;
      std::map<std::string, int> type_counts;
      for (const auto& dimm : *dimms) {
        if (dimm.size_bytes) total_capacity += *dimm.size_bytes;
        if (dimm.speed_mtps) speed_max = std::max(speed_max, *dimm.speed_mtps);
        const int configured =
            dimm.configured_speed_mtps ? *dimm.configured_speed_mtps
                                       : (dimm.speed_mtps ? *dimm.speed_mtps : 0);
        if (configured > 0) {
          configured_speed_max = std::max(configured_speed_max, configured);
          configured_speed_min = configured_speed_min == 0
                                     ? configured
                                     : std::min(configured_speed_min, configured);
        }
        if (dimm.data_width_bits > 0) {
          data_width_max = std::max(data_width_max, dimm.data_width_bits);
        }
        const double width_bytes =
            dimm.data_width_bits > 0 ? static_cast<double>(dimm.data_width_bits) / 8.0 : 8.0;
        if (configured > 0) {
          dimm_bandwidth_sum_gbps += static_cast<double>(configured) * width_bytes / 1000.0;
          has_dimm_bandwidth = true;
        }
        if (!dimm.device_type_name.empty()) ++type_counts[dimm.device_type_name];
      }
      const auto channel_count = platform::linux::read_smbios_memory_channel_count();
      std::set<int> packages;
      for (const auto& entry : platform::linux::read_cpu_topology()) {
        if (entry.package >= 0) packages.insert(entry.package);
      }
      const int socket_count = static_cast<int>(packages.size());

      JsonValue summary = JsonValue::object();
      summary["dimm_count"] = static_cast<int>(dimms->size());
      summary["total_capacity_bytes"] = total_capacity;
      summary["channel_count"] = channel_count ? JsonValue(*channel_count) : JsonValue(nullptr);
      if (socket_count > 0) summary["socket_count"] = socket_count;
      if (channel_count && socket_count > 0 && *channel_count % socket_count == 0) {
        summary["channels_per_socket"] = *channel_count / socket_count;
      }
      if (speed_max > 0) summary["max_speed_mtps"] = speed_max;
      if (configured_speed_min > 0) {
        summary["min_configured_speed_mtps"] = configured_speed_min;
      }
      if (configured_speed_max > 0) {
        summary["max_configured_speed_mtps"] = configured_speed_max;
      }
      if (data_width_max > 0) summary["max_data_width_bits"] = data_width_max;
      JsonValue types = JsonValue::object();
      for (const auto& [name, count] : type_counts) types[name] = count;
      summary["memory_type_counts"] = std::move(types);
      if (has_dimm_bandwidth) {
        summary["dimm_interface_bandwidth_sum_gbps"] = dimm_bandwidth_sum_gbps;
      }
      if (channel_count && *channel_count > 0 && configured_speed_min > 0) {
        const double peak =
            static_cast<double>(configured_speed_min) * 8.0 *
            static_cast<double>(*channel_count) / 1000.0;
        summary["theoretical_peak_bandwidth_gbps"] = peak;
        if (socket_count > 0) {
          summary["theoretical_peak_bandwidth_per_socket_gbps"] =
              peak / static_cast<double>(socket_count);
        }
        summary["theoretical_peak_assumptions"] =
            "min_configured_speed_mtps * 8 bytes (64-bit channel) * channel_count / 1000; "
            "from SMBIOS Type 17/37, firmware values may be incomplete";
      } else {
        summary["theoretical_peak_bandwidth_gbps"] = nullptr;
      }
      add_fact(facts, "memory_devices", "memory_summary", std::move(summary), "table",
               FactStatus::Ok, source);
    }
  }
  return facts;
}

}  // namespace hwpersonal
