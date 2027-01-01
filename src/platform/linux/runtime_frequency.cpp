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
 * Runtime cpufreq and scaling governor readers adapted from
 * prometheus/node_exporter collector/cpufreq_linux.go (Apache-2.0; see
 * docs/licenses/node-exporter-LICENSE and docs/sources.md).
 */

#include "platform/linux/runtime.hpp"

#include <algorithm>
#include <sstream>
#include <string>
#include <vector>

#include "platform/linux/sysfs.hpp"

namespace hwpersonal::platform::linux {
namespace {

std::optional<long long> read_positive_khz(const std::string& path) {
  const auto value = read_integer_file(path);
  if (!value || *value <= 0) return std::nullopt;
  return value;
}

bool read_frequency_dir(const std::string& base, CpuFrequencyRuntimeInfo& info) {
  bool any = false;
  auto take = [&](std::optional<long long>& target, const char* filename) {
    if (const auto value = read_positive_khz(base + "/" + filename)) {
      target = *value;
      any = true;
    }
  };
  take(info.cpuinfo_current_frequency_khz, "cpuinfo_cur_freq");
  take(info.cpuinfo_average_frequency_khz, "cpuinfo_avg_freq");
  take(info.cpuinfo_min_frequency_khz, "cpuinfo_min_freq");
  take(info.cpuinfo_max_frequency_khz, "cpuinfo_max_freq");
  take(info.scaling_current_frequency_khz, "scaling_cur_freq");
  take(info.scaling_min_frequency_khz, "scaling_min_freq");
  take(info.scaling_max_frequency_khz, "scaling_max_freq");

  if (const auto governor = read_text_file(base + "/scaling_governor");
      governor && !governor->empty()) {
    info.scaling_governor = *governor;
    any = true;
  }
  if (const auto governors = read_text_file(base + "/scaling_available_governors");
      governors && !governors->empty()) {
    std::istringstream in(*governors);
    std::string name;
    while (in >> name) info.scaling_available_governors.push_back(name);
    std::sort(info.scaling_available_governors.begin(),
              info.scaling_available_governors.end());
    info.scaling_available_governors.erase(
        std::unique(info.scaling_available_governors.begin(),
                    info.scaling_available_governors.end()),
        info.scaling_available_governors.end());
    if (!info.scaling_available_governors.empty()) any = true;
  }
  return any;
}

void fill_missing(CpuFrequencyRuntimeInfo& target, const CpuFrequencyRuntimeInfo& source) {
  if (!target.cpuinfo_current_frequency_khz) {
    target.cpuinfo_current_frequency_khz = source.cpuinfo_current_frequency_khz;
  }
  if (!target.cpuinfo_average_frequency_khz) {
    target.cpuinfo_average_frequency_khz = source.cpuinfo_average_frequency_khz;
  }
  if (!target.cpuinfo_min_frequency_khz) {
    target.cpuinfo_min_frequency_khz = source.cpuinfo_min_frequency_khz;
  }
  if (!target.cpuinfo_max_frequency_khz) {
    target.cpuinfo_max_frequency_khz = source.cpuinfo_max_frequency_khz;
  }
  if (!target.scaling_current_frequency_khz) {
    target.scaling_current_frequency_khz = source.scaling_current_frequency_khz;
  }
  if (!target.scaling_min_frequency_khz) {
    target.scaling_min_frequency_khz = source.scaling_min_frequency_khz;
  }
  if (!target.scaling_max_frequency_khz) {
    target.scaling_max_frequency_khz = source.scaling_max_frequency_khz;
  }
  if (!target.scaling_governor) target.scaling_governor = source.scaling_governor;
  if (target.scaling_available_governors.empty()) {
    target.scaling_available_governors = source.scaling_available_governors;
  }
}

}  // namespace

std::map<int, CpuFrequencyRuntimeInfo> read_cpu_frequency_runtime() {
  std::map<int, CpuFrequencyRuntimeInfo> result;
  for (int cpu : online_cpus()) {
    const std::string base = "/sys/devices/system/cpu/cpu" + std::to_string(cpu) +
                             "/cpufreq";
    if (!path_exists(base)) continue;
    CpuFrequencyRuntimeInfo info;
    if (read_frequency_dir(base, info)) {
      result[cpu] = std::move(info);
    }
  }

  // Some kernels only expose policy directories, with per-CPU directories
  // absent or incomplete. Fill missing CPUs from policy*/related_cpus.
  const std::string policy_root = "/sys/devices/system/cpu/cpufreq";
  for (const auto& entry : list_directory(policy_root)) {
    if (entry.rfind("policy", 0) != 0) continue;
    const std::string base = policy_root + "/" + entry;
    CpuFrequencyRuntimeInfo info;
    if (!read_frequency_dir(base, info)) continue;
    std::vector<int> cpus;
    for (const char* filename : {"related_cpus", "affected_cpus"}) {
      if (const auto text = read_text_file(base + "/" + filename)) {
        cpus = parse_cpu_list(*text);
        if (!cpus.empty()) break;
      }
    }
    for (int cpu : cpus) {
      auto it = result.find(cpu);
      if (it == result.end()) {
        result[cpu] = info;
      } else {
        fill_missing(it->second, info);
      }
    }
  }
  return result;
}

}  // namespace hwpersonal::platform::linux
