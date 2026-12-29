#include "hwpersonal/traits_parts.hpp"

#include <algorithm>
#include <set>
#include <string>

namespace hwpersonal::traits {

void append_disk_io_runtime(const FactLayer& facts, JsonValue& out) {
  JsonValue summary = JsonValue::object();
  if (const auto* value = trait_fact_value(facts, "disk_io_runtime.sample_window_ms")) {
    summary["sample_window_ms"] = *value;
  }
  int rate_devices = 0;
  double read_iops = 0.0;
  double write_iops = 0.0;
  double read_bps = 0.0;
  double write_bps = 0.0;
  double max_busy = 0.0;
  bool has_busy = false;
  if (const auto* rates = trait_fact_value(facts, "disk_io_runtime.disk_io_rates");
      rates != nullptr && rates->is_object()) {
    for (auto it = rates->begin(); it != rates->end(); ++it) {
      if (!it.value().is_object()) continue;
      ++rate_devices;
      const auto& row = it.value();
      if (const auto v = row.find("read_iops"); v != row.end() && v->is_number()) {
        read_iops += v->get<double>();
      }
      if (const auto v = row.find("write_iops"); v != row.end() && v->is_number()) {
        write_iops += v->get<double>();
      }
      if (const auto v = row.find("read_bytes_per_second");
          v != row.end() && v->is_number()) {
        read_bps += v->get<double>();
      }
      if (const auto v = row.find("write_bytes_per_second");
          v != row.end() && v->is_number()) {
        write_bps += v->get<double>();
      }
      if (const auto v = row.find("busy_percent"); v != row.end() && v->is_number()) {
        max_busy = has_busy ? std::max(max_busy, v->get<double>()) : v->get<double>();
        has_busy = true;
      }
    }
  }
  if (rate_devices > 0) {
    summary["device_count"] = rate_devices;
    summary["total_read_iops"] = read_iops;
    summary["total_write_iops"] = write_iops;
    summary["total_read_bytes_per_second"] = read_bps;
    summary["total_write_bytes_per_second"] = write_bps;
    if (has_busy) summary["max_busy_percent"] = max_busy;
  } else if (const auto* counters = trait_fact_value(facts, "disk_io_runtime.disk_io_counters");
             counters != nullptr && counters->is_object()) {
    summary["device_count"] = static_cast<int>(counters->size());
  }

  if (const auto* cgroup = trait_fact_value(facts, "disk_io_runtime.cgroup_io_stat");
      cgroup != nullptr && cgroup->is_object()) {
    summary["cgroup_io_device_count"] = static_cast<int>(cgroup->size());
  }
  if (const auto* limits = trait_fact_value(facts, "disk_io_runtime.cgroup_io_max");
      limits != nullptr && limits->is_object()) {
    summary["cgroup_io_limited_device_count"] = static_cast<int>(limits->size());
  }
  if (const auto* pressure = trait_fact_value(facts, "disk_io_runtime.io_pressure");
      pressure != nullptr && pressure->is_object()) {
    for (const char* kind : {"some", "full"}) {
      const auto it = pressure->find(kind);
      if (it == pressure->end() || !it->is_object()) continue;
      const auto avg_it = it->find("avg10");
      if (avg_it != it->end() && avg_it->is_number()) {
        summary[std::string("io_pressure_") + kind + "_avg10"] = avg_it->get<double>();
      }
    }
  }
  if (!summary.empty()) out["disk_io_runtime"] = std::move(summary);
}

}  // namespace hwpersonal::traits
