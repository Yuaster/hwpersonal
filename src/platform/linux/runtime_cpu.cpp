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
 * Linux dynamic CPU identity readers adapted from prometheus/node_exporter and
 * prometheus/procfs (see docs/sources.md).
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

}  // namespace hwpersonal::platform::linux
