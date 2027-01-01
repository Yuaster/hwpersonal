/*
 * Copyright The Prometheus Authors (node_exporter-derived portions)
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
 * Dynamic Linux CPU runtime readers.
 *
 * Procfs/stat/cgroup CPU and pressure readers are adapted from
 * prometheus/node_exporter (Apache-2.0; see docs/licenses/node-exporter-LICENSE
 * and docs/sources.md). Cgroup readers prefer the unified cgroup v2 hierarchy
 * and fall back to cgroup v1 controller files on hybrid or legacy systems. Other readers wrap Linux procfs/sysfs and system calls
 * for the runtime CPU facts described in hardware.md. They use the project's
 * existing procfs/sysfs helpers from platform/linux/sysfs.hpp.
 */

#include "platform/linux/runtime.hpp"
#include "platform/linux/storage.hpp"

#include <sched.h>
#include <sys/resource.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "platform/linux/sysfs.hpp"
#include "runtime_internal.hpp"

namespace hwpersonal::platform::linux {

using detail::parse_ll;

namespace {

bool read_cpu_times(std::istringstream& in, CpuTimes& times) {
  if (!(in >> times.user >> times.nice >> times.system >> times.idle >> times.iowait >>
        times.irq >> times.softirq >> times.steal)) {
    return false;
  }
  if (!(in >> times.guest)) {
    times.guest = 0;
  }
  if (!(in >> times.guest_nice)) {
    times.guest_nice = 0;
  }
  return true;
}

std::vector<int> parse_cmdline_cpu_list(const std::string& key) {
  const auto cmdline = read_text_file("/proc/cmdline");
  if (!cmdline) {
    return {};
  }
  std::istringstream tokens(*cmdline);
  std::string token;
  while (tokens >> token) {
    const auto pos = token.find('=');
    if (pos == std::string::npos || token.substr(0, pos) != key) {
      continue;
    }
    std::string value = token.substr(pos + 1);
    // Handle isolcpus=domain,0-3 / managed_irq,0-3 style prefixes.
    const auto comma = value.find(',');
    if (comma != std::string::npos) {
      const std::string prefix = value.substr(0, comma);
      if (!prefix.empty() && !std::isdigit(static_cast<unsigned char>(prefix[0]))) {
        value = value.substr(comma + 1);
      }
    }
    return parse_cpu_list(value);
  }
  return {};
}

}  // namespace

std::optional<ProcStatSample> read_proc_stat() {
  std::ifstream in("/proc/stat");
  if (!in) {
    return std::nullopt;
  }
  ProcStatSample sample;
  std::string line;
  bool saw_cpu = false;
  while (std::getline(in, line)) {
    std::istringstream row(line);
    std::string key;
    if (!(row >> key)) {
      continue;
    }
    if (key == "cpu") {
      if (read_cpu_times(row, sample.total)) {
        saw_cpu = true;
      }
    } else if (key.rfind("cpu", 0) == 0 && key.size() > 3) {
      const auto id = parse_ll(key.substr(3));
      if (id && *id >= 0) {
        CpuTimes times;
        if (read_cpu_times(row, times)) {
          sample.per_cpu[static_cast<int>(*id)] = times;
        }
      }
    } else if (key == "procs_running") {
      long long value = 0;
      if (row >> value) sample.procs_running = value;
    } else if (key == "procs_blocked") {
      long long value = 0;
      if (row >> value) sample.procs_blocked = value;
    } else if (key == "intr") {
      long long value = 0;
      if (row >> value) sample.intr_total = value;
    } else if (key == "ctxt") {
      long long value = 0;
      if (row >> value) sample.context_switches = value;
    } else if (key == "processes") {
      long long value = 0;
      if (row >> value) sample.processes_created = value;
    } else if (key == "btime") {
      long long value = 0;
      if (row >> value) sample.boot_time_seconds = value;
    } else if (key == "softirq") {
      // /proc/stat first prints the sum of all softirq vectors, followed by
      // the ten individual vectors (hi, timer, net_tx, net_rx, block,
      // irq_poll, tasklet, sched, hrtimer, rcu).
      long long total = 0;
      if (!(row >> total)) continue;
      bool complete = true;
      for (size_t i = 0; i < sample.softirq_total.size(); ++i) {
        long long value = 0;
        if (!(row >> value)) {
          complete = false;
          break;
        }
        sample.softirq_total[i] = value;
      }
      sample.has_softirq = complete;
    }
  }
  if (!saw_cpu && sample.per_cpu.empty()) {
    return std::nullopt;
  }
  return sample;
}

std::optional<CpuPressureSample> read_cpu_pressure() {
  std::ifstream in("/proc/pressure/cpu");
  if (!in) {
    return std::nullopt;
  }
  CpuPressureSample sample;
  std::string line;
  while (std::getline(in, line)) {
    std::istringstream row(line);
    std::string kind;
    if (!(row >> kind)) {
      continue;
    }
    PsiStats* target = nullptr;
    if (kind == "some") {
      target = &sample.some;
    } else if (kind == "full") {
      target = &sample.full;
    } else {
      continue;
    }
    target->present = true;
    std::string token;
    while (row >> token) {
      const auto eq = token.find('=');
      if (eq == std::string::npos) continue;
      const std::string key = token.substr(0, eq);
      const std::string value = token.substr(eq + 1);
      if (key == "avg10") {
        target->avg10 = std::strtod(value.c_str(), nullptr);
      } else if (key == "avg60") {
        target->avg60 = std::strtod(value.c_str(), nullptr);
      } else if (key == "avg300") {
        target->avg300 = std::strtod(value.c_str(), nullptr);
      } else if (key == "total") {
        if (const auto v = parse_ll(value)) target->total_us = *v;
      }
    }
  }
  if (!sample.some.present && !sample.full.present) {
    return std::nullopt;
  }
  return sample;
}

std::optional<LoadAverageSample> read_loadavg() {
  std::ifstream in("/proc/loadavg");
  if (!in) {
    return std::nullopt;
  }
  LoadAverageSample sample;
  std::string running;
  if (!(in >> sample.load1 >> sample.load5 >> sample.load15 >> running)) {
    return std::nullopt;
  }
  const auto slash = running.find('/');
  if (slash != std::string::npos) {
    const auto r = parse_ll(running.substr(0, slash));
    const auto t = parse_ll(running.substr(slash + 1));
    if (r) sample.running = *r;
    if (t) sample.total = *t;
  }
  return sample;
}

namespace {

std::optional<std::string> cgroup_mount_root(const std::string& fs_type,
                                             const std::string& controller) {
  for (const auto& mount : read_mount_info()) {
    if (mount.fs_type != fs_type || mount.mount_point.empty()) continue;
    if (!controller.empty()) {
      bool matched = false;
      std::istringstream options(mount.super_options);
      std::string token;
      while (std::getline(options, token, ',')) {
        if (token == controller) {
          matched = true;
          break;
        }
      }
      if (!matched) continue;
    }
    return mount.mount_point;
  }
  return std::nullopt;
}

std::optional<std::string> cgroup_self_relative_path(bool unified,
                                                     const std::string& controller) {
  const auto text = read_text_file("/proc/self/cgroup");
  if (!text) return std::nullopt;
  std::istringstream lines(*text);
  std::string line;
  while (std::getline(lines, line)) {
    if (unified) {
      if (line.rfind("0::", 0) == 0) return line.substr(3);
      continue;
    }
    const auto first = line.find(':');
    if (first == std::string::npos) continue;
    const auto second = line.find(':', first + 1);
    if (second == std::string::npos) continue;
    const std::string controllers = line.substr(first + 1, second - first - 1);
    bool matched = false;
    std::istringstream tokens(controllers);
    std::string token;
    while (std::getline(tokens, token, ',')) {
      if (token == controller) {
        matched = true;
        break;
      }
    }
    if (matched) return line.substr(second + 1);
  }
  return std::nullopt;
}

std::optional<std::string> join_cgroup_path(const std::string& root,
                                            const std::optional<std::string>& rel) {
  std::string dir = root;
  if (rel && !rel->empty() && *rel != "/") {
    if (rel->front() == '/') {
      dir += *rel;
    } else {
      dir += "/" + *rel;
    }
  }
  if (path_exists(dir)) return dir;
  if (path_exists(root)) return root;
  return std::nullopt;
}

}  // namespace

std::optional<std::string> cgroup_v2_dir() {
  const std::string root =
      cgroup_mount_root("cgroup2", "").value_or("/sys/fs/cgroup");
  return join_cgroup_path(root, cgroup_self_relative_path(true, ""));
}

std::optional<std::string> cgroup_v1_dir(const std::string& controller) {
  if (controller.empty()) return std::nullopt;
  const std::string root =
      cgroup_mount_root("cgroup", controller)
          .value_or("/sys/fs/cgroup/" + controller);
  return join_cgroup_path(root, cgroup_self_relative_path(false, controller));
}

std::optional<std::string> read_cgroup_text(const std::string& filename) {
  const auto dir = cgroup_v2_dir();
  if (!dir) {
    return std::nullopt;
  }
  return read_text_file(*dir + "/" + filename);
}

std::optional<CgroupCpuStat> read_cgroup_cpu_stat() {
  if (const auto text = read_cgroup_text("cpu.stat")) {
    CgroupCpuStat stat;
    std::istringstream lines(*text);
    std::string line;
    bool saw_any = false;
    while (std::getline(lines, line)) {
      std::istringstream row(line);
      std::string key;
      long long value = 0;
      if (!(row >> key >> value)) {
        continue;
      }
      saw_any = true;
      if (key == "usage_usec") stat.usage_usec = value;
      else if (key == "user_usec") stat.user_usec = value;
      else if (key == "system_usec") stat.system_usec = value;
      else if (key == "nr_periods") stat.nr_periods = value;
      else if (key == "nr_throttled") stat.nr_throttled = value;
      else if (key == "throttled_usec") stat.throttled_usec = value;
    }
    if (saw_any) return stat;
  }

  const auto dir = cgroup_v1_dir("cpu");
  if (!dir) return std::nullopt;
  CgroupCpuStat stat;
  bool saw_any = false;
  if (const auto text = read_text_file(*dir + "/cpu.stat")) {
    std::istringstream lines(*text);
    std::string line;
    while (std::getline(lines, line)) {
      std::istringstream row(line);
      std::string key;
      long long value = 0;
      if (!(row >> key >> value)) continue;
      if (key == "nr_periods") {
        stat.nr_periods = value;
        saw_any = true;
      } else if (key == "nr_throttled") {
        stat.nr_throttled = value;
        saw_any = true;
      } else if (key == "throttled_time") {
        stat.throttled_usec = value / 1000LL;
        saw_any = true;
      }
    }
  }
  if (const auto usage = read_integer_file(*dir + "/cpuacct.usage")) {
    stat.usage_usec = *usage / 1000LL;
    saw_any = true;
  }
  if (const auto text = read_text_file(*dir + "/cpuacct.stat")) {
    const long hz = sysconf(_SC_CLK_TCK);
    std::istringstream lines(*text);
    std::string line;
    while (std::getline(lines, line)) {
      std::istringstream row(line);
      std::string key;
      long long ticks = 0;
      if (!(row >> key >> ticks)) continue;
      if (key == "user") {
        stat.user_usec = hz > 0 ? ticks * 1000000LL / hz : ticks * 1000000LL;
        saw_any = true;
      } else if (key == "system") {
        stat.system_usec = hz > 0 ? ticks * 1000000LL / hz : ticks * 1000000LL;
        saw_any = true;
      }
    }
  }
  if (!saw_any) return std::nullopt;
  return stat;
}

std::optional<CgroupCpuMax> read_cgroup_cpu_max() {
  if (const auto text = read_cgroup_text("cpu.max"); text && !text->empty()) {
    CgroupCpuMax result;
    result.raw = *text;
    std::istringstream in(*text);
    std::string quota_token;
    std::string period_token;
    if (!(in >> quota_token)) {
      return std::nullopt;
    }
    if (quota_token == "max") {
      result.unlimited = true;
    } else {
      const auto quota = parse_ll(quota_token);
      if (!quota) return std::nullopt;
      result.unlimited = false;
      result.quota_us = *quota;
    }
    if (in >> period_token) {
      if (const auto period = parse_ll(period_token)) {
        result.period_us = *period;
      }
    }
    return result;
  }

  const auto dir = cgroup_v1_dir("cpu");
  if (!dir) return std::nullopt;
  const auto quota = read_integer_file(*dir + "/cpu.cfs_quota_us");
  if (!quota) return std::nullopt;
  const auto period = read_integer_file(*dir + "/cpu.cfs_period_us");
  CgroupCpuMax result;
  if (*quota < 0) {
    result.unlimited = true;
    result.raw = "max";
  } else {
    result.unlimited = false;
    result.quota_us = *quota;
    result.raw = std::to_string(*quota);
  }
  if (period) {
    result.period_us = *period;
    if (!result.raw.empty()) result.raw += " ";
    result.raw += std::to_string(*period);
  }
  return result;
}

std::optional<long long> read_cgroup_cpu_weight() {
  if (const auto text = read_cgroup_text("cpu.weight")) {
    return parse_ll(trim(*text));
  }
  const auto dir = cgroup_v1_dir("cpu");
  if (!dir) return std::nullopt;
  return read_integer_file(*dir + "/cpu.shares");
}

std::optional<std::vector<int>> read_cgroup_cpuset_effective() {
  if (const auto text = read_cgroup_text("cpuset.cpus.effective")) {
    return parse_cpu_list(*text);
  }
  const auto dir = cgroup_v1_dir("cpuset");
  if (!dir) return std::nullopt;
  for (const char* filename : {"cpuset.effective_cpus", "cpuset.cpus"}) {
    if (const auto text = read_text_file(*dir + "/" + filename)) {
      return parse_cpu_list(*text);
    }
  }
  return std::nullopt;
}

std::vector<int> read_isolated_cpus() {
  if (path_exists("/sys/devices/system/cpu/isolated")) {
    return read_path_as_cpulist("/sys/devices/system/cpu/isolated");
  }
  return parse_cmdline_cpu_list("isolcpus");
}

std::vector<int> read_nohz_full_cpus() {
  if (path_exists("/sys/devices/system/cpu/nohz_full")) {
    return read_path_as_cpulist("/sys/devices/system/cpu/nohz_full");
  }
  return parse_cmdline_cpu_list("nohz_full");
}










}  // namespace hwpersonal::platform::linux
