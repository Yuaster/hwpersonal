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
 * Runtime scheduling/isolation CPU facts: cgroup cpuset, isolated/nohz_full
 * lists, current process scheduler policy/priority/nice, SMT state and IRQ
 * affinity masks from Linux procfs/sysfs and sched_* system calls. cpu_isolated
 * is adapted from prometheus/node_exporter collector/cpu_linux.go (Apache-2.0;
 * see docs/licenses/node-exporter-LICENSE).
 */

#include "hwpersonal/runtime_collectors.hpp"

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "hwpersonal/platform/linux/affinity.hpp"
#include "hwpersonal/platform/linux/runtime.hpp"
#include "hwpersonal/platform/linux/sysfs.hpp"
#include "hwpersonal/utils/json_helpers.hpp"

namespace hwpersonal {

CpuIsolationRuntimeCollector::CpuIsolationRuntimeCollector()
    : RuntimeCollectorBase("cpu_isolation_runtime") {}

FactList CpuIsolationRuntimeCollector::run(
    const CollectionConfig& config,
    const RuntimeCollectionContext& context) const {
  (void)context;
  FactList facts;
  const std::string collector = "cpu_isolation_runtime";

  if (config.enabled(collector, "cpuset_cpus_effective")) {
    const auto cpuset = platform::linux::read_cgroup_cpuset_effective();
    if (cpuset && !cpuset->empty()) {
      add_fact(facts, collector, "cpuset_cpus_effective", int_vector_to_json(*cpuset),
               "list", FactStatus::Ok,
               "cgroup:" + platform::linux::cgroup_v2_dir().value_or("/sys/fs/cgroup") +
                   "/cpuset.cpus.effective",
               "effective");
    } else {
      const auto allowed = platform::linux::read_allowed_cpus();
      if (!allowed.empty()) {
        add_fact(facts, collector, "cpuset_cpus_effective", int_vector_to_json(allowed),
                 "list", FactStatus::Ok, "sched_getaffinity(0)", "effective");
      } else {
        add_fact(facts, collector, "cpuset_cpus_effective", nullptr, "list",
                 FactStatus::NotAvailable, "sched_getaffinity(0)", "effective");
      }
    }
  }

  if (config.enabled(collector, "isolated_cpus")) {
    const auto cpus = platform::linux::read_isolated_cpus();
    const std::string source =
        platform::linux::path_exists("/sys/devices/system/cpu/isolated")
            ? "sysfs:/sys/devices/system/cpu/isolated"
            : "procfs:/proc/cmdline(isolcpus)";
    add_fact(facts, collector, "isolated_cpus", int_vector_to_json(cpus), "list",
             FactStatus::Ok, source);
  }

  if (config.enabled(collector, "nohz_full_cpus")) {
    const auto cpus = platform::linux::read_nohz_full_cpus();
    const std::string source =
        platform::linux::path_exists("/sys/devices/system/cpu/nohz_full")
            ? "sysfs:/sys/devices/system/cpu/nohz_full"
            : "procfs:/proc/cmdline(nohz_full)";
    add_fact(facts, collector, "nohz_full_cpus", int_vector_to_json(cpus), "list",
             FactStatus::Ok, source);
  }

  if (config.enabled(collector, "cpu_isolated")) {
    const auto isolated = platform::linux::read_isolated_cpus();
    const auto online = platform::linux::online_cpus();
    JsonValue values = JsonValue::object();
    const bool has_isolated_source =
        platform::linux::path_exists("/sys/devices/system/cpu/isolated") ||
        !isolated.empty();
    if (has_isolated_source) {
      for (int cpu : online) {
        values["cpu" + std::to_string(cpu)] =
            std::find(isolated.begin(), isolated.end(), cpu) != isolated.end();
      }
    }
    if (!values.empty()) {
      add_fact(facts, collector, "cpu_isolated", std::move(values), "table",
               FactStatus::Ok, "sysfs:/sys/devices/system/cpu/isolated");
    } else {
      add_fact(facts, collector, "cpu_isolated", nullptr, "table",
               FactStatus::NotAvailable, "sysfs:/sys/devices/system/cpu/isolated");
    }
  }

  const auto scheduler = platform::linux::read_self_scheduler_info();
  if (config.enabled(collector, "scheduler_policy")) {
    if (scheduler) {
      add_fact(facts, collector, "scheduler_policy", scheduler->policy, "enum",
               FactStatus::Ok, "sched_getscheduler(0)");
    } else {
      add_fact(facts, collector, "scheduler_policy", nullptr, "enum",
               FactStatus::NotAvailable, "sched_getscheduler(0)");
    }
  }
  if (config.enabled(collector, "scheduler_priority")) {
    if (scheduler) {
      add_fact(facts, collector, "scheduler_priority", scheduler->priority, "count",
               FactStatus::Ok, "sched_getparam(0)");
    } else {
      add_fact(facts, collector, "scheduler_priority", nullptr, "count",
               FactStatus::NotAvailable, "sched_getparam(0)");
    }
  }
  if (config.enabled(collector, "nice")) {
    if (scheduler) {
      add_fact(facts, collector, "nice", scheduler->nice, "count", FactStatus::Ok,
               "getpriority(PRIO_PROCESS,0)");
    } else {
      add_fact(facts, collector, "nice", nullptr, "count", FactStatus::NotAvailable,
               "getpriority(PRIO_PROCESS,0)");
    }
  }

  if (config.enabled(collector, "smt_active")) {
    if (const auto active = platform::linux::read_integer_file(
            "/sys/devices/system/cpu/smt/active")) {
      add_fact(facts, collector, "smt_active", *active != 0, "bool", FactStatus::Ok,
               "sysfs:/sys/devices/system/cpu/smt/active");
    } else {
      add_fact(facts, collector, "smt_active", nullptr, "bool",
               FactStatus::NotAvailable, "sysfs:/sys/devices/system/cpu/smt/active");
    }
  }

  const auto irq = platform::linux::read_irq_affinities();
  if (config.enabled(collector, "irq_affinity")) {
    if (irq) {
      JsonValue table = JsonValue::object();
      for (const auto& [name, cpus] : irq->per_irq) {
        table[name] = int_vector_to_json(cpus);
      }
      add_fact(facts, collector, "irq_affinity", std::move(table), "table",
               FactStatus::Ok, "/proc/irq/*/smp_affinity_list");
    } else {
      add_fact(facts, collector, "irq_affinity", nullptr, "table",
               FactStatus::NotAvailable, "/proc/irq/*/smp_affinity_list");
    }
  }
  if (config.enabled(collector, "default_irq_affinity")) {
    if (irq && irq->default_affinity) {
      add_fact(facts, collector, "default_irq_affinity",
               int_vector_to_json(*irq->default_affinity), "list", FactStatus::Ok,
               "procfs:/proc/irq/default_smp_affinity");
    } else {
      add_fact(facts, collector, "default_irq_affinity", nullptr, "list",
               FactStatus::NotAvailable, "procfs:/proc/irq/default_smp_affinity");
    }
  }

  return facts;
}

}  // namespace hwpersonal
