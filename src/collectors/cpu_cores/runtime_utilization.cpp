/*
 * Copyright 2015 The Prometheus Authors
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *
 * Runtime CPU utilization, load/runqueue and current-process CPU time facts.
 * CPU seconds/guest, online and thermal-throttle metrics are adapted from
 * prometheus/node_exporter collector/cpu_linux.go (Apache-2.0; see
 * docs/licenses/node-exporter-LICENSE).
 * Utilization/steal deltas use the shared /proc/stat two-sample cache;
 * /proc/loadavg, /proc/stat procs_* and /proc/self/stat are read directly.
 */

#include "hwpersonal/runtime_collectors.hpp"

#include <unistd.h>

#include <cstdlib>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "hwpersonal/platform/linux/runtime.hpp"
#include "hwpersonal/platform/linux/sysfs.hpp"
#include "hwpersonal/utils/json_helpers.hpp"

namespace hwpersonal {
namespace {

long long sum_times(const platform::linux::CpuTimes& t) {
  return t.user + t.nice + t.system + t.idle + t.iowait + t.irq + t.softirq + t.steal;
}

}  // namespace

CpuUtilizationRuntimeCollector::CpuUtilizationRuntimeCollector()
    : RuntimeCollectorBase("cpu_utilization_runtime") {}

FactList CpuUtilizationRuntimeCollector::run(
    const CollectionConfig& config,
    const RuntimeCollectionContext& context) const {
  FactList facts;
  const std::string collector = "cpu_utilization_runtime";

  if (config.enabled(collector, "sample_window_ms")) {
    add_fact(facts, collector, "sample_window_ms", context.sample_window_ms, "ms",
             FactStatus::Ok, "runtime");
  }

  auto pair = context.sample_cache ? context.sample_cache->proc_stat_pair()
                                   : std::optional<std::pair<
                                         platform::linux::ProcStatSample,
                                         platform::linux::ProcStatSample>>{};

  JsonValue per_user = JsonValue::object();
  JsonValue per_system = JsonValue::object();
  JsonValue per_idle = JsonValue::object();
  std::optional<double> total_utilization;

  if (pair) {
    for (const auto& [cpu, after] : pair->second.per_cpu) {
      const auto before_it = pair->first.per_cpu.find(cpu);
      if (before_it == pair->first.per_cpu.end()) {
        continue;
      }
      const auto& before = before_it->second;
      const long long total_delta = sum_times(after) - sum_times(before);
      if (total_delta <= 0) {
        continue;
      }
      const auto user = (after.user - before.user) + (after.nice - before.nice);
      const auto system = (after.system - before.system) + (after.irq - before.irq) +
                          (after.softirq - before.softirq);
      const auto idle = (after.idle - before.idle) + (after.iowait - before.iowait);
      if (user < 0 || system < 0 || idle < 0) {
        continue;
      }
      const std::string key = "cpu" + std::to_string(cpu);
      per_user[key] = static_cast<double>(user) * 100.0 / static_cast<double>(total_delta);
      per_system[key] =
          static_cast<double>(system) * 100.0 / static_cast<double>(total_delta);
      per_idle[key] = static_cast<double>(idle) * 100.0 / static_cast<double>(total_delta);
    }

    const auto& before = pair->first.total;
    const auto& after = pair->second.total;
    const long long total_delta = sum_times(after) - sum_times(before);
    if (total_delta > 0) {
      const auto busy = (after.user - before.user) + (after.nice - before.nice) +
                        (after.system - before.system) + (after.irq - before.irq) +
                        (after.softirq - before.softirq);
      if (busy >= 0) {
        total_utilization = static_cast<double>(busy) * 100.0 /
                            static_cast<double>(total_delta);
      }
    }
  }

  auto add_object = [&](const char* metric, JsonValue value) {
    if (!config.enabled(collector, metric)) return;
    if (!value.empty()) {
      add_fact(facts, collector, metric, std::move(value), "percent", FactStatus::Ok,
               "/proc/stat");
    } else {
      add_fact(facts, collector, metric, nullptr, "percent", FactStatus::NotAvailable,
               "/proc/stat");
    }
  };
  add_object("per_cpu_user_percent", std::move(per_user));
  add_object("per_cpu_system_percent", std::move(per_system));
  add_object("per_cpu_idle_percent", std::move(per_idle));

  if (config.enabled(collector, "cpu_utilization_percent")) {
    if (total_utilization) {
      add_fact(facts, collector, "cpu_utilization_percent", *total_utilization,
               "percent", FactStatus::Ok, "/proc/stat", "host");
    } else {
      add_fact(facts, collector, "cpu_utilization_percent", nullptr, "percent",
               FactStatus::NotAvailable, "/proc/stat", "host");
    }
  }

  const auto load = platform::linux::read_loadavg();
  auto add_load = [&](const char* metric, double platform::linux::LoadAverageSample::*member) {
    if (!config.enabled(collector, metric)) return;
    if (load) {
      add_fact(facts, collector, metric, (*load).*member, "load", FactStatus::Ok,
               "procfs:/proc/loadavg");
    } else {
      add_fact(facts, collector, metric, nullptr, "load", FactStatus::NotAvailable,
               "procfs:/proc/loadavg");
    }
  };
  add_load("loadavg_1m", &platform::linux::LoadAverageSample::load1);
  add_load("loadavg_5m", &platform::linux::LoadAverageSample::load5);
  add_load("loadavg_15m", &platform::linux::LoadAverageSample::load15);

  const auto latest_stat =
      pair ? std::optional<platform::linux::ProcStatSample>(pair->second)
           : platform::linux::read_proc_stat();

  if (config.enabled(collector, "cpu_seconds_total") ||
      config.enabled(collector, "cpu_guest_seconds_total")) {
    long long ticks = sysconf(_SC_CLK_TCK);
    if (ticks <= 0) ticks = 100;
    JsonValue seconds = JsonValue::object();
    JsonValue guest_seconds = JsonValue::object();
    if (latest_stat) {
      for (const auto& [cpu, t] : latest_stat->per_cpu) {
        const std::string key = "cpu" + std::to_string(cpu);
        JsonValue modes = JsonValue::object();
        modes["user"] = static_cast<double>(t.user) / static_cast<double>(ticks);
        modes["nice"] = static_cast<double>(t.nice) / static_cast<double>(ticks);
        modes["system"] = static_cast<double>(t.system) / static_cast<double>(ticks);
        modes["idle"] = static_cast<double>(t.idle) / static_cast<double>(ticks);
        modes["iowait"] = static_cast<double>(t.iowait) / static_cast<double>(ticks);
        modes["irq"] = static_cast<double>(t.irq) / static_cast<double>(ticks);
        modes["softirq"] = static_cast<double>(t.softirq) / static_cast<double>(ticks);
        modes["steal"] = static_cast<double>(t.steal) / static_cast<double>(ticks);
        seconds[key] = std::move(modes);
        JsonValue guest = JsonValue::object();
        guest["user"] = static_cast<double>(t.guest) / static_cast<double>(ticks);
        guest["nice"] = static_cast<double>(t.guest_nice) / static_cast<double>(ticks);
        guest_seconds[key] = std::move(guest);
      }
    }
    if (config.enabled(collector, "cpu_seconds_total")) {
      if (!seconds.empty()) {
        add_fact(facts, collector, "cpu_seconds_total", std::move(seconds), "seconds",
                 FactStatus::Ok, "/proc/stat");
      } else {
        add_fact(facts, collector, "cpu_seconds_total", nullptr, "seconds",
                 FactStatus::NotAvailable, "/proc/stat");
      }
    }
    if (config.enabled(collector, "cpu_guest_seconds_total")) {
      if (!guest_seconds.empty()) {
        add_fact(facts, collector, "cpu_guest_seconds_total", std::move(guest_seconds),
                 "seconds", FactStatus::Ok, "/proc/stat");
      } else {
        add_fact(facts, collector, "cpu_guest_seconds_total", nullptr, "seconds",
                 FactStatus::NotAvailable, "/proc/stat");
      }
    }
  }

  if (config.enabled(collector, "cpu_online")) {
    JsonValue online = JsonValue::object();
    // Mirror node_exporter: online stats are only available when the kernel
    // exposes per-CPU online files (cpu0/online is the presence probe).
    if (platform::linux::path_exists("/sys/devices/system/cpu/cpu0/online")) {
      for (const auto& entry : platform::linux::list_directory("/sys/devices/system/cpu")) {
        if (entry.rfind("cpu", 0) != 0 || entry.size() <= 3) continue;
        char* end = nullptr;
        (void)std::strtoul(entry.c_str() + 3, &end, 10);
        if (end == entry.c_str() + 3 || *end != '\0') continue;
        bool is_online = false;
        if (const auto text = platform::linux::read_text_file(
                "/sys/devices/system/cpu/" + entry + "/online")) {
          is_online = std::atoi(text->c_str()) != 0;
        }
        online[entry] = is_online;
      }
    }
    if (!online.empty()) {
      add_fact(facts, collector, "cpu_online", std::move(online), "table", FactStatus::Ok,
               "sysfs:/sys/devices/system/cpu/cpu*/online");
    } else {
      add_fact(facts, collector, "cpu_online", nullptr, "table",
               FactStatus::NotAvailable, "sysfs:/sys/devices/system/cpu/cpu*/online");
    }
  }

  if (config.enabled(collector, "core_throttles_total") ||
      config.enabled(collector, "package_throttles_total")) {
    JsonValue core_throttles = JsonValue::object();
    JsonValue package_throttles = JsonValue::object();
    for (const auto& entry : platform::linux::list_directory("/sys/devices/system/cpu")) {
      if (entry.rfind("cpu", 0) != 0 || entry.size() <= 3) continue;
      char* end = nullptr;
      (void)std::strtoul(entry.c_str() + 3, &end, 10);
      if (end == entry.c_str() + 3 || *end != '\0') continue;
      const std::string base = "/sys/devices/system/cpu/" + entry + "/";
      const auto package =
          platform::linux::read_integer_file(base + "topology/physical_package_id");
      const auto core = platform::linux::read_integer_file(base + "topology/core_id");
      if (!package || !core) continue;
      const std::string package_key = std::to_string(*package);
      if (const auto count = platform::linux::read_integer_file(
              base + "thermal_throttle/core_throttle_count")) {
        core_throttles[package_key + ":" + std::to_string(*core)] = *count;
      }
      if (package_throttles.find(package_key) == package_throttles.end()) {
        if (const auto count = platform::linux::read_integer_file(
                base + "thermal_throttle/package_throttle_count")) {
          package_throttles[package_key] = *count;
        }
      }
    }
    if (config.enabled(collector, "core_throttles_total")) {
      if (!core_throttles.empty()) {
        add_fact(facts, collector, "core_throttles_total", std::move(core_throttles),
                 "count", FactStatus::Ok, "sysfs:thermal_throttle/core_throttle_count");
      } else {
        add_fact(facts, collector, "core_throttles_total", nullptr, "count",
                 FactStatus::NotAvailable, "sysfs:thermal_throttle/core_throttle_count");
      }
    }
    if (config.enabled(collector, "package_throttles_total")) {
      if (!package_throttles.empty()) {
        add_fact(facts, collector, "package_throttles_total", std::move(package_throttles),
                 "count", FactStatus::Ok, "sysfs:thermal_throttle/package_throttle_count");
      } else {
        add_fact(facts, collector, "package_throttles_total", nullptr, "count",
                 FactStatus::NotAvailable,
                 "sysfs:thermal_throttle/package_throttle_count");
      }
    }
  }

  if (config.enabled(collector, "processes_running")) {
    if (latest_stat && latest_stat->procs_running >= 0) {
      add_fact(facts, collector, "processes_running", latest_stat->procs_running,
               "count", FactStatus::Ok, "procfs:/proc/stat");
    } else {
      add_fact(facts, collector, "processes_running", nullptr, "count",
               FactStatus::NotAvailable, "procfs:/proc/stat");
    }
  }
  if (config.enabled(collector, "processes_blocked")) {
    if (latest_stat && latest_stat->procs_blocked >= 0) {
      add_fact(facts, collector, "processes_blocked", latest_stat->procs_blocked,
               "count", FactStatus::Ok, "procfs:/proc/stat");
    } else {
      add_fact(facts, collector, "processes_blocked", nullptr, "count",
               FactStatus::NotAvailable, "procfs:/proc/stat");
    }
  }
  if (config.enabled(collector, "runqueue_per_cpu")) {
    const auto online = platform::linux::online_cpus();
    if (latest_stat && latest_stat->procs_running >= 0 && !online.empty()) {
      add_fact(facts, collector, "runqueue_per_cpu",
               static_cast<double>(latest_stat->procs_running) /
                   static_cast<double>(online.size()),
               "count", FactStatus::Ok, "procfs:/proc/stat,sysfs:online");
    } else {
      add_fact(facts, collector, "runqueue_per_cpu", nullptr, "count",
               FactStatus::NotAvailable, "procfs:/proc/stat,sysfs:online");
    }
  }

  const auto self_stat = platform::linux::read_self_process_stat();
  auto add_self = [&](const char* metric, long long platform::linux::SelfProcessStat::*member) {
    if (!config.enabled(collector, metric)) return;
    if (self_stat) {
      add_fact(facts, collector, metric, (*self_stat).*member, "ticks", FactStatus::Ok,
               "procfs:/proc/self/stat");
    } else {
      add_fact(facts, collector, metric, nullptr, "ticks", FactStatus::NotAvailable,
               "procfs:/proc/self/stat");
    }
  };
  add_self("process_utime_ticks", &platform::linux::SelfProcessStat::utime_ticks);
  add_self("process_stime_ticks", &platform::linux::SelfProcessStat::stime_ticks);

  return facts;
}

}  // namespace hwpersonal
