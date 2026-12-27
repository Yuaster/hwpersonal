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
 * collector/thermal_zone_linux.go (Apache-2.0; see docs/licenses/node-exporter-LICENSE).
 * Thermal zone temperatures and cooling device states from Linux thermal sysfs.
 */

#include "hwpersonal/runtime_collectors.hpp"

#include <string>

#include "hwpersonal/platform/linux/runtime.hpp"

namespace hwpersonal {

CpuThermalRuntimeCollector::CpuThermalRuntimeCollector()
    : RuntimeCollectorBase("cpu_thermal_runtime") {}

FactList CpuThermalRuntimeCollector::run(
    const CollectionConfig& config,
    const RuntimeCollectionContext& context) const {
  (void)context;
  FactList facts;
  const std::string collector = "cpu_thermal_runtime";

  if (config.enabled(collector, "thermal_zone_temp_celsius")) {
    const auto zones = platform::linux::read_thermal_zones();
    JsonValue table = JsonValue::object();
    if (zones) {
      for (const auto& zone : *zones) {
        JsonValue row = JsonValue::object();
        row["type"] = zone.type;
        row["temp_celsius"] = zone.temp_celsius;
        table[zone.name] = std::move(row);
      }
    }
    if (!table.empty()) {
      add_fact(facts, collector, "thermal_zone_temp_celsius", std::move(table), "table",
               FactStatus::Ok, "sysfs:/sys/class/thermal/thermal_zone*");
    } else {
      add_fact(facts, collector, "thermal_zone_temp_celsius", nullptr, "table",
               FactStatus::NotAvailable, "sysfs:/sys/class/thermal/thermal_zone*");
    }
  }

  if (config.enabled(collector, "cooling_device_cur_state") ||
      config.enabled(collector, "cooling_device_max_state")) {
    const auto devices = platform::linux::read_cooling_devices();
    JsonValue cur = JsonValue::object();
    JsonValue max = JsonValue::object();
    if (devices) {
      for (const auto& device : *devices) {
        JsonValue cur_row = JsonValue::object();
        cur_row["type"] = device.type;
        cur_row["cur_state"] = device.cur_state;
        cur[device.name] = std::move(cur_row);
        JsonValue max_row = JsonValue::object();
        max_row["type"] = device.type;
        max_row["max_state"] = device.max_state;
        max[device.name] = std::move(max_row);
      }
    }
    if (config.enabled(collector, "cooling_device_cur_state")) {
      if (!cur.empty()) {
        add_fact(facts, collector, "cooling_device_cur_state", std::move(cur), "table",
                 FactStatus::Ok, "sysfs:/sys/class/thermal/cooling_device*");
      } else {
        add_fact(facts, collector, "cooling_device_cur_state", nullptr, "table",
                 FactStatus::NotAvailable, "sysfs:/sys/class/thermal/cooling_device*");
      }
    }
    if (config.enabled(collector, "cooling_device_max_state")) {
      if (!max.empty()) {
        add_fact(facts, collector, "cooling_device_max_state", std::move(max), "table",
                 FactStatus::Ok, "sysfs:/sys/class/thermal/cooling_device*");
      } else {
        add_fact(facts, collector, "cooling_device_max_state", nullptr, "table",
                 FactStatus::NotAvailable, "sysfs:/sys/class/thermal/cooling_device*");
      }
    }
  }
  return facts;
}

}  // namespace hwpersonal
