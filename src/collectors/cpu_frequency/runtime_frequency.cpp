/*
 * Copyright 2015, 2019, 2023 The Prometheus Authors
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
 * Runtime CPU frequency and cpufreq policy facts from Linux cpufreq sysfs and
 * the /proc/cpuinfo MHz fallback. The per-CPU cpufreq fields and metric names
 * are adapted from prometheus/node_exporter collector/cpufreq_common.go,
 * collector/cpufreq_linux.go and collector/cpu_linux.go (Apache-2.0; see
 * docs/licenses/node-exporter-LICENSE).
 */

#include "hwpersonal/runtime_collectors.hpp"

#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <utility>

#include "hwpersonal/platform/linux/runtime.hpp"
#include "hwpersonal/platform/linux/sysfs.hpp"

namespace hwpersonal {
namespace {

JsonValue cpu_value_map(const std::map<int, platform::linux::CpufreqCpuInfo>& cpus,
                        std::optional<long long> platform::linux::CpufreqCpuInfo::*member) {
  JsonValue values = JsonValue::object();
  for (const auto& [cpu, info] : cpus) {
    const auto& value = info.*member;
    if (value) {
      values["cpu" + std::to_string(cpu)] = *value;
    }
  }
  return values;
}

JsonValue cpu_hertz_map(const std::map<int, platform::linux::CpufreqCpuInfo>& cpus,
                        std::optional<long long> platform::linux::CpufreqCpuInfo::*member) {
  JsonValue values = JsonValue::object();
  for (const auto& [cpu, info] : cpus) {
    const auto& value = info.*member;
    if (value) {
      values["cpu" + std::to_string(cpu)] = *value * 1000LL;
    }
  }
  return values;
}

JsonValue cpu_string_map(const std::map<int, platform::linux::CpufreqCpuInfo>& cpus,
                         std::string platform::linux::CpufreqCpuInfo::*member) {
  JsonValue values = JsonValue::object();
  for (const auto& [cpu, info] : cpus) {
    const auto& value = info.*member;
    if (!value.empty()) {
      values["cpu" + std::to_string(cpu)] = value;
    }
  }
  return values;
}

}  // namespace

CpuFrequencyRuntimeCollector::CpuFrequencyRuntimeCollector()
    : RuntimeCollectorBase("cpu_frequency_runtime") {}

FactList CpuFrequencyRuntimeCollector::run(
    const CollectionConfig& config,
    const RuntimeCollectionContext& context) const {
  (void)context;
  FactList facts;
  const std::string collector = "cpu_frequency_runtime";
  const auto cpus = platform::linux::read_cpufreq_cpu_info();
  const auto proc_cpuinfo = platform::linux::read_proc_cpuinfo();
  std::map<int, long long> proc_frequencies_khz;
  if (proc_cpuinfo) {
    for (const auto& entry : *proc_cpuinfo) {
      if (entry.cpu_mhz_khz > 0) {
        proc_frequencies_khz[entry.cpu] = entry.cpu_mhz_khz;
      }
    }
  }

  auto add_fact_or_na = [&](const char* metric, JsonValue value, const char* unit,
                            const std::string& source) {
    if (!config.enabled(collector, metric)) return;
    if (!value.empty()) {
      add_fact(facts, collector, metric, std::move(value), unit, FactStatus::Ok, source);
    } else {
      add_fact(facts, collector, metric, nullptr, unit, FactStatus::NotAvailable, source);
    }
  };

  JsonValue current = JsonValue::object();
  std::string current_source =
      "sysfs:/sys/devices/system/cpu/cpu*/cpufreq/scaling_cur_freq";
  if (cpus) {
    for (const auto& [cpu, info] : *cpus) {
      if (info.scaling_cur_freq) {
        current["cpu" + std::to_string(cpu)] = *info.scaling_cur_freq;
      }
    }
  }
  if (current.empty() && !proc_frequencies_khz.empty()) {
    for (const auto& [cpu, value] : proc_frequencies_khz) {
      current["cpu" + std::to_string(cpu)] = value;
    }
    current_source = "procfs:/proc/cpuinfo(cpu MHz)";
  }
  add_fact_or_na("per_cpu_current_frequency_khz", std::move(current), "khz", current_source);

  if (config.enabled(collector, "current_to_max_frequency_ratio")) {
    JsonValue ratios = JsonValue::object();
    if (cpus) {
      for (const auto& [cpu, info] : *cpus) {
        if (info.scaling_cur_freq && info.cpuinfo_max_freq && *info.cpuinfo_max_freq > 0) {
          ratios["cpu" + std::to_string(cpu)] =
              static_cast<double>(*info.scaling_cur_freq) /
              static_cast<double>(*info.cpuinfo_max_freq);
        }
      }
    }
    add_fact_or_na("current_to_max_frequency_ratio", std::move(ratios), "ratio",
                   "sysfs:/sys/devices/system/cpu/cpu*/cpufreq/"
                   "{scaling_cur_freq,cpuinfo_max_freq}");
  }

  if (config.enabled(collector, "cpufreq_governor")) {
    const JsonValue values =
        cpus ? cpu_string_map(*cpus, &platform::linux::CpufreqCpuInfo::governor)
             : JsonValue::object();
    add_fact_or_na("cpufreq_governor", values, "table",
                   "sysfs:/sys/devices/system/cpu/cpu*/cpufreq/scaling_governor");
  }
  if (config.enabled(collector, "cpufreq_epp")) {
    const JsonValue values =
        cpus ? cpu_string_map(*cpus, &platform::linux::CpufreqCpuInfo::epp)
             : JsonValue::object();
    add_fact_or_na("cpufreq_epp", values, "table",
                   "sysfs:/sys/devices/system/cpu/cpu*/cpufreq/"
                   "energy_performance_preference");
  }
  if (config.enabled(collector, "cpufreq_pstate_driver")) {
    std::string driver;
    if (cpus) {
      for (const auto& [cpu, info] : *cpus) {
        (void)cpu;
        if (!info.driver.empty()) {
          driver = info.driver;
          break;
        }
      }
    }
    if (driver.empty() && platform::linux::path_exists("/sys/devices/system/cpu/intel_pstate")) {
      driver = "intel_pstate";
    }
    if (driver.empty() && platform::linux::path_exists("/sys/devices/system/cpu/amd_pstate")) {
      driver = "amd_pstate";
    }
    if (!driver.empty()) {
      add_fact(facts, collector, "cpufreq_pstate_driver", driver, "string",
               FactStatus::Ok,
               "sysfs:/sys/devices/system/cpu/cpu*/cpufreq/scaling_driver");
    } else {
      add_fact(facts, collector, "cpufreq_pstate_driver", nullptr, "string",
               FactStatus::NotAvailable,
               "sysfs:/sys/devices/system/cpu/cpu*/cpufreq/scaling_driver");
    }
  }

  if (config.enabled(collector, "cpufreq_min_frequency_khz") ||
      config.enabled(collector, "cpufreq_max_frequency_khz")) {
    const JsonValue min_values =
        cpus ? cpu_value_map(*cpus, &platform::linux::CpufreqCpuInfo::scaling_min_freq)
             : JsonValue::object();
    const JsonValue max_values =
        cpus ? cpu_value_map(*cpus, &platform::linux::CpufreqCpuInfo::scaling_max_freq)
             : JsonValue::object();
    add_fact_or_na("cpufreq_min_frequency_khz", min_values, "khz",
                   "sysfs:/sys/devices/system/cpu/cpu*/cpufreq/scaling_min_freq");
    add_fact_or_na("cpufreq_max_frequency_khz", max_values, "khz",
                   "sysfs:/sys/devices/system/cpu/cpu*/cpufreq/scaling_max_freq");
  }

  // node_exporter cpufreq collector: sysfs kHz values are exposed in hertz.
  add_fact_or_na("frequency_hertz",
                 cpus ? cpu_hertz_map(*cpus, &platform::linux::CpufreqCpuInfo::cpuinfo_cur_freq)
                      : JsonValue::object(),
                 "hz", "sysfs:/sys/devices/system/cpu/cpu*/cpufreq/cpuinfo_cur_freq");
  add_fact_or_na("frequency_avg_hertz",
                 cpus ? cpu_hertz_map(*cpus, &platform::linux::CpufreqCpuInfo::cpuinfo_avg_freq)
                      : JsonValue::object(),
                 "hz", "sysfs:/sys/devices/system/cpu/cpu*/cpufreq/cpuinfo_avg_freq");
  add_fact_or_na("frequency_min_hertz",
                 cpus ? cpu_hertz_map(*cpus, &platform::linux::CpufreqCpuInfo::cpuinfo_min_freq)
                      : JsonValue::object(),
                 "hz", "sysfs:/sys/devices/system/cpu/cpu*/cpufreq/cpuinfo_min_freq");
  add_fact_or_na("frequency_max_hertz",
                 cpus ? cpu_hertz_map(*cpus, &platform::linux::CpufreqCpuInfo::cpuinfo_max_freq)
                      : JsonValue::object(),
                 "hz", "sysfs:/sys/devices/system/cpu/cpu*/cpufreq/cpuinfo_max_freq");
  add_fact_or_na("scaling_frequency_hertz",
                 cpus ? cpu_hertz_map(*cpus, &platform::linux::CpufreqCpuInfo::scaling_cur_freq)
                      : JsonValue::object(),
                 "hz", "sysfs:/sys/devices/system/cpu/cpu*/cpufreq/scaling_cur_freq");
  add_fact_or_na("scaling_frequency_min_hertz",
                 cpus ? cpu_hertz_map(*cpus, &platform::linux::CpufreqCpuInfo::scaling_min_freq)
                      : JsonValue::object(),
                 "hz", "sysfs:/sys/devices/system/cpu/cpu*/cpufreq/scaling_min_freq");
  add_fact_or_na("scaling_frequency_max_hertz",
                 cpus ? cpu_hertz_map(*cpus, &platform::linux::CpufreqCpuInfo::scaling_max_freq)
                      : JsonValue::object(),
                 "hz", "sysfs:/sys/devices/system/cpu/cpu*/cpufreq/scaling_max_freq");

  if (config.enabled(collector, "scaling_governor")) {
    JsonValue governors = JsonValue::object();
    if (cpus) {
      for (const auto& [cpu, info] : *cpus) {
        if (info.governor.empty()) continue;
        JsonValue states = JsonValue::object();
        std::istringstream list(info.available_governors);
        std::string governor;
        while (list >> governor) {
          states[governor] = (governor == info.governor);
        }
        if (!states.empty()) {
          governors["cpu" + std::to_string(cpu)] = std::move(states);
        }
      }
    }
    add_fact_or_na("scaling_governor", std::move(governors), "table",
                   "sysfs:/sys/devices/system/cpu/cpu*/cpufreq/"
                   "{scaling_available_governors,scaling_governor}");
  }

  if (config.enabled(collector, "cpuinfo_frequency_hertz")) {
    JsonValue values = JsonValue::object();
    for (const auto& [cpu, khz] : proc_frequencies_khz) {
      values["cpu" + std::to_string(cpu)] = khz * 1000LL;
    }
    add_fact_or_na("cpuinfo_frequency_hertz", std::move(values), "hz",
                   "procfs:/proc/cpuinfo(cpu MHz)");
  }

  return facts;
}

}  // namespace hwpersonal
