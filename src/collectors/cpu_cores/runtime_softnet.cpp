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
 * collector/softnet_linux.go (Apache-2.0; see docs/licenses/node-exporter-LICENSE).
 * Per-CPU softnet statistics read from Linux /proc/net/softnet_stat.
 */

#include "hwpersonal/runtime_collectors.hpp"

#include <string>

#include "hwpersonal/platform/linux/runtime.hpp"

namespace hwpersonal {

CpuSoftnetRuntimeCollector::CpuSoftnetRuntimeCollector()
    : RuntimeCollectorBase("cpu_softnet_runtime") {}

FactList CpuSoftnetRuntimeCollector::run(
    const CollectionConfig& config,
    const RuntimeCollectionContext& context) const {
  (void)context;
  FactList facts;
  const std::string collector = "cpu_softnet_runtime";
  const auto stats = platform::linux::read_softnet_stat();
  auto add = [&](const char* metric, const char* unit,
                 unsigned long long platform::linux::SoftnetStat::*member) {
    if (!config.enabled(collector, metric)) return;
    JsonValue values = JsonValue::object();
    if (stats) {
      for (const auto& [cpu, stat] : *stats) {
        values["cpu" + std::to_string(cpu)] = stat.*member;
      }
    }
    if (!values.empty()) {
      add_fact(facts, collector, metric, std::move(values), unit, FactStatus::Ok,
               "procfs:/proc/net/softnet_stat");
    } else {
      add_fact(facts, collector, metric, nullptr, unit, FactStatus::NotAvailable,
               "procfs:/proc/net/softnet_stat");
    }
  };
  add("processed_total", "count", &platform::linux::SoftnetStat::processed);
  add("dropped_total", "count", &platform::linux::SoftnetStat::dropped);
  add("times_squeezed_total", "count", &platform::linux::SoftnetStat::time_squeezed);
  add("cpu_collision_total", "count", &platform::linux::SoftnetStat::cpu_collision);
  add("received_rps_total", "count", &platform::linux::SoftnetStat::received_rps);
  add("flow_limit_count_total", "count", &platform::linux::SoftnetStat::flow_limit_count);
  add("backlog_len", "count", &platform::linux::SoftnetStat::backlog_len);
  return facts;
}

}  // namespace hwpersonal
