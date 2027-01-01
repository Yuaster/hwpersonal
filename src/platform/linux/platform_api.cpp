/*
 * Linux implementation of the public platform interface. Higher layers include
 * hwpersonal/platform/api.hpp only; this translation unit is the single place
 * that maps platform-neutral calls to the Linux backend.
 */

#include "hwpersonal/platform/api.hpp"
#include "hwpersonal/platform/linux_capabilities.hpp"

#include <cstdlib>
#include <map>
#include <string>
#include <sys/utsname.h>
#include <unistd.h>

#include "platform/linux/affinity.hpp"
#include "platform/linux/memory.hpp"
#include "platform/linux/numa.hpp"
#include "platform/linux/pmu.hpp"
#include "platform/linux/runtime.hpp"
#include "platform/linux/storage.hpp"
#include "platform/linux/sysfs.hpp"
#if defined(__x86_64__) || defined(__i386__)
#include "platform/x86/cpuid_tlb.hpp"
#endif

namespace hwpersonal::platform {

// system / filesystem helpers
std::optional<std::string> read_text_file(const std::string& path) {
  return linux::read_text_file(path);
}
std::optional<long long> read_integer_file(const std::string& path) {
  return linux::read_integer_file(path);
}
bool path_exists(const std::string& path) {
  return linux::path_exists(path);
}
std::vector<std::string> list_directory(const std::string& path) {
  return linux::list_directory(path);
}
std::string trim(const std::string& text) {
  return linux::trim(text);
}
std::vector<int> parse_cpu_list(const std::string& text) {
  return linux::parse_cpu_list(text);
}
std::optional<long long> parse_size_bytes(const std::string& text) {
  return linux::parse_size_bytes(text);
}
std::vector<int> read_path_as_cpumask(const std::string& path) {
  return linux::read_path_as_cpumask(path);
}
ArchitectureInfo read_os_architecture() {
  ArchitectureInfo info;
  struct utsname uts {};
  if (uname(&uts) == 0 && uts.machine[0] != '\0') {
    info.name = uts.machine;
    info.source = "uname";
    return info;
  }
#if defined(__x86_64__)
  info.name = "x86_64";
#elif defined(__i386__)
  info.name = "i686";
#elif defined(__aarch64__)
  info.name = "aarch64";
#elif defined(__arm__)
  info.name = "arm";
#endif
  info.source = "compile-definition";
  return info;
}
long long page_size_bytes() {
  const long value = sysconf(_SC_PAGESIZE);
  return value > 0 ? static_cast<long long>(value) : 0;
}
int logical_processor_count() {
  const long value = sysconf(_SC_NPROCESSORS_ONLN);
  return value > 0 ? static_cast<int>(value) : 0;
}
long long clock_ticks_per_second() {
  const long value = sysconf(_SC_CLK_TCK);
  return value > 0 ? static_cast<long long>(value) : 0;
}

// CPU topology / cache / affinity
std::vector<int> online_cpus() {
  return linux::online_cpus();
}
std::vector<CpuTopologyEntry> read_cpu_topology() {
  return linux::read_cpu_topology();
}
std::vector<CacheInstance> read_cache_instances() {
  return linux::read_cache_instances();
}
std::vector<TlbEntryInfo> read_tlb_entries() {
#if defined(__x86_64__) || defined(__i386__)
  return x86::read_x86_tlb_entries();
#else
  return {};
#endif
}
std::map<int, CpuFrequencyRuntimeInfo> read_cpu_frequency_runtime() {
  return linux::read_cpu_frequency_runtime();
}
CoreTypeCpuSets read_core_type_cpu_sets() {
  return linux::read_core_type_cpu_sets();
}
std::optional<long long> read_cpu_max_frequency_khz(int cpu) {
  return linux::read_cpu_max_frequency_khz(cpu);
}
std::optional<long long> read_cpu_base_frequency_mhz(int cpu) {
  return linux::read_cpu_base_frequency_mhz(cpu);
}
std::vector<int> read_allowed_cpus() {
  return linux::read_allowed_cpus();
}
bool bind_current_thread_to_cpu(int cpu) {
  return linux::bind_current_thread_to_cpu(cpu);
}
std::optional<std::map<std::string, bool>> read_cpu_online_map() {
  if (!linux::path_exists("/sys/devices/system/cpu/cpu0/online")) {
    return std::nullopt;
  }
  std::map<std::string, bool> online;
  for (const auto& entry : linux::list_directory("/sys/devices/system/cpu")) {
    if (entry.rfind("cpu", 0) != 0 || entry.size() <= 3) continue;
    char* end = nullptr;
    (void)std::strtoul(entry.c_str() + 3, &end, 10);
    if (end == entry.c_str() + 3 || *end != '\0') continue;
    bool is_online = false;
    if (const auto text =
            linux::read_text_file("/sys/devices/system/cpu/" + entry + "/online")) {
      is_online = std::atoi(text->c_str()) != 0;
    }
    online[entry] = is_online;
  }
  if (online.empty()) return std::nullopt;
  return online;
}
std::optional<bool> read_smt_active() {
  if (const auto active =
          linux::read_integer_file("/sys/devices/system/cpu/smt/active")) {
    return *active != 0;
  }
  return std::nullopt;
}

// NUMA
std::vector<int> read_numa_online_nodes() {
  return linux::read_numa_online_nodes();
}
std::vector<int> read_numa_possible_nodes() {
  return linux::read_numa_possible_nodes();
}
std::vector<NumaNodeInfo> read_numa_nodes() {
  return linux::read_numa_nodes();
}
NumaPolicyInfo read_numa_policy() {
  return linux::read_numa_policy();
}
std::optional<std::vector<int>> read_numa_mems_allowed() {
  return linux::read_numa_mems_allowed();
}
std::optional<std::vector<int>> read_numa_run_node_mask() {
  return linux::read_numa_run_node_mask();
}
std::optional<std::vector<int>> read_numa_cpuset_mems_effective() {
  return linux::read_numa_cpuset_mems_effective();
}
std::optional<bool> read_numa_balancing() {
  return linux::read_numa_balancing();
}
std::vector<NumaHugepagePool> read_numa_hugepage_pools() {
  return linux::read_numa_hugepage_pools();
}
std::optional<std::map<int, long long>> read_numa_weighted_interleave_weights() {
  return linux::read_numa_weighted_interleave_weights();
}

// Runtime CPU / cgroup / PSI
std::optional<ProcStatSample> read_proc_stat() {
  return linux::read_proc_stat();
}
std::optional<CpuPressureSample> read_cpu_pressure() {
  return linux::read_cpu_pressure();
}
std::optional<LoadAverageSample> read_loadavg() {
  return linux::read_loadavg();
}
std::optional<std::string> cgroup_v2_dir() {
  return linux::cgroup_v2_dir();
}
std::optional<std::string> read_cgroup_text(const std::string& filename) {
  return linux::read_cgroup_text(filename);
}
std::optional<CgroupCpuStat> read_cgroup_cpu_stat() {
  return linux::read_cgroup_cpu_stat();
}
std::optional<CgroupCpuMax> read_cgroup_cpu_max() {
  return linux::read_cgroup_cpu_max();
}
std::optional<long long> read_cgroup_cpu_weight() {
  return linux::read_cgroup_cpu_weight();
}
std::optional<std::vector<int>> read_cgroup_cpuset_effective() {
  return linux::read_cgroup_cpuset_effective();
}
std::vector<int> read_isolated_cpus() {
  return linux::read_isolated_cpus();
}
std::vector<int> read_nohz_full_cpus() {
  return linux::read_nohz_full_cpus();
}
std::optional<std::vector<ResctrlDomainInfo>> read_resctrl_l3_domains() {
  return linux::read_resctrl_l3_domains();
}
std::optional<std::vector<ProcCpuInfoEntry>> read_proc_cpuinfo() {
  return linux::read_proc_cpuinfo();
}

// Storage
std::vector<BlockDeviceInfo> read_block_devices() {
  return linux::read_block_devices();
}
std::map<std::string, DiskIoStats> read_diskstats() {
  return linux::read_diskstats();
}
std::optional<std::map<std::string, CgroupIoStat>> read_cgroup_io_stat() {
  return linux::read_cgroup_io_stat();
}
std::optional<std::string> read_cgroup_io_max() {
  return linux::read_cgroup_io_max();
}
std::optional<std::string> read_cgroup_io_weight() {
  return linux::read_cgroup_io_weight();
}
std::optional<DiskPressureSample> read_io_pressure() {
  return linux::read_io_pressure();
}
std::vector<MountInfo> read_mount_info() {
  return linux::read_mount_info();
}
std::optional<FilesystemSpaceInfo> read_filesystem_space(
    const std::string& mount_point,
    const std::string& options,
    const std::string& super_options) {
  return linux::read_filesystem_space(mount_point, options, super_options);
}

// Memory
std::map<std::string, long long> read_proc_meminfo() {
  return linux::read_proc_meminfo();
}
std::optional<CgroupMemoryInfo> read_cgroup_memory() {
  return linux::read_cgroup_memory();
}
std::map<std::string, long long> read_cgroup_memory_stat() {
  return linux::read_cgroup_memory_stat();
}
std::map<std::string, long long> read_cgroup_memory_events() {
  return linux::read_cgroup_memory_events();
}
std::map<std::string, long long> read_cgroup_memory_events_local() {
  return linux::read_cgroup_memory_events_local();
}
std::optional<MemoryPressureSample> read_memory_pressure() {
  return linux::read_memory_pressure();
}
std::optional<MemoryPressureSample> read_cgroup_memory_pressure() {
  return linux::read_cgroup_memory_pressure();
}
std::vector<MemoryAccessAttributes> read_memory_access_attributes() {
  return linux::read_memory_access_attributes();
}
std::map<int, std::vector<MemorySideCacheLevel>> read_memory_side_caches() {
  return linux::read_memory_side_caches();
}
std::optional<ThpInfo> read_thp_info() {
  return linux::read_thp_info();
}
std::vector<ZoneWatermarkInfo> read_zone_watermarks(long long page_bytes) {
  return linux::read_zone_watermarks(page_bytes);
}
std::vector<HugepagePoolInfo> read_global_hugepage_pools() {
  return linux::read_global_hugepage_pools();
}
std::optional<MemoryOomPolicyInfo> read_memory_oom_policy() {
  return linux::read_memory_oom_policy();
}
std::vector<CxlMemoryEntry> read_cxl_memory_entries() {
  return linux::read_cxl_memory_entries();
}
std::optional<std::vector<DimmInfo>> read_smbios_memory_devices() {
  return linux::read_smbios_memory_devices();
}
std::optional<int> read_smbios_memory_channel_count() {
  return linux::read_smbios_memory_channel_count();
}
std::map<int, std::map<std::string, long long>> read_numa_node_stats() {
  return linux::read_numa_node_stats();
}
std::optional<std::map<int, long long>> read_process_numa_maps_pages() {
  return linux::read_process_numa_maps_pages();
}
std::map<std::string, std::map<std::string, long long>> read_cgroup_memory_numa_stat() {
  return linux::read_cgroup_memory_numa_stat();
}
bool bind_current_thread_memory_node(int node) {
  return linux::bind_current_thread_memory_node(node);
}

// PMU
std::vector<PmuEventSpec> default_memory_pmu_events() {
  return linux::default_memory_pmu_events();
}
std::optional<PmuMeasurement> measure_perf_events(
    const std::vector<PmuEventSpec>& events,
    const std::function<void()>& workload) {
  return linux::measure_perf_events(events, workload);
}

}  // namespace hwpersonal::platform
