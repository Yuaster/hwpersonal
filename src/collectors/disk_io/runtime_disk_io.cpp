/*
 * Runtime disk IO facts. /proc/diskstats parsing and delta-derived IO rates
 * are adapted from prometheus/node_exporter collector/diskstats_linux.go
 * (Apache-2.0; see docs/licenses/node-exporter-LICENSE and docs/sources.md).
 * cgroup v2 io.stat/io.max/io.weight and /proc/pressure/io readers use Linux
 * procfs/cgroup interfaces.
 */

#include "hwpersonal/runtime_collectors.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>
#include "hwpersonal/platform/api.hpp"
#include "hwpersonal/platform/linux_capabilities.hpp"


namespace hwpersonal {
namespace {

bool starts_with(const std::string& value, const std::string& prefix) {
  return value.rfind(prefix, 0) == 0;
}

bool is_ignored_device(const std::string& name) {
  return starts_with(name, "loop") || starts_with(name, "ram") ||
         starts_with(name, "zram") || starts_with(name, "fd") ||
         starts_with(name, "sr") || starts_with(name, "nbd");
}

std::set<std::string> whole_device_names() {
  std::set<std::string> names;
  for (const auto& device : platform::read_block_devices()) {
    if (device.device_type != "partition" && !is_ignored_device(device.name)) {
      names.insert(device.name);
    }
  }
  return names;
}

JsonValue counters_row(const platform::DiskIoStats& stats) {
  JsonValue row = JsonValue::object();
  row["reads_completed"] = stats.reads_completed;
  row["reads_merged"] = stats.reads_merged;
  row["read_bytes"] = stats.sectors_read * 512LL;
  row["read_time_ms"] = stats.read_time_ms;
  row["writes_completed"] = stats.writes_completed;
  row["writes_merged"] = stats.writes_merged;
  row["write_bytes"] = stats.sectors_written * 512LL;
  row["write_time_ms"] = stats.write_time_ms;
  row["inflight"] = stats.inflight;
  row["io_time_ms"] = stats.io_time_ms;
  row["weighted_io_time_ms"] = stats.weighted_io_time_ms;
  if (stats.has_discard) {
    row["discards_completed"] = stats.discards_completed;
    row["discards_merged"] = stats.discards_merged;
    row["discarded_bytes"] = stats.sectors_discarded * 512LL;
    row["discard_time_ms"] = stats.discard_time_ms;
  }
  if (stats.has_flush) {
    row["flushes_completed"] = stats.flushes_completed;
    row["flush_time_ms"] = stats.flush_time_ms;
  }
  return row;
}

JsonValue pressure_json(const platform::DiskPressureStats& stats) {
  JsonValue row = JsonValue::object();
  row["present"] = stats.present;
  if (!stats.present) return row;
  row["avg10"] = stats.avg10;
  row["avg60"] = stats.avg60;
  row["avg300"] = stats.avg300;
  row["total_us"] = stats.total_us;
  return row;
}

JsonValue parse_cgroup_io_max(const std::string& text) {
  JsonValue table = JsonValue::object();
  std::istringstream lines(text);
  std::string line;
  while (std::getline(lines, line)) {
    std::istringstream row_stream(line);
    std::string device;
    if (!(row_stream >> device)) continue;
    JsonValue row = JsonValue::object();
    std::string token;
    bool any = false;
    while (row_stream >> token) {
      const auto eq = token.find('=');
      if (eq == std::string::npos) continue;
      const std::string key = token.substr(0, eq);
      const std::string value = token.substr(eq + 1);
      if (key == "rbps" || key == "wbps" || key == "riops" || key == "wiops") {
        row[key] = value;
        any = true;
      }
    }
    if (any) table[device] = std::move(row);
  }
  return table;
}

}  // namespace

DiskIoRuntimeCollector::DiskIoRuntimeCollector()
    : RuntimeCollectorBase("disk_io_runtime") {}

platform::RuntimeSampleMask DiskIoRuntimeCollector::sample_sources() const {
  return platform::kSampleDiskstats;
}

FactList DiskIoRuntimeCollector::run(
    const CollectionConfig& config,
    const RuntimeCollectionContext& context) const {
  FactList facts;
  const std::string collector = "disk_io_runtime";
  if (config.enabled(collector, "sample_window_ms")) {
    add_fact(facts, collector, "sample_window_ms", context.sample_window_ms, "ms",
             FactStatus::Ok, "runtime");
  }

  const auto names = whole_device_names();

  if (config.enabled(collector, "disk_io_counters") ||
      config.enabled(collector, "disk_io_rates")) {
    auto pair = context.sample_cache ? context.sample_cache->diskstats_pair()
                                     : std::optional<std::pair<
                                           std::map<std::string, platform::DiskIoStats>,
                                           std::map<std::string, platform::DiskIoStats>>>{};
    const auto counters =
        pair ? std::optional<std::map<std::string, platform::DiskIoStats>>(pair->second)
             : std::optional<std::map<std::string, platform::DiskIoStats>>(
                   platform::read_diskstats());

    if (config.enabled(collector, "disk_io_counters")) {
      JsonValue table = JsonValue::object();
      if (counters) {
        for (const auto& [name, stats] : *counters) {
          if (is_ignored_device(name)) continue;
          if (!names.empty() && names.find(name) == names.end()) continue;
          table[name] = counters_row(stats);
        }
      }
      if (!table.empty()) {
        add_fact(facts, collector, "disk_io_counters", std::move(table), "table",
                 FactStatus::Ok, "procfs:/proc/diskstats");
      } else {
        add_fact(facts, collector, "disk_io_counters", nullptr, "table",
                 FactStatus::NotAvailable, "procfs:/proc/diskstats");
      }
    }

    if (config.enabled(collector, "disk_io_rates")) {
      JsonValue rates = JsonValue::object();
      if (pair && context.sample_window_ms > 0) {
        const double window_ms = static_cast<double>(context.sample_window_ms);
        const double seconds = window_ms / 1000.0;
        for (const auto& [name, after] : pair->second) {
          if (is_ignored_device(name)) continue;
          if (!names.empty() && names.find(name) == names.end()) continue;
          const auto before_it = pair->first.find(name);
          if (before_it == pair->first.end()) continue;
          const auto& before = before_it->second;
          const long long d_reads = after.reads_completed - before.reads_completed;
          const long long d_writes = after.writes_completed - before.writes_completed;
          const long long d_sectors_read = after.sectors_read - before.sectors_read;
          const long long d_sectors_written = after.sectors_written - before.sectors_written;
          const long long d_read_time = after.read_time_ms - before.read_time_ms;
          const long long d_write_time = after.write_time_ms - before.write_time_ms;
          const long long d_io_time = after.io_time_ms - before.io_time_ms;
          if (d_reads < 0 || d_writes < 0 || d_sectors_read < 0 || d_sectors_written < 0 ||
              d_read_time < 0 || d_write_time < 0 || d_io_time < 0) {
            continue;
          }
          JsonValue row = JsonValue::object();
          row["read_iops"] = static_cast<double>(d_reads) / seconds;
          row["write_iops"] = static_cast<double>(d_writes) / seconds;
          row["read_bytes_per_second"] =
              static_cast<double>(d_sectors_read * 512LL) / seconds;
          row["write_bytes_per_second"] =
              static_cast<double>(d_sectors_written * 512LL) / seconds;
          if (d_reads > 0) {
            row["read_latency_ms"] = static_cast<double>(d_read_time) /
                                     static_cast<double>(d_reads);
            row["read_avg_request_bytes"] =
                static_cast<double>(d_sectors_read * 512LL) / static_cast<double>(d_reads);
          }
          if (d_writes > 0) {
            row["write_latency_ms"] = static_cast<double>(d_write_time) /
                                      static_cast<double>(d_writes);
            row["write_avg_request_bytes"] =
                static_cast<double>(d_sectors_written * 512LL) / static_cast<double>(d_writes);
          }
          row["busy_percent"] = static_cast<double>(d_io_time) * 100.0 / window_ms;
          row["inflight"] = after.inflight;
          rates[name] = std::move(row);
        }
      }
      if (!rates.empty()) {
        add_fact(facts, collector, "disk_io_rates", std::move(rates), "table",
                 FactStatus::Ok, "derived:procfs:/proc/diskstats");
      } else {
        add_fact(facts, collector, "disk_io_rates", nullptr, "table",
                 FactStatus::NotAvailable, "derived:procfs:/proc/diskstats");
      }
    }
  }

  if (config.enabled(collector, "cgroup_io_stat")) {
    JsonValue table = JsonValue::object();
    if (const auto stat_map = platform::read_cgroup_io_stat()) {
      for (const auto& [device, stat] : *stat_map) {
        JsonValue row = JsonValue::object();
        row["device"] = device;
        if (!stat.device_name.empty()) row["device_name"] = stat.device_name;
        if (stat.rbytes >= 0) row["rbytes"] = stat.rbytes;
        if (stat.wbytes >= 0) row["wbytes"] = stat.wbytes;
        if (stat.rios >= 0) row["rios"] = stat.rios;
        if (stat.wios >= 0) row["wios"] = stat.wios;
        if (stat.dbytes >= 0) row["dbytes"] = stat.dbytes;
        if (stat.dios >= 0) row["dios"] = stat.dios;
        table[stat.device_name.empty() ? device : stat.device_name] = std::move(row);
      }
    }
    if (!table.empty()) {
      add_fact(facts, collector, "cgroup_io_stat", std::move(table), "table",
               FactStatus::Ok, "cgroup:/sys/fs/cgroup/io.stat");
    } else {
      add_fact(facts, collector, "cgroup_io_stat", nullptr, "table",
               FactStatus::NotAvailable, "cgroup:/sys/fs/cgroup/io.stat");
    }
  }

  if (config.enabled(collector, "cgroup_io_max")) {
    if (const auto text = platform::read_cgroup_io_max()) {
      add_fact(facts, collector, "cgroup_io_max", parse_cgroup_io_max(*text), "table",
               FactStatus::Ok, "cgroup:/sys/fs/cgroup/io.max");
    } else {
      add_fact(facts, collector, "cgroup_io_max", nullptr, "table",
               FactStatus::NotAvailable, "cgroup:/sys/fs/cgroup/io.max");
    }
  }

  if (config.enabled(collector, "cgroup_io_weight")) {
    if (const auto text = platform::read_cgroup_io_weight()) {
      add_fact(facts, collector, "cgroup_io_weight", *text, "string", FactStatus::Ok,
               "cgroup:/sys/fs/cgroup/io.weight");
    } else {
      add_fact(facts, collector, "cgroup_io_weight", nullptr, "string",
               FactStatus::NotAvailable, "cgroup:/sys/fs/cgroup/io.weight");
    }
  }

  if (config.enabled(collector, "io_pressure")) {
    if (const auto pressure = platform::read_io_pressure()) {
      JsonValue value = JsonValue::object();
      value["some"] = pressure_json(pressure->some);
      value["full"] = pressure_json(pressure->full);
      add_fact(facts, collector, "io_pressure", std::move(value), "table",
               FactStatus::Ok, "procfs:/proc/pressure/io");
    } else {
      add_fact(facts, collector, "io_pressure", nullptr, "table",
               FactStatus::NotAvailable, "procfs:/proc/pressure/io");
    }
  }

  return facts;
}

}  // namespace hwpersonal
