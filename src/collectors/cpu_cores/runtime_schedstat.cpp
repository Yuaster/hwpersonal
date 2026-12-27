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
 * Portions adapted from prometheus/node_exporter
 * collector/schedstat_linux.go (Apache-2.0; see docs/licenses/node-exporter-LICENSE).
 * Scheduler statistics read from Linux /proc/schedstat:
 * running nanoseconds, waiting nanoseconds and run timeslices per CPU.
 */

#include "hwpersonal/runtime_collectors.hpp"

#include <string>

#include "hwpersonal/platform/linux/runtime.hpp"
#include "hwpersonal/platform/linux/sysfs.hpp"

namespace hwpersonal {

CpuSchedstatRuntimeCollector::CpuSchedstatRuntimeCollector()
    : RuntimeCollectorBase("cpu_schedstat_runtime") {}

FactList CpuSchedstatRuntimeCollector::run(
    const CollectionConfig& config,
    const RuntimeCollectionContext& context) const {
  (void)context;
  FactList facts;
  const std::string collector = "cpu_schedstat_runtime";
  const auto stats = platform::linux::read_schedstat();
  JsonValue running = JsonValue::object();
  JsonValue waiting = JsonValue::object();
  JsonValue timeslices = JsonValue::object();
  if (stats) {
    for (const auto& [cpu, stat] : *stats) {
      const std::string key = "cpu" + std::to_string(cpu);
      running[key] = static_cast<double>(stat.running_nanoseconds) / 1e9;
      waiting[key] = static_cast<double>(stat.waiting_nanoseconds) / 1e9;
      timeslices[key] = stat.timeslices;
    }
  }
  auto add = [&](const char* metric, JsonValue value, const char* unit) {
    if (!config.enabled(collector, metric)) return;
    if (!value.empty()) {
      add_fact(facts, collector, metric, std::move(value), unit, FactStatus::Ok,
               "procfs:/proc/schedstat");
    } else {
      add_fact(facts, collector, metric, nullptr, unit, FactStatus::NotAvailable,
               "procfs:/proc/schedstat");
    }
  };
  add("running_seconds_total", std::move(running), "seconds");
  add("waiting_seconds_total", std::move(waiting), "seconds");
  add("timeslices_total", std::move(timeslices), "count");
  return facts;
}

}  // namespace hwpersonal
