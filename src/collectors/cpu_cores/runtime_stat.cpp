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
 * collector/stat_linux.go (Apache-2.0; see docs/licenses/node-exporter-LICENSE).
 * Global CPU/system statistics read from Linux /proc/stat.
 */

#include "hwpersonal/runtime_collectors.hpp"

#include <string>

#include "hwpersonal/platform/linux/runtime.hpp"

namespace hwpersonal {

CpuStatRuntimeCollector::CpuStatRuntimeCollector()
    : RuntimeCollectorBase("cpu_stat_runtime") {}

FactList CpuStatRuntimeCollector::run(
    const CollectionConfig& config,
    const RuntimeCollectionContext& context) const {
  (void)context;
  FactList facts;
  const std::string collector = "cpu_stat_runtime";
  const auto stat = platform::linux::read_proc_stat();

  auto add_scalar = [&](const char* metric, long long value, const char* unit) {
    if (!config.enabled(collector, metric)) return;
    if (stat && value >= 0) {
      add_fact(facts, collector, metric, value, unit, FactStatus::Ok,
               "procfs:/proc/stat");
    } else {
      add_fact(facts, collector, metric, nullptr, unit, FactStatus::NotAvailable,
               "procfs:/proc/stat");
    }
  };
  add_scalar("intr_total", stat ? stat->intr_total : -1, "count");
  add_scalar("context_switches_total", stat ? stat->context_switches : -1, "count");
  add_scalar("forks_total", stat ? stat->processes_created : -1, "count");
  add_scalar("boot_time_seconds", stat ? stat->boot_time_seconds : -1, "seconds");
  add_scalar("procs_running", stat ? stat->procs_running : -1, "count");
  add_scalar("procs_blocked", stat ? stat->procs_blocked : -1, "count");

  if (config.enabled(collector, "softirqs_total")) {
    static const char* kSoftirqNames[] = {
        "hi", "timer", "net_tx", "net_rx", "block",
        "block_iopoll", "tasklet", "sched", "hrtimer", "rcu",
    };
    JsonValue values = JsonValue::object();
    if (stat && stat->has_softirq) {
      for (size_t i = 0; i < stat->softirq_total.size(); ++i) {
        values[kSoftirqNames[i]] = stat->softirq_total[i];
      }
    }
    if (!values.empty()) {
      add_fact(facts, collector, "softirqs_total", std::move(values), "count",
               FactStatus::Ok, "procfs:/proc/stat");
    } else {
      add_fact(facts, collector, "softirqs_total", nullptr, "count",
               FactStatus::NotAvailable, "procfs:/proc/stat");
    }
  }
  return facts;
}

}  // namespace hwpersonal
