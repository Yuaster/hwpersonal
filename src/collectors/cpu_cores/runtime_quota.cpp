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
 * (/sys/fs/cgroup/.../cpu.max, cpu.weight, cpu.stat) with cgroup v1 fallback
 * (cpu.cfs_quota_us, cpu.shares, cpuacct.*) and /proc/pressure/cpu.
 * Adapted from prometheus/node_exporter collector/pressure_linux.go
 * (Apache-2.0; see docs/licenses/node-exporter-LICENSE).
 */

#include "hwpersonal/runtime_collectors.hpp"

#include <optional>
#include <string>
#include <utility>
#include "hwpersonal/platform/api.hpp"
#include "hwpersonal/platform/linux_capabilities.hpp"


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

platform::RuntimeSampleMask CpuQuotaRuntimeCollector::sample_sources() const {
  return platform::kSampleCgroupCpuStat;
}

FactList CpuQuotaRuntimeCollector::run(const CollectionConfig& config,
                                       const RuntimeCollectionContext& context) const {
  FactList facts;
  const std::string collector = "cpu_quota_runtime";
  const auto cgroup_dir = platform::cgroup_v2_dir();
  const std::string cgroup_base = cgroup_dir ? *cgroup_dir : "/sys/fs/cgroup";

  if (config.enabled(collector, "sample_window_ms")) {
    add_fact(facts, collector, "sample_window_ms", context.sample_window_ms, "ms",
             FactStatus::Ok, "runtime");
  }

  const auto cpu_max = platform::read_cgroup_cpu_max();
  if (config.enabled(collector, "cpu_max")) {
    if (cpu_max) {
      add_fact(facts, collector, "cpu_max", cpu_max->raw, "string", FactStatus::Ok,
               "cgroup:" + cgroup_base + "/cpu.max");
    } else {
      add_fact(facts, collector, "cpu_max", nullptr, "string", FactStatus::NotAvailable,
               "cgroup:" + cgroup_base + "/cpu.max");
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

  const auto weight = platform::read_cgroup_cpu_weight();
  if (config.enabled(collector, "cpu_weight")) {
    add_optional_number(facts, collector, "cpu_weight", weight, "count",
                        "cgroup:" + cgroup_base + "/cpu.weight");
  }

  const auto stat = platform::read_cgroup_cpu_stat();
  auto add_stat = [&](const char* metric, const char* unit,
                      long long platform::CgroupCpuStat::*member) {
    if (!config.enabled(collector, metric)) return;
    if (stat) {
      add_fact(facts, collector, metric, (*stat).*member, unit, FactStatus::Ok,
               "cgroup:" + cgroup_base + "/cpu.stat");
    } else {
      add_fact(facts, collector, metric, nullptr, unit, FactStatus::NotAvailable,
               "cgroup:" + cgroup_base + "/cpu.stat");
    }
  };
  add_stat("nr_periods", "count", &platform::CgroupCpuStat::nr_periods);
  add_stat("nr_throttled", "count", &platform::CgroupCpuStat::nr_throttled);
  add_stat("throttled_usec", "us", &platform::CgroupCpuStat::throttled_usec);

  if (config.enabled(collector, "throttle_ratio")) {
    auto pair = context.sample_cache ? context.sample_cache->cgroup_cpu_stat_pair()
                                     : std::optional<std::pair<
                                           platform::CgroupCpuStat,
                                           platform::CgroupCpuStat>>{};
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

  const auto psi = platform::read_cpu_pressure();
  const auto add_psi = [&](const char* metric, const std::string& unit,
                           const platform::PsiStats& stats, auto member) {
    if (!config.enabled(collector, metric)) return;
    if (psi && stats.present) {
      add_fact(facts, collector, metric, stats.*member, unit, FactStatus::Ok,
               "/proc/pressure/cpu");
    } else {
      add_fact(facts, collector, metric, nullptr, unit, FactStatus::NotAvailable,
               "/proc/pressure/cpu");
    }
  };
  const platform::PsiStats empty_psi;
  const auto& some = psi ? psi->some : empty_psi;
  const auto& full = psi ? psi->full : empty_psi;
  add_psi("psi_some_avg10", "percent", some, &platform::PsiStats::avg10);
  add_psi("psi_some_avg60", "percent", some, &platform::PsiStats::avg60);
  add_psi("psi_some_avg300", "percent", some, &platform::PsiStats::avg300);
  add_psi("psi_full_avg10", "percent", full, &platform::PsiStats::avg10);
  add_psi("psi_full_avg60", "percent", full, &platform::PsiStats::avg60);
  add_psi("psi_full_avg300", "percent", full, &platform::PsiStats::avg300);

  return facts;
}

}  // namespace hwpersonal
