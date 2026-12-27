#pragma once

// Linux dynamic CPU readers; scheduler/stat/softirq/softnet/interrupt/thermal/
// RAPL/resctrl/cpufreq/cpuinfo/vulnerability interfaces are adapted from
// prometheus/node_exporter (Copyright The Prometheus Authors; Apache-2.0;
// see docs/licenses/node-exporter-LICENSE and docs/sources.md).

#include <array>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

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

struct SelfProcessStat {
  long long utime_ticks = 0;
  long long stime_ticks = 0;
};

std::optional<SelfProcessStat> read_self_process_stat();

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

struct SchedulerInfo {
  std::string policy;
  long long priority = 0;
  int nice = 0;
};

std::optional<SchedulerInfo> read_self_scheduler_info();

struct IrqAffinityInfo {
  std::map<std::string, std::vector<int>> per_irq;
  std::optional<std::vector<int>> default_affinity;
};

std::optional<IrqAffinityInfo> read_irq_affinities();

struct SchedstatCpu {
  long long running_nanoseconds = 0;
  long long waiting_nanoseconds = 0;
  long long timeslices = 0;
};

std::optional<std::map<int, SchedstatCpu>> read_schedstat();

struct SoftirqInfo {
  std::map<int, std::map<std::string, long long>> per_cpu;
};

std::optional<SoftirqInfo> read_softirqs();

struct SoftnetStat {
  int cpu = -1;
  unsigned long long processed = 0;
  unsigned long long dropped = 0;
  unsigned long long time_squeezed = 0;
  unsigned long long cpu_collision = 0;
  unsigned long long received_rps = 0;
  unsigned long long flow_limit_count = 0;
  unsigned long long backlog_len = 0;
};

std::optional<std::map<int, SoftnetStat>> read_softnet_stat();

struct InterruptInfo {
  std::string name;
  std::string info;
  std::string devices;
  std::map<int, long long> per_cpu;
};

std::optional<std::map<std::string, InterruptInfo>> read_interrupts();

struct ThermalZoneInfo {
  std::string name;
  std::string type;
  double temp_celsius = 0.0;
};

struct CoolingDeviceInfo {
  std::string name;
  std::string type;
  long long cur_state = 0;
  long long max_state = 0;
};

std::optional<std::vector<ThermalZoneInfo>> read_thermal_zones();
std::optional<std::vector<CoolingDeviceInfo>> read_cooling_devices();

struct RaplZoneInfo {
  int index = -1;
  std::string path;
  std::string name;
  double joules = 0.0;
};

std::optional<std::vector<RaplZoneInfo>> read_rapl_zones();

struct ResctrlDomainInfo {
  std::string id;
  std::optional<long long> mbm_total_bytes;
  std::optional<long long> mbm_local_bytes;
  std::optional<long long> llc_occupancy;
};

std::optional<std::vector<ResctrlDomainInfo>> read_resctrl_l3_domains();

struct CpufreqCpuInfo {
  std::optional<long long> cpuinfo_cur_freq;
  std::optional<long long> cpuinfo_avg_freq;
  std::optional<long long> cpuinfo_min_freq;
  std::optional<long long> cpuinfo_max_freq;
  std::optional<long long> scaling_cur_freq;
  std::optional<long long> scaling_min_freq;
  std::optional<long long> scaling_max_freq;
  std::string available_governors;
  std::string driver;
  std::string governor;
  std::string epp;
};

std::optional<std::map<int, CpufreqCpuInfo>> read_cpufreq_cpu_info();

struct CpuVulnerabilityInfo {
  std::string codename;
  std::string state;
  std::string mitigation;
};

std::optional<std::vector<CpuVulnerabilityInfo>> read_cpu_vulnerabilities();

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

 private:
  void ensure_sampled() const;

  long long sample_window_ms_ = 0;
  mutable bool sampled_ = false;
  mutable std::optional<std::pair<ProcStatSample, ProcStatSample>> proc_stat_pair_;
  mutable std::optional<std::pair<CgroupCpuStat, CgroupCpuStat>> cgroup_stat_pair_;
};

}  // namespace hwpersonal::platform::linux
