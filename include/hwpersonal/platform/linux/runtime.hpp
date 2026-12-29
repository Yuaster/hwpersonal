#pragma once

// Linux dynamic CPU readers; scheduler/stat/resctrl/cpuinfo/vulnerability
// interfaces are adapted from prometheus/node_exporter (Copyright The
// Prometheus Authors; Apache-2.0; see docs/licenses/node-exporter-LICENSE and
// docs/sources.md).

#include <array>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "hwpersonal/platform/linux/storage.hpp"

namespace hwpersonal::platform::linux {

struct CpuTimes {
  long long user = 0;
  long long nice = 0;
  long long system = 0;
  long long idle = 0;
  long long iowait = 0;
  long long irq = 0;
  long long softirq = 0;
  long long steal = 0;
  long long guest = 0;
  long long guest_nice = 0;
};

struct ProcStatSample {
  CpuTimes total;
  std::map<int, CpuTimes> per_cpu;
  long long procs_running = -1;
  long long procs_blocked = -1;
  long long intr_total = -1;
  long long context_switches = -1;
  long long processes_created = -1;
  long long boot_time_seconds = -1;
  std::array<long long, 10> softirq_total{};
  bool has_softirq = false;
};

std::optional<ProcStatSample> read_proc_stat();

struct PsiStats {
  bool present = false;
  double avg10 = 0.0;
  double avg60 = 0.0;
  double avg300 = 0.0;
  long long total_us = 0;
};

struct CpuPressureSample {
  PsiStats some;
  PsiStats full;
};

std::optional<CpuPressureSample> read_cpu_pressure();

struct LoadAverageSample {
  double load1 = 0.0;
  double load5 = 0.0;
  double load15 = 0.0;
  long long running = 0;
  long long total = 0;
};

std::optional<LoadAverageSample> read_loadavg();

struct CgroupCpuStat {
  long long usage_usec = -1;
  long long user_usec = -1;
  long long system_usec = -1;
  long long nr_periods = -1;
  long long nr_throttled = -1;
  long long throttled_usec = -1;
};

struct CgroupCpuMax {
  bool unlimited = true;
  long long quota_us = -1;
  long long period_us = -1;
  std::string raw;
};

std::optional<std::string> cgroup_v2_dir();
std::optional<std::string> read_cgroup_text(const std::string& filename);
std::optional<CgroupCpuStat> read_cgroup_cpu_stat();
std::optional<CgroupCpuMax> read_cgroup_cpu_max();
std::optional<long long> read_cgroup_cpu_weight();
std::optional<std::vector<int>> read_cgroup_cpuset_effective();

std::vector<int> read_isolated_cpus();
std::vector<int> read_nohz_full_cpus();

struct ResctrlDomainInfo {
  std::string id;
  std::optional<long long> mbm_total_bytes;
  std::optional<long long> mbm_local_bytes;
  std::optional<long long> llc_occupancy;
};

std::optional<std::vector<ResctrlDomainInfo>> read_resctrl_l3_domains();

struct ProcCpuInfoEntry {
  int cpu = -1;
  std::string physical_id;
  std::string core_id;
  std::string vendor_id;
  std::string cpu_family;
  std::string model;
  std::string model_name;
  std::string microcode;
  std::string stepping;
  std::string cache_size;
  long long cpu_mhz_khz = -1;
  std::vector<std::string> flags;
  std::vector<std::string> bugs;
};

std::optional<std::vector<ProcCpuInfoEntry>> read_proc_cpuinfo();

// Lazily captures one pair of samples separated by sample_window_ms. When
// sample_window_ms <= 0 the pair is intentionally unavailable so callers can
// report delta-derived facts as n/a.
class RuntimeSampleCache {
 public:
  explicit RuntimeSampleCache(long long sample_window_ms);

  long long sample_window_ms() const { return sample_window_ms_; }

  const std::optional<std::pair<ProcStatSample, ProcStatSample>>& proc_stat_pair() const;
  const std::optional<std::pair<CgroupCpuStat, CgroupCpuStat>>& cgroup_cpu_stat_pair() const;
  const std::optional<
      std::pair<std::map<std::string, DiskIoStats>, std::map<std::string, DiskIoStats>>>&
  diskstats_pair() const;
  const std::optional<std::pair<std::map<std::string, CgroupIoStat>,
                                 std::map<std::string, CgroupIoStat>>>&
  cgroup_io_stat_pair() const;

 private:
  void ensure_sampled() const;

  long long sample_window_ms_ = 0;
  mutable bool sampled_ = false;
  mutable std::optional<std::pair<ProcStatSample, ProcStatSample>> proc_stat_pair_;
  mutable std::optional<std::pair<CgroupCpuStat, CgroupCpuStat>> cgroup_stat_pair_;
  mutable std::optional<
      std::pair<std::map<std::string, DiskIoStats>, std::map<std::string, DiskIoStats>>>
      diskstats_pair_;
  mutable std::optional<std::pair<std::map<std::string, CgroupIoStat>,
                                   std::map<std::string, CgroupIoStat>>>
      cgroup_io_stat_pair_;
};

}  // namespace hwpersonal::platform::linux
