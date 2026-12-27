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
 * Portions adapted from prometheus/node_exporter
 * collector/interrupts_linux.go (Apache-2.0; see docs/licenses/node-exporter-LICENSE).
 * Per-CPU interrupt counters read from Linux /proc/interrupts.
 */

#include "hwpersonal/runtime_collectors.hpp"

#include <string>

#include "hwpersonal/platform/linux/runtime.hpp"

namespace hwpersonal {

CpuInterruptsRuntimeCollector::CpuInterruptsRuntimeCollector()
    : RuntimeCollectorBase("cpu_interrupts_runtime") {}

FactList CpuInterruptsRuntimeCollector::run(
    const CollectionConfig& config,
    const RuntimeCollectionContext& context) const {
  (void)context;
  FactList facts;
  const std::string collector = "cpu_interrupts_runtime";
  if (!config.enabled(collector, "interrupts_total")) {
    return facts;
  }

  const auto interrupts = platform::linux::read_interrupts();
  JsonValue table = JsonValue::object();
  if (interrupts) {
    for (const auto& [name, info] : *interrupts) {
      JsonValue row = JsonValue::object();
      row["info"] = info.info;
      row["devices"] = info.devices;
      JsonValue per_cpu = JsonValue::object();
      for (const auto& [cpu, value] : info.per_cpu) {
        per_cpu["cpu" + std::to_string(cpu)] = value;
      }
      row["per_cpu"] = std::move(per_cpu);
      table[name] = std::move(row);
    }
  }
  if (!table.empty()) {
    add_fact(facts, collector, "interrupts_total", std::move(table), "table",
             FactStatus::Ok, "procfs:/proc/interrupts");
  } else {
    add_fact(facts, collector, "interrupts_total", nullptr, "table",
             FactStatus::NotAvailable, "procfs:/proc/interrupts");
  }
  return facts;
}

}  // namespace hwpersonal
