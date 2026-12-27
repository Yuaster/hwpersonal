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
 * collector/rapl_linux.go (Apache-2.0; see docs/licenses/node-exporter-LICENSE).
 * Intel RAPL energy counters read from Linux powercap sysfs.
 */

#include "hwpersonal/runtime_collectors.hpp"

#include <string>

#include "hwpersonal/platform/linux/runtime.hpp"

namespace hwpersonal {

CpuRaplRuntimeCollector::CpuRaplRuntimeCollector()
    : RuntimeCollectorBase("cpu_rapl_runtime") {}

FactList CpuRaplRuntimeCollector::run(
    const CollectionConfig& config,
    const RuntimeCollectionContext& context) const {
  (void)context;
  FactList facts;
  const std::string collector = "cpu_rapl_runtime";
  if (!config.enabled(collector, "rapl_joules_total")) {
    return facts;
  }

  const auto zones = platform::linux::read_rapl_zones();
  JsonValue table = JsonValue::object();
  if (zones) {
    for (const auto& zone : *zones) {
      JsonValue row = JsonValue::object();
      row["index"] = zone.index;
      row["path"] = zone.path;
      row["name"] = zone.name;
      row["joules_total"] = zone.joules;
      table[zone.path] = std::move(row);
    }
  }
  if (!table.empty()) {
    add_fact(facts, collector, "rapl_joules_total", std::move(table), "joules",
             FactStatus::Ok, "sysfs:/sys/class/powercap");
  } else {
    add_fact(facts, collector, "rapl_joules_total", nullptr, "joules",
             FactStatus::NotAvailable, "sysfs:/sys/class/powercap");
  }
  return facts;
}

}  // namespace hwpersonal
