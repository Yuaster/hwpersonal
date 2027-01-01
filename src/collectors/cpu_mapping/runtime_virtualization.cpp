/*
 * Runtime virtualization CPU facts. The CPU-set/affinity reader lives in
 * src/platform/linux/affinity.cpp and is adapted from hwloc 2.16.0
 * (BSD-3-Clause; see docs/licenses/hwloc-COPYING).
 */

#include "hwpersonal/runtime_collectors.hpp"

#include <algorithm>

#include "hwpersonal/utils/json_helpers.hpp"
#include "hwpersonal/platform/api.hpp"
#include "hwpersonal/platform/linux_capabilities.hpp"

namespace hwpersonal {

CpuVirtualizationRuntimeCollector::CpuVirtualizationRuntimeCollector()
    : RuntimeCollectorBase("cpu_virtualization_runtime") {}

platform::RuntimeSampleMask CpuVirtualizationRuntimeCollector::sample_sources() const {
  return platform::kSampleProcStat;
}

FactList CpuVirtualizationRuntimeCollector::run(
    const CollectionConfig& config,
    const RuntimeCollectionContext& context) const {
  FactList facts;
  const std::vector<int> allowed = platform::read_allowed_cpus();
  const std::vector<int> online = platform::online_cpus();

  if (config.enabled("cpu_virtualization_runtime", "allowed_cpu_mask")) {
    if (!allowed.empty()) {
      add_fact(facts, "cpu_virtualization_runtime", "allowed_cpu_mask",
               int_vector_to_json(allowed), "list", FactStatus::Ok,
               "sched_getaffinity(0)", "effective");
    } else {
      add_fact(facts, "cpu_virtualization_runtime", "allowed_cpu_mask", nullptr, "list",
               FactStatus::NotAvailable, "sched_getaffinity(0)", "effective");
    }
  }

  if (config.enabled("cpu_virtualization_runtime", "vcpu_count")) {
    if (!allowed.empty()) {
      add_fact(facts, "cpu_virtualization_runtime", "vcpu_count",
               static_cast<int>(allowed.size()), "count", FactStatus::Ok,
               "sched_getaffinity(0)", "effective");
    } else {
      add_fact(facts, "cpu_virtualization_runtime", "vcpu_count", nullptr, "count",
               FactStatus::NotAvailable, "sched_getaffinity(0)", "effective");
    }
  }

  if (config.enabled("cpu_virtualization_runtime", "visible_online_cpu_count")) {
    if (!online.empty()) {
      add_fact(facts, "cpu_virtualization_runtime", "visible_online_cpu_count",
               static_cast<int>(online.size()), "count", FactStatus::Ok,
               "sysfs:/sys/devices/system/cpu/online", "effective");
    } else {
      add_fact(facts, "cpu_virtualization_runtime", "visible_online_cpu_count", nullptr,
               "count", FactStatus::NotAvailable,
               "sysfs:/sys/devices/system/cpu/online", "effective");
    }
  }

  if (config.enabled("cpu_virtualization_runtime", "overcommit_ratio")) {
    if (!allowed.empty() && !online.empty()) {
      add_fact(facts, "cpu_virtualization_runtime", "overcommit_ratio",
               static_cast<double>(allowed.size()) / static_cast<double>(online.size()),
               "ratio", FactStatus::Ok, "sched_getaffinity(0),sysfs:online", "effective");
    } else {
      add_fact(facts, "cpu_virtualization_runtime", "overcommit_ratio", nullptr, "ratio",
               FactStatus::NotAvailable, "sched_getaffinity(0),sysfs:online", "effective");
    }
  }

  if (config.enabled("cpu_virtualization_runtime", "steal_percent")) {
    auto pair = context.sample_cache ? context.sample_cache->proc_stat_pair()
                                     : std::optional<std::pair<
                                           platform::ProcStatSample,
                                           platform::ProcStatSample>>{};
    if (pair) {
      const auto& before = pair->first.total;
      const auto& after = pair->second.total;
      const auto sum = [](const platform::CpuTimes& t) {
        return t.user + t.nice + t.system + t.idle + t.iowait + t.irq + t.softirq +
               t.steal;
      };
      const long long total_delta = sum(after) - sum(before);
      const long long steal_delta = after.steal - before.steal;
      if (total_delta > 0 && steal_delta >= 0) {
        add_fact(facts, "cpu_virtualization_runtime", "steal_percent",
                 static_cast<double>(steal_delta) * 100.0 /
                     static_cast<double>(total_delta),
                 "percent", FactStatus::Ok, "/proc/stat", "effective");
      } else {
        add_fact(facts, "cpu_virtualization_runtime", "steal_percent", nullptr, "percent",
                 FactStatus::NotAvailable, "/proc/stat", "effective");
      }
    } else {
      add_fact(facts, "cpu_virtualization_runtime", "steal_percent", nullptr, "percent",
               FactStatus::NotAvailable, "/proc/stat", "effective");
    }
  }

  if (config.enabled("cpu_virtualization_runtime", "sample_window_ms")) {
    add_fact(facts, "cpu_virtualization_runtime", "sample_window_ms",
             context.sample_window_ms, "ms", FactStatus::Ok, "runtime");
  }

  return facts;
}

}  // namespace hwpersonal
