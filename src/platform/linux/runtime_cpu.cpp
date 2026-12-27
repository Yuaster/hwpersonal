/*
 * Copyright The Prometheus Authors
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
 * Linux dynamic CPU identity/frequency/vulnerability readers adapted from
 * prometheus/node_exporter and prometheus/procfs (see docs/sources.md).
 */

#include "hwpersonal/platform/linux/runtime.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "hwpersonal/platform/linux/sysfs.hpp"
#include "runtime_internal.hpp"

namespace hwpersonal::platform::linux {

using detail::parse_ll;

std::optional<std::map<int, CpufreqCpuInfo>> read_cpufreq_cpu_info() {
  std::map<int, CpufreqCpuInfo> result;
  for (int cpu : online_cpus()) {
    const std::string base =
        "/sys/devices/system/cpu/cpu" + std::to_string(cpu) + "/cpufreq";
    if (!path_exists(base)) continue;
    CpufreqCpuInfo info;
    info.cpuinfo_cur_freq = read_integer_file(base + "/cpuinfo_cur_freq");
    info.cpuinfo_avg_freq = read_integer_file(base + "/cpuinfo_avg_freq");
    info.cpuinfo_min_freq = read_integer_file(base + "/cpuinfo_min_freq");
    info.cpuinfo_max_freq = read_integer_file(base + "/cpuinfo_max_freq");
    info.scaling_cur_freq = read_integer_file(base + "/scaling_cur_freq");
    info.scaling_min_freq = read_integer_file(base + "/scaling_min_freq");
    info.scaling_max_freq = read_integer_file(base + "/scaling_max_freq");
    if (const auto text = read_text_file(base + "/scaling_available_governors")) {
      info.available_governors = *text;
    }
    if (const auto text = read_text_file(base + "/scaling_driver")) {
      info.driver = *text;
    }
    if (const auto text = read_text_file(base + "/scaling_governor")) {
      info.governor = *text;
    }
    if (const auto text = read_text_file(base + "/energy_performance_preference")) {
      info.epp = *text;
    }
    if (!info.cpuinfo_cur_freq && !info.cpuinfo_avg_freq &&
        !info.cpuinfo_min_freq && !info.cpuinfo_max_freq &&
        !info.scaling_cur_freq && !info.scaling_min_freq &&
        !info.scaling_max_freq && info.governor.empty()) {
      continue;
    }
    result[cpu] = std::move(info);
  }
  if (result.empty()) return std::nullopt;
  return result;
}

std::optional<std::vector<ProcCpuInfoEntry>> read_proc_cpuinfo() {
  std::ifstream in("/proc/cpuinfo");
  if (!in) {
    return std::nullopt;
  }
  std::vector<ProcCpuInfoEntry> entries;
  ProcCpuInfoEntry current;
  bool has_current = false;
  auto flush = [&]() {
    if (has_current && current.cpu >= 0) {
      entries.push_back(std::move(current));
    }
    current = ProcCpuInfoEntry{};
    has_current = false;
  };
  std::string line;
  while (std::getline(in, line)) {
    if (trim(line).empty()) {
      flush();
      continue;
    }
    const auto colon = line.find(':');
    if (colon == std::string::npos) continue;
    const std::string key = trim(line.substr(0, colon));
    const std::string value = trim(line.substr(colon + 1));
    if (key == "processor") {
      flush();
      if (const auto cpu = parse_ll(value); cpu && *cpu >= 0) {
        current.cpu = static_cast<int>(*cpu);
        has_current = true;
      }
      continue;
    }
    if (!has_current) continue;
    if (key == "physical id") {
      current.physical_id = value;
    } else if (key == "core id") {
      current.core_id = value;
    } else if (key == "vendor_id") {
      current.vendor_id = value;
    } else if (key == "cpu family") {
      current.cpu_family = value;
    } else if (key == "model") {
      current.model = value;
    } else if (key == "model name") {
      current.model_name = value;
    } else if (key == "microcode") {
      current.microcode = value;
    } else if (key == "stepping") {
      current.stepping = value;
    } else if (key == "cache size") {
      current.cache_size = value;
    } else if (key == "cpu MHz") {
      std::istringstream mhz_in(value);
      double mhz = 0.0;
      if (mhz_in >> mhz && mhz > 0.0) {
        current.cpu_mhz_khz = static_cast<long long>(mhz * 1000.0);
      }
    } else if (key == "flags" || key == "Features") {
      std::istringstream flag_in(value);
      std::string flag;
      while (flag_in >> flag) current.flags.push_back(flag);
    } else if (key == "bugs") {
      std::istringstream bug_in(value);
      std::string bug;
      while (bug_in >> bug) current.bugs.push_back(bug);
    }
  }
  flush();
  if (entries.empty()) return std::nullopt;
  return entries;
}

std::optional<std::vector<CpuVulnerabilityInfo>> read_cpu_vulnerabilities() {
  const std::string base = "/sys/devices/system/cpu/vulnerabilities";
  if (!path_exists(base)) {
    return std::nullopt;
  }
  std::vector<CpuVulnerabilityInfo> result;
  for (const auto& entry : list_directory(base)) {
    const auto raw = read_text_file(base + "/" + entry);
    if (!raw) continue;
    CpuVulnerabilityInfo info;
    info.codename = entry;
    const std::string content = trim(*raw);
    std::string lower = content;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    auto rest_after_first_word = [&content]() {
      std::istringstream in(content);
      std::string first;
      if (!(in >> first)) return std::string{};
      std::string rest;
      std::string token;
      while (in >> token) {
        if (!rest.empty()) rest += ' ';
        rest += token;
      }
      return rest;
    };
    if (lower.rfind("not affected", 0) == 0) {
      info.state = "not affected";
    } else if (lower.rfind("vulnerable", 0) == 0) {
      info.state = "vulnerable";
      info.mitigation = rest_after_first_word();
    } else if (lower.rfind("mitigation", 0) == 0) {
      info.state = "mitigation";
      info.mitigation = rest_after_first_word();
    } else if (lower.rfind("unknown", 0) == 0) {
      info.state = "unknown";
      info.mitigation = rest_after_first_word();
    } else {
      info.state = "unknown";
      info.mitigation = content;
    }
    result.push_back(std::move(info));
  }
  if (result.empty()) return std::nullopt;
  return result;
}

}  // namespace hwpersonal::platform::linux
