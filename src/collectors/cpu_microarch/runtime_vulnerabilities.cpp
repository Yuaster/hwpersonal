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
 * Adapted from prometheus/node_exporter collector/cpu_vulnerabilities_linux.go
 * and prometheus/procfs sysfs/vulnerability.go (see
 * docs/licenses/node-exporter-LICENSE). Reads CPU vulnerability mitigation state
 * from sysfs:/sys/devices/system/cpu/vulnerabilities.
 */

#include "hwpersonal/runtime_collectors.hpp"

#include <string>

#include "hwpersonal/platform/linux/runtime.hpp"

namespace hwpersonal {

CpuVulnerabilitiesRuntimeCollector::CpuVulnerabilitiesRuntimeCollector()
    : RuntimeCollectorBase("cpu_vulnerabilities_runtime") {}

FactList CpuVulnerabilitiesRuntimeCollector::run(
    const CollectionConfig& config,
    const RuntimeCollectionContext& context) const {
  (void)context;
  FactList facts;
  const std::string collector = "cpu_vulnerabilities_runtime";
  if (!config.enabled(collector, "cpu_vulnerabilities_info")) {
    return facts;
  }

  const auto vulnerabilities = platform::linux::read_cpu_vulnerabilities();
  JsonValue table = JsonValue::object();
  if (vulnerabilities) {
    for (const auto& vulnerability : *vulnerabilities) {
      JsonValue row = JsonValue::object();
      row["state"] = vulnerability.state;
      row["mitigation"] = vulnerability.mitigation;
      table[vulnerability.codename] = std::move(row);
    }
  }
  if (!table.empty()) {
    add_fact(facts, collector, "cpu_vulnerabilities_info", std::move(table), "table",
             FactStatus::Ok, "sysfs:/sys/devices/system/cpu/vulnerabilities");
  } else {
    add_fact(facts, collector, "cpu_vulnerabilities_info", nullptr, "table",
             FactStatus::NotAvailable,
             "sysfs:/sys/devices/system/cpu/vulnerabilities");
  }
  return facts;
}

}  // namespace hwpersonal
