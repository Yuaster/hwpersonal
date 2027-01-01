#pragma once

#include <array>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "hwpersonal/platform/cpu.hpp"
#include "hwpersonal/platform/runtime.hpp"

namespace hwpersonal::platform::linux {

std::optional<ProcStatSample> read_proc_stat();
std::optional<CpuPressureSample> read_cpu_pressure();
std::optional<LoadAverageSample> read_loadavg();
std::optional<std::string> cgroup_v2_dir();
std::optional<std::string> cgroup_v1_dir(const std::string& controller);
std::optional<std::string> read_cgroup_text(const std::string& filename);
std::optional<CgroupCpuStat> read_cgroup_cpu_stat();
std::optional<CgroupCpuMax> read_cgroup_cpu_max();
std::optional<long long> read_cgroup_cpu_weight();
std::optional<std::vector<int>> read_cgroup_cpuset_effective();
std::vector<int> read_isolated_cpus();
std::vector<int> read_nohz_full_cpus();
std::optional<std::vector<ResctrlDomainInfo>> read_resctrl_l3_domains();
std::optional<std::vector<ProcCpuInfoEntry>> read_proc_cpuinfo();
std::map<int, CpuFrequencyRuntimeInfo> read_cpu_frequency_runtime();

}  // namespace hwpersonal::platform::linux
