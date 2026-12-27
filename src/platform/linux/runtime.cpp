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
 * Dynamic CPU scheduler/stat/softirq/softnet/interrupt/thermal/RAPL/resctrl
 * readers are adapted from prometheus/node_exporter (Apache-2.0; see
 * docs/licenses/node-exporter-LICENSE and docs/sources.md). Other readers wrap
 * Linux procfs/sysfs and system calls for the runtime CPU facts described in
 * hardware.md. They use the project's existing procfs/sysfs helpers from
 * platform/linux/sysfs.hpp.
 */

#include "hwpersonal/platform/linux/runtime.hpp"

#include <sched.h>
#include <sys/resource.h>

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

#include "hwpersonal/platform/linux/sysfs.hpp"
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

std::optional<SelfProcessStat> read_self_process_stat() {
  std::ifstream in("/proc/self/stat");
  if (!in) {
    return std::nullopt;
  }
  std::string line;
  std::getline(in, line);
  const auto close = line.find_last_of(')');
  if (close == std::string::npos) {
    return std::nullopt;
  }
  std::istringstream rest(line.substr(close + 1));
  std::vector<std::string> fields;
  std::string token;
  while (rest >> token) {
    fields.push_back(token);
  }
  // fields[0] is state (field 3); utime/stime are fields 14 and 15.
  if (fields.size() <= 12) {
    return std::nullopt;
  }
  const auto utime = parse_ll(fields[11]);
  const auto stime = parse_ll(fields[12]);
  if (!utime || !stime) {
    return std::nullopt;
  }
  SelfProcessStat result;
  result.utime_ticks = *utime;
  result.stime_ticks = *stime;
  return result;
}

std::optional<std::string> cgroup_v2_dir() {
  const std::string root = "/sys/fs/cgroup";
  const auto text = read_text_file("/proc/self/cgroup");
  if (text) {
    std::istringstream lines(*text);
    std::string line;
    while (std::getline(lines, line)) {
      if (line.rfind("0::", 0) != 0) {
        continue;
      }
      const std::string rel = line.substr(3);
      std::string dir = root;
      if (!rel.empty() && rel != "/") {
        if (rel.front() == '/') {
          dir += rel;
        } else {
          dir += "/" + rel;
        }
      }
      if (path_exists(dir)) {
        return dir;
      }
    }
  }
  if (path_exists(root)) {
    return root;
  }
  return std::nullopt;
}

std::optional<std::string> read_cgroup_text(const std::string& filename) {
  const auto dir = cgroup_v2_dir();
  if (!dir) {
    return std::nullopt;
  }
  return read_text_file(*dir + "/" + filename);
}

std::optional<CgroupCpuStat> read_cgroup_cpu_stat() {
  const auto text = read_cgroup_text("cpu.stat");
  if (!text) {
    return std::nullopt;
  }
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
  if (!saw_any) {
    return std::nullopt;
  }
  return stat;
}

std::optional<CgroupCpuMax> read_cgroup_cpu_max() {
  const auto text = read_cgroup_text("cpu.max");
  if (!text || text->empty()) {
    return std::nullopt;
  }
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

std::optional<long long> read_cgroup_cpu_weight() {
  const auto text = read_cgroup_text("cpu.weight");
  if (!text) {
    return std::nullopt;
  }
  return parse_ll(trim(*text));
}

std::optional<std::vector<int>> read_cgroup_cpuset_effective() {
  const auto text = read_cgroup_text("cpuset.cpus.effective");
  if (!text) {
    return std::nullopt;
  }
  return parse_cpu_list(*text);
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


std::optional<SchedulerInfo> read_self_scheduler_info() {
  const int policy = sched_getscheduler(0);
  if (policy < 0) {
    return std::nullopt;
  }
  SchedulerInfo info;
  switch (policy) {
    case SCHED_OTHER:
      info.policy = "OTHER";
      break;
    case SCHED_BATCH:
      info.policy = "BATCH";
      break;
    case SCHED_IDLE:
      info.policy = "IDLE";
      break;
    case SCHED_FIFO:
      info.policy = "FIFO";
      break;
    case SCHED_RR:
      info.policy = "RR";
      break;
#ifdef SCHED_DEADLINE
    case SCHED_DEADLINE:
      info.policy = "DEADLINE";
      break;
#endif
    default:
      info.policy = "UNKNOWN";
      break;
  }
  sched_param param {};
  if (sched_getparam(0, &param) == 0) {
    info.priority = param.sched_priority;
  }
  errno = 0;
  const int nice_value = getpriority(PRIO_PROCESS, 0);
  if (errno == 0) {
    info.nice = nice_value;
  }
  return info;
}

std::optional<IrqAffinityInfo> read_irq_affinities() {
  if (!path_exists("/proc/irq")) {
    return std::nullopt;
  }
  IrqAffinityInfo info;
  for (const auto& entry : list_directory("/proc/irq")) {
    char* end = nullptr;
    const unsigned long irq = std::strtoul(entry.c_str(), &end, 10);
    if (end == entry.c_str() || *end != '\0') {
      continue;
    }
    const std::string path = "/proc/irq/" + entry + "/smp_affinity_list";
    if (!path_exists(path)) {
      continue;
    }
    info.per_irq[std::to_string(irq)] = read_path_as_cpulist(path);
  }
  if (path_exists("/proc/irq/default_smp_affinity")) {
    info.default_affinity = read_path_as_cpumask("/proc/irq/default_smp_affinity");
  }
  if (info.per_irq.empty() && !info.default_affinity) {
    return std::nullopt;
  }
  return info;
}











RuntimeSampleCache::RuntimeSampleCache(long long sample_window_ms)
    : sample_window_ms_(sample_window_ms) {}

void RuntimeSampleCache::ensure_sampled() const {
  if (sampled_) {
    return;
  }
  sampled_ = true;
  if (sample_window_ms_ <= 0) {
    return;
  }
  const auto proc_first = read_proc_stat();
  const auto cgroup_first = read_cgroup_cpu_stat();
  std::this_thread::sleep_for(std::chrono::milliseconds(sample_window_ms_));
  const auto proc_second = read_proc_stat();
  const auto cgroup_second = read_cgroup_cpu_stat();
  if (proc_first && proc_second) {
    proc_stat_pair_.emplace(*proc_first, *proc_second);
  }
  if (cgroup_first && cgroup_second) {
    cgroup_stat_pair_.emplace(*cgroup_first, *cgroup_second);
  }
}

const std::optional<std::pair<ProcStatSample, ProcStatSample>>&
RuntimeSampleCache::proc_stat_pair() const {
  ensure_sampled();
  return proc_stat_pair_;
}

const std::optional<std::pair<CgroupCpuStat, CgroupCpuStat>>&
RuntimeSampleCache::cgroup_cpu_stat_pair() const {
  ensure_sampled();
  return cgroup_stat_pair_;
}

}  // namespace hwpersonal::platform::linux
