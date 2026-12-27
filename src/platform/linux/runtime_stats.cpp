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
 * Linux dynamic scheduler/softirq/softnet/interrupt readers adapted from
 * prometheus/node_exporter and prometheus/procfs (see docs/sources.md).
 */

#include "hwpersonal/platform/linux/runtime.hpp"

#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "hwpersonal/platform/linux/sysfs.hpp"
#include "runtime_internal.hpp"

namespace hwpersonal::platform::linux {

using detail::parse_ll;

std::optional<std::map<int, SchedstatCpu>> read_schedstat() {
  std::ifstream in("/proc/schedstat");
  if (!in) {
    return std::nullopt;
  }
  std::map<int, SchedstatCpu> result;
  std::string line;
  while (std::getline(in, line)) {
    std::istringstream row(line);
    std::string cpu_token;
    if (!(row >> cpu_token) || cpu_token.rfind("cpu", 0) != 0 || cpu_token.size() <= 3) {
      continue;
    }
    const auto id = parse_ll(cpu_token.substr(3));
    if (!id || *id < 0) {
      continue;
    }
    std::vector<long long> values;
    long long value = 0;
    while (row >> value) {
      values.push_back(value);
    }
    // /proc/schedstat: cpuN <6 legacy fields> running_ns waiting_ns timeslices.
    if (values.size() < 9) {
      continue;
    }
    SchedstatCpu stat;
    stat.running_nanoseconds = values[6];
    stat.waiting_nanoseconds = values[7];
    stat.timeslices = values[8];
    result[static_cast<int>(*id)] = stat;
  }
  if (result.empty()) {
    return std::nullopt;
  }
  return result;
}

std::optional<SoftirqInfo> read_softirqs() {
  std::ifstream in("/proc/softirqs");
  if (!in) {
    return std::nullopt;
  }
  std::string line;
  if (!std::getline(in, line)) {
    return std::nullopt;
  }
  std::vector<int> cpu_ids;
  {
    std::istringstream header(line);
    std::string token;
    while (header >> token) {
      if (token.rfind("CPU", 0) == 0 && token.size() > 3) {
        if (const auto id = parse_ll(token.substr(3))) {
          cpu_ids.push_back(static_cast<int>(*id));
        }
      }
    }
  }
  if (cpu_ids.empty()) {
    return std::nullopt;
  }
  SoftirqInfo info;
  while (std::getline(in, line)) {
    const auto colon = line.find(':');
    if (colon == std::string::npos) {
      continue;
    }
    const std::string type = trim(line.substr(0, colon));
    std::istringstream values(line.substr(colon + 1));
    for (int cpu : cpu_ids) {
      long long value = 0;
      if (!(values >> value)) {
        break;
      }
      info.per_cpu[cpu][type] = value;
    }
  }
  if (info.per_cpu.empty()) {
    return std::nullopt;
  }
  return info;
}

std::optional<std::map<int, SoftnetStat>> read_softnet_stat() {
  std::ifstream in("/proc/net/softnet_stat");
  if (!in) {
    return std::nullopt;
  }
  std::map<int, SoftnetStat> result;
  std::string line;
  int line_index = 0;
  while (std::getline(in, line)) {
    std::istringstream row(line);
    std::vector<std::string> columns;
    std::string token;
    while (row >> token) {
      columns.push_back(token);
    }
    if (columns.size() < 9) {
      continue;
    }
    const auto parse_hex = [](const std::string& text) -> unsigned long long {
      char* end = nullptr;
      errno = 0;
      const unsigned long long value = std::strtoull(text.c_str(), &end, 16);
      return (errno == 0 && end != text.c_str()) ? value : 0;
    };
    SoftnetStat stat;
    stat.processed = parse_hex(columns[0]);
    stat.dropped = parse_hex(columns[1]);
    stat.time_squeezed = parse_hex(columns[2]);
    stat.cpu_collision = parse_hex(columns[8]);
    if (columns.size() >= 10) {
      stat.received_rps = parse_hex(columns[9]);
    }
    if (columns.size() >= 11) {
      stat.flow_limit_count = parse_hex(columns[10]);
    }
    int cpu_index = line_index;
    if (columns.size() >= 13) {
      stat.backlog_len = parse_hex(columns[11]);
      cpu_index = static_cast<int>(parse_hex(columns[12]));
    }
    stat.cpu = cpu_index;
    result[cpu_index] = stat;
    ++line_index;
  }
  if (result.empty()) {
    return std::nullopt;
  }
  return result;
}

std::optional<std::map<std::string, InterruptInfo>> read_interrupts() {
  std::ifstream in("/proc/interrupts");
  if (!in) {
    return std::nullopt;
  }
  std::string line;
  if (!std::getline(in, line)) {
    return std::nullopt;
  }
  std::vector<int> cpu_ids;
  {
    std::istringstream header(line);
    std::string token;
    while (header >> token) {
      if (token.rfind("CPU", 0) == 0 && token.size() > 3) {
        if (const auto id = parse_ll(token.substr(3))) {
          cpu_ids.push_back(static_cast<int>(*id));
        }
      }
    }
  }
  if (cpu_ids.empty()) {
    return std::nullopt;
  }
  std::map<std::string, InterruptInfo> result;
  while (std::getline(in, line)) {
    const auto colon = line.find(':');
    if (colon == std::string::npos) {
      continue;
    }
    InterruptInfo info;
    info.name = trim(line.substr(0, colon));
    std::istringstream row(line.substr(colon + 1));
    std::vector<std::string> fields;
    std::string token;
    while (row >> token) {
      fields.push_back(token);
    }
    if (fields.size() < cpu_ids.size() + 1) {
      continue;
    }
    for (size_t i = 0; i < cpu_ids.size(); ++i) {
      char* end = nullptr;
      errno = 0;
      const long long value = std::strtoll(fields[i].c_str(), &end, 10);
      if (errno == 0 && end != fields[i].c_str()) {
        info.per_cpu[cpu_ids[i]] = value;
      }
    }
    bool numeric_name = !info.name.empty();
    for (char c : info.name) {
      if (!std::isdigit(static_cast<unsigned char>(c))) {
        numeric_name = false;
        break;
      }
    }
    std::string remainder;
    const size_t start = cpu_ids.size() + (numeric_name ? 1 : 0);
    for (size_t i = start; i < fields.size(); ++i) {
      if (!remainder.empty()) remainder += ' ';
      remainder += fields[i];
    }
    if (numeric_name && cpu_ids.size() < fields.size()) {
      info.info = fields[cpu_ids.size()];
      info.devices = remainder;
    } else {
      info.info = remainder;
    }
    result[info.name] = std::move(info);
  }
  if (result.empty()) {
    return std::nullopt;
  }
  return result;
}

}  // namespace hwpersonal::platform::linux
