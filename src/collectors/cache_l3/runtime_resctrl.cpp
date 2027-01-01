/*
 * Copyright The Prometheus Authors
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
 * collector/resctrl_linux.go (Apache-2.0; see docs/licenses/node-exporter-LICENSE).
 * Intel RDT / AMD PQoS / Arm MPAM cache and memory bandwidth monitoring from
 * the Linux resctrl filesystem (/sys/fs/resctrl/mon_data).
 */

#include "hwpersonal/runtime_collectors.hpp"

#include <string>
#include "hwpersonal/platform/api.hpp"
#include "hwpersonal/platform/linux_capabilities.hpp"


namespace hwpersonal {

CpuResctrlRuntimeCollector::CpuResctrlRuntimeCollector()
    : RuntimeCollectorBase("cpu_resctrl_runtime") {}

FactList CpuResctrlRuntimeCollector::run(
    const CollectionConfig& config,
    const RuntimeCollectionContext& context) const {
  (void)context;
  FactList facts;
  const std::string collector = "cpu_resctrl_runtime";
  if (!config.enabled(collector, "resctrl_memory_bandwidth_bytes_total") &&
      !config.enabled(collector, "resctrl_llc_occupancy_bytes")) {
    return facts;
  }

  const auto domains = platform::read_resctrl_l3_domains();
  JsonValue bandwidth = JsonValue::object();
  JsonValue occupancy = JsonValue::object();
  if (domains) {
    for (const auto& domain : *domains) {
      if (domain.mbm_total_bytes || domain.mbm_local_bytes) {
        JsonValue row = JsonValue::object();
        row["total_bytes"] =
            domain.mbm_total_bytes ? JsonValue(*domain.mbm_total_bytes) : JsonValue(nullptr);
        row["local_bytes"] =
            domain.mbm_local_bytes ? JsonValue(*domain.mbm_local_bytes) : JsonValue(nullptr);
        bandwidth[domain.id] = std::move(row);
      }
      if (domain.llc_occupancy) {
        occupancy[domain.id] = *domain.llc_occupancy;
      }
    }
  }

  if (config.enabled(collector, "resctrl_memory_bandwidth_bytes_total")) {
    if (!bandwidth.empty()) {
      add_fact(facts, collector, "resctrl_memory_bandwidth_bytes_total",
               std::move(bandwidth), "bytes", FactStatus::Ok,
               "sysfs:/sys/fs/resctrl/mon_data");
    } else {
      add_fact(facts, collector, "resctrl_memory_bandwidth_bytes_total", nullptr, "bytes",
               FactStatus::NotAvailable, "sysfs:/sys/fs/resctrl/mon_data");
    }
  }
  if (config.enabled(collector, "resctrl_llc_occupancy_bytes")) {
    if (!occupancy.empty()) {
      add_fact(facts, collector, "resctrl_llc_occupancy_bytes", std::move(occupancy),
               "bytes", FactStatus::Ok, "sysfs:/sys/fs/resctrl/mon_data");
    } else {
      add_fact(facts, collector, "resctrl_llc_occupancy_bytes", nullptr, "bytes",
               FactStatus::NotAvailable, "sysfs:/sys/fs/resctrl/mon_data");
    }
  }
  return facts;
}

}  // namespace hwpersonal
