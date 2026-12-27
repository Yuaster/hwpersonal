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
 * Adapted from prometheus/node_exporter collector/cpu_linux.go updateInfo()
 * and flag/bug info helpers (see docs/licenses/node-exporter-LICENSE). Reads
 * /proc/cpuinfo CPU identity, flags and bugs.
 */

#include "hwpersonal/runtime_collectors.hpp"

#include <string>

#include "hwpersonal/platform/linux/runtime.hpp"

namespace hwpersonal {

CpuInfoRuntimeCollector::CpuInfoRuntimeCollector()
    : RuntimeCollectorBase("cpu_info_runtime") {}

FactList CpuInfoRuntimeCollector::run(
    const CollectionConfig& config,
    const RuntimeCollectionContext& context) const {
  (void)context;
  FactList facts;
  const std::string collector = "cpu_info_runtime";
  const auto entries = platform::linux::read_proc_cpuinfo();

  if (config.enabled(collector, "cpu_info")) {
    JsonValue table = JsonValue::object();
    if (entries) {
      for (const auto& entry : *entries) {
        JsonValue row = JsonValue::object();
        row["package"] = entry.physical_id;
        row["core"] = entry.core_id;
        row["vendor"] = entry.vendor_id;
        row["family"] = entry.cpu_family;
        row["model"] = entry.model;
        row["model_name"] = entry.model_name;
        row["microcode"] = entry.microcode;
        row["stepping"] = entry.stepping;
        row["cachesize"] = entry.cache_size;
        table["cpu" + std::to_string(entry.cpu)] = std::move(row);
      }
    }
    if (!table.empty()) {
      add_fact(facts, collector, "cpu_info", std::move(table), "table", FactStatus::Ok,
               "procfs:/proc/cpuinfo");
    } else {
      add_fact(facts, collector, "cpu_info", nullptr, "table",
               FactStatus::NotAvailable, "procfs:/proc/cpuinfo");
    }
  }

  if (config.enabled(collector, "cpu_flags") || config.enabled(collector, "cpu_bugs")) {
    JsonValue flags = JsonValue::array();
    JsonValue bugs = JsonValue::array();
    if (entries && !entries->empty()) {
      for (const auto& flag : entries->front().flags) flags.push_back(flag);
      for (const auto& bug : entries->front().bugs) bugs.push_back(bug);
    }
    if (config.enabled(collector, "cpu_flags")) {
      if (!flags.empty()) {
        add_fact(facts, collector, "cpu_flags", std::move(flags), "list",
                 FactStatus::Ok, "procfs:/proc/cpuinfo(flags)");
      } else {
        add_fact(facts, collector, "cpu_flags", nullptr, "list",
                 FactStatus::NotAvailable, "procfs:/proc/cpuinfo(flags)");
      }
    }
    if (config.enabled(collector, "cpu_bugs")) {
      if (!bugs.empty()) {
        add_fact(facts, collector, "cpu_bugs", std::move(bugs), "list",
                 FactStatus::Ok, "procfs:/proc/cpuinfo(bugs)");
      } else {
        add_fact(facts, collector, "cpu_bugs", nullptr, "list",
                 FactStatus::NotAvailable, "procfs:/proc/cpuinfo(bugs)");
      }
    }
  }
  return facts;
}

}  // namespace hwpersonal
