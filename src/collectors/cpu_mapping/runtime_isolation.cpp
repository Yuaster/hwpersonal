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
 * Runtime isolation CPU facts: cgroup cpuset, isolated/nohz_full lists and
 * SMT state from Linux procfs/sysfs.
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

  return facts;
}

}  // namespace hwpersonal
