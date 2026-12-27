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
 * Runtime cgroup CPU quota/throttling and CPU PSI facts from Linux cgroup v2
 * (/sys/fs/cgroup/.../cpu.max, cpu.weight, cpu.stat) and
 * /proc/pressure/cpu. The pressure waiting-seconds metric is adapted from
 * prometheus/node_exporter collector/pressure_linux.go (Apache-2.0; see
 * docs/licenses/node-exporter-LICENSE).
 */

#include "hwpersonal/runtime_collectors.hpp"

#include <optional>
#include <string>
#include <utility>

#include "hwpersonal/platform/linux/runtime.hpp"

namespace hwpersonal {
namespace {

template <typename T>
void add_optional_number(FactList& facts,
                         const std::string& collector,
                         const char* metric,
                         const std::optional<T>& value,
                         const std::string& unit,
                         const std::string& source) {
  if (value) {
    add_fact(facts, collector, metric, *value, unit, FactStatus::Ok, source);
  } else {
    add_fact(facts, collector, metric, nullptr, unit, FactStatus::NotAvailable, source);
  }
}

}  // namespace

CpuQuotaRuntimeCollector::CpuQuotaRuntimeCollector()
    : RuntimeCollectorBase("cpu_quota_runtime") {}

FactList CpuQuotaRuntimeCollector::run(const CollectionConfig& config,
                                       const RuntimeCollectionContext& context) const {
  FactList facts;
  const std::string collector = "cpu_quota_runtime";
  const auto cgroup_dir = platform::linux::cgroup_v2_dir();
  const std::string cgroup_base = cgroup_dir ? *cgroup_dir : "/sys/fs/cgroup";

  if (config.enabled(collector, "sample_window_ms")) {
    add_fact(facts, collector, "sample_window_ms", context.sample_window_ms, "ms",
             FactStatus::Ok, "runtime");
  }

  if (config.enabled(collector, "cgroup_path")) {
    if (cgroup_dir) {
      add_fact(facts, collector, "cgroup_path", *cgroup_dir, "string", FactStatus::Ok,
               "/proc/self/cgroup");
    } else {
      add_fact(facts, collector, "cgroup_path", nullptr, "string",
               FactStatus::NotAvailable, "/proc/self/cgroup");
    }
  }

  const auto cpu_max = platform::linux::read_cgroup_cpu_max();
  if (config.enabled(collector, "cpu_max")) {
    if (cpu_max) {
      add_fact(facts, collector, "cpu_max", cpu_max->raw, "string", FactStatus::Ok,
               "cgroup:" + cgroup_base + "/cpu.max");
    } else {
      add_fact(facts, collector, "cpu_max", nullptr, "string", FactStatus::NotAvailable,
               "cgroup:" + cgroup_base + "/cpu.max");
    }
  }
  if (config.enabled(collector, "cpu_max_quota_us")) {
    if (cpu_max && !cpu_max->unlimited) {
      add_fact(facts, collector, "cpu_max_quota_us", cpu_max->quota_us, "us",
               FactStatus::Ok, "cgroup:" + cgroup_base + "/cpu.max");
    } else {
      add_fact(facts, collector, "cpu_max_quota_us", nullptr, "us",
               FactStatus::NotAvailable, "cgroup:" + cgroup_base + "/cpu.max");
    }
  }
  if (config.enabled(collector, "cpu_max_period_us")) {
    if (cpu_max && cpu_max->period_us > 0) {
      add_fact(facts, collector, "cpu_max_period_us", cpu_max->period_us, "us",
               FactStatus::Ok, "cgroup:" + cgroup_base + "/cpu.max");
    } else {
      add_fact(facts, collector, "cpu_max_period_us", nullptr, "us",
               FactStatus::NotAvailable, "cgroup:" + cgroup_base + "/cpu.max");
    }
  }
  if (config.enabled(collector, "cpu_quota_cores")) {
    if (cpu_max && !cpu_max->unlimited && cpu_max->quota_us > 0 &&
        cpu_max->period_us > 0) {
      add_fact(facts, collector, "cpu_quota_cores",
               static_cast<double>(cpu_max->quota_us) /
                   static_cast<double>(cpu_max->period_us),
               "cores", FactStatus::Ok, "derived:cpu.max");
    } else {
      add_fact(facts, collector, "cpu_quota_cores", nullptr, "cores",
               FactStatus::NotAvailable, "derived:cpu.max");
    }
  }

  const auto weight = platform::linux::read_cgroup_cpu_weight();
  if (config.enabled(collector, "cpu_weight")) {
    add_optional_number(facts, collector, "cpu_weight", weight, "count",
                        "cgroup:" + cgroup_base + "/cpu.weight");
  }

  const auto stat = platform::linux::read_cgroup_cpu_stat();
  auto add_stat = [&](const char* metric, const char* unit,
                      long long platform::linux::CgroupCpuStat::*member) {
    if (!config.enabled(collector, metric)) return;
    if (stat) {
      add_fact(facts, collector, metric, (*stat).*member, unit, FactStatus::Ok,
               "cgroup:" + cgroup_base + "/cpu.stat");
    } else {
      add_fact(facts, collector, metric, nullptr, unit, FactStatus::NotAvailable,
               "cgroup:" + cgroup_base + "/cpu.stat");
    }
  };
  add_stat("nr_periods", "count", &platform::linux::CgroupCpuStat::nr_periods);
  add_stat("nr_throttled", "count", &platform::linux::CgroupCpuStat::nr_throttled);
  add_stat("throttled_usec", "us", &platform::linux::CgroupCpuStat::throttled_usec);
  add_stat("usage_usec", "us", &platform::linux::CgroupCpuStat::usage_usec);
  add_stat("user_usec", "us", &platform::linux::CgroupCpuStat::user_usec);
  add_stat("system_usec", "us", &platform::linux::CgroupCpuStat::system_usec);

  if (config.enabled(collector, "throttle_ratio")) {
    auto pair = context.sample_cache ? context.sample_cache->cgroup_cpu_stat_pair()
                                     : std::optional<std::pair<
                                           platform::linux::CgroupCpuStat,
                                           platform::linux::CgroupCpuStat>>{};
    if (pair) {
      const long long periods = pair->second.nr_periods - pair->first.nr_periods;
      const long long throttled = pair->second.nr_throttled - pair->first.nr_throttled;
      if (periods > 0 && throttled >= 0) {
        add_fact(facts, collector, "throttle_ratio",
                 static_cast<double>(throttled) / static_cast<double>(periods),
                 "ratio", FactStatus::Ok, "cgroup:" + cgroup_base + "/cpu.stat",
                 "effective");
      } else {
        add_fact(facts, collector, "throttle_ratio", nullptr, "ratio",
                 FactStatus::NotAvailable, "cgroup:" + cgroup_base + "/cpu.stat",
                 "effective");
      }
    } else {
      add_fact(facts, collector, "throttle_ratio", nullptr, "ratio",
               FactStatus::NotAvailable, "cgroup:" + cgroup_base + "/cpu.stat",
               "effective");
    }
  }

  const auto psi = platform::linux::read_cpu_pressure();
  const auto add_psi = [&](const char* metric, const std::string& unit,
                           const platform::linux::PsiStats& stats, auto member) {
    if (!config.enabled(collector, metric)) return;
    if (psi && stats.present) {
      add_fact(facts, collector, metric, stats.*member, unit, FactStatus::Ok,
               "/proc/pressure/cpu");
    } else {
      add_fact(facts, collector, metric, nullptr, unit, FactStatus::NotAvailable,
               "/proc/pressure/cpu");
    }
  };
  const platform::linux::PsiStats empty_psi;
  const auto& some = psi ? psi->some : empty_psi;
  const auto& full = psi ? psi->full : empty_psi;
  add_psi("psi_some_avg10", "percent", some, &platform::linux::PsiStats::avg10);
  add_psi("psi_some_avg60", "percent", some, &platform::linux::PsiStats::avg60);
  add_psi("psi_some_avg300", "percent", some, &platform::linux::PsiStats::avg300);
  add_psi("psi_some_total_us", "us", some, &platform::linux::PsiStats::total_us);
  add_psi("psi_full_avg10", "percent", full, &platform::linux::PsiStats::avg10);
  add_psi("psi_full_avg60", "percent", full, &platform::linux::PsiStats::avg60);
  add_psi("psi_full_avg300", "percent", full, &platform::linux::PsiStats::avg300);
  add_psi("psi_full_total_us", "us", full, &platform::linux::PsiStats::total_us);

  if (config.enabled(collector, "pressure_cpu_waiting_seconds_total")) {
    if (psi && psi->some.present) {
      add_fact(facts, collector, "pressure_cpu_waiting_seconds_total",
               static_cast<double>(psi->some.total_us) / 1000000.0, "seconds",
               FactStatus::Ok, "/proc/pressure/cpu");
    } else {
      add_fact(facts, collector, "pressure_cpu_waiting_seconds_total", nullptr, "seconds",
               FactStatus::NotAvailable, "/proc/pressure/cpu");
    }
  }

  return facts;
}

}  // namespace hwpersonal
