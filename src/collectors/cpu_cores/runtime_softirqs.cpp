/*
 * Copyright 2023 The Prometheus Authors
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
 * collector/softirqs_linux.go (Apache-2.0; see docs/licenses/node-exporter-LICENSE).
 * Per-CPU softirq counters read from Linux /proc/softirqs.
 */

#include "hwpersonal/runtime_collectors.hpp"

#include <string>

#include "hwpersonal/platform/linux/runtime.hpp"

namespace hwpersonal {

CpuSoftirqsRuntimeCollector::CpuSoftirqsRuntimeCollector()
    : RuntimeCollectorBase("cpu_softirqs_runtime") {}

FactList CpuSoftirqsRuntimeCollector::run(
    const CollectionConfig& config,
    const RuntimeCollectionContext& context) const {
  (void)context;
  FactList facts;
  const std::string collector = "cpu_softirqs_runtime";
  if (!config.enabled(collector, "softirqs_functions_total")) {
    return facts;
  }

  const auto softirqs = platform::linux::read_softirqs();
  JsonValue table = JsonValue::object();
  if (softirqs) {
    for (const auto& [cpu, types] : softirqs->per_cpu) {
      JsonValue row = JsonValue::object();
      for (const auto& [type, value] : types) {
        row[type] = value;
      }
      table["cpu" + std::to_string(cpu)] = std::move(row);
    }
  }
  if (!table.empty()) {
    add_fact(facts, collector, "softirqs_functions_total", std::move(table), "table",
             FactStatus::Ok, "procfs:/proc/softirqs");
  } else {
    add_fact(facts, collector, "softirqs_functions_total", nullptr, "table",
             FactStatus::NotAvailable, "procfs:/proc/softirqs");
  }
  return facts;
}

}  // namespace hwpersonal
