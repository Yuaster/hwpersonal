/*
 * Copyright 2019 The Prometheus Authors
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
 * Runtime cpufreq and scaling governor facts adapted from
 * prometheus/node_exporter collector/cpufreq_linux.go (Apache-2.0; see
 * docs/licenses/node-exporter-LICENSE and docs/sources.md).
 */

#include "hwpersonal/runtime_collectors.hpp"

#include <map>
#include <optional>
#include <string>
#include <utility>

#include "hwpersonal/platform/api.hpp"

namespace hwpersonal {
namespace {

using FrequencyInfo = platform::CpuFrequencyRuntimeInfo;

std::string runtime_source(const std::map<int, FrequencyInfo>& data,
                           const std::string& fallback) {
  for (const auto& [cpu, info] : data) {
    (void)cpu;
    if (!info.source.empty()) return info.source;
  }
  return fallback;
}

void add_khz_map(FactList& facts,
                 const CollectionConfig& config,
                 const std::string& collector,
                 const std::map<int, FrequencyInfo>& data,
                 const char* metric,
                 const char* filename,
                 std::optional<long long> FrequencyInfo::*member) {
  if (!config.enabled(collector, metric)) return;
  JsonValue values = JsonValue::object();
  for (const auto& [cpu, info] : data) {
    if (info.*member) {
      values["cpu" + std::to_string(cpu)] = *(info.*member);
    }
  }
  const std::string source = runtime_source(
      data, "sysfs:/sys/devices/system/cpu/cpu*/cpufreq/" + std::string(filename));
  if (!values.empty()) {
    add_fact(facts, collector, metric, std::move(values), "khz", FactStatus::Ok,
             source.c_str());
  } else {
    add_fact(facts, collector, metric, nullptr, "khz", FactStatus::NotAvailable,
             source.c_str());
  }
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
  const auto data = platform::read_cpu_frequency_runtime();

  add_khz_map(facts, config, collector, data,
              "cpuinfo_current_frequency_khz", "cpuinfo_cur_freq",
              &FrequencyInfo::cpuinfo_current_frequency_khz);
  add_khz_map(facts, config, collector, data,
              "cpuinfo_average_frequency_khz", "cpuinfo_avg_freq",
              &FrequencyInfo::cpuinfo_average_frequency_khz);
  add_khz_map(facts, config, collector, data,
              "cpuinfo_min_frequency_khz", "cpuinfo_min_freq",
              &FrequencyInfo::cpuinfo_min_frequency_khz);
  add_khz_map(facts, config, collector, data,
              "cpuinfo_max_frequency_khz", "cpuinfo_max_freq",
              &FrequencyInfo::cpuinfo_max_frequency_khz);
  add_khz_map(facts, config, collector, data,
              "scaling_current_frequency_khz", "scaling_cur_freq",
              &FrequencyInfo::scaling_current_frequency_khz);
  add_khz_map(facts, config, collector, data,
              "scaling_min_frequency_khz", "scaling_min_freq",
              &FrequencyInfo::scaling_min_frequency_khz);
  add_khz_map(facts, config, collector, data,
              "scaling_max_frequency_khz", "scaling_max_freq",
              &FrequencyInfo::scaling_max_frequency_khz);

  if (config.enabled(collector, "scaling_governor")) {
    JsonValue values = JsonValue::object();
    for (const auto& [cpu, info] : data) {
      if (info.scaling_governor) {
        values["cpu" + std::to_string(cpu)] = *info.scaling_governor;
      }
    }
    const std::string source = runtime_source(
        data,
        "sysfs:/sys/devices/system/cpu/cpu*/cpufreq/scaling_governor");
    if (!values.empty()) {
      add_fact(facts, collector, "scaling_governor", std::move(values), "table",
               FactStatus::Ok, source.c_str());
    } else {
      add_fact(facts, collector, "scaling_governor", nullptr, "table",
               FactStatus::NotAvailable, source.c_str());
    }
  }

  if (config.enabled(collector, "scaling_available_governors")) {
    JsonValue values = JsonValue::object();
    for (const auto& [cpu, info] : data) {
      if (info.scaling_available_governors.empty()) continue;
      JsonValue governors = JsonValue::array();
      for (const auto& governor : info.scaling_available_governors) {
        governors.push_back(governor);
      }
      values["cpu" + std::to_string(cpu)] = std::move(governors);
    }
    const std::string source = runtime_source(
        data,
        "sysfs:/sys/devices/system/cpu/cpu*/cpufreq/scaling_available_governors");
    if (!values.empty()) {
      add_fact(facts, collector, "scaling_available_governors", std::move(values),
               "table", FactStatus::Ok, source.c_str());
    } else {
      add_fact(facts, collector, "scaling_available_governors", nullptr, "table",
               FactStatus::NotAvailable, source.c_str());
    }
  }

  return facts;
}

}  // namespace hwpersonal
