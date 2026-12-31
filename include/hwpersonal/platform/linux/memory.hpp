#pragma once

#include <map>
#include <optional>
#include <vector>

#include "hwpersonal/platform/memory.hpp"

namespace hwpersonal::platform::linux {

std::map<std::string, long long> read_proc_meminfo();
std::optional<CgroupMemoryInfo> read_cgroup_memory();
std::map<std::string, long long> read_cgroup_memory_stat();
std::map<std::string, long long> read_cgroup_memory_events();
std::map<std::string, long long> read_cgroup_memory_events_local();
std::optional<MemoryPressureSample> read_memory_pressure();
std::optional<MemoryPressureSample> read_cgroup_memory_pressure();
std::vector<MemoryAccessAttributes> read_memory_access_attributes();
std::map<int, std::vector<MemorySideCacheLevel>> read_memory_side_caches();
std::optional<ThpInfo> read_thp_info();
std::vector<ZoneWatermarkInfo> read_zone_watermarks(long long page_bytes);
std::vector<HugepagePoolInfo> read_global_hugepage_pools();
std::optional<MemoryOomPolicyInfo> read_memory_oom_policy();
std::vector<CxlMemoryEntry> read_cxl_memory_entries();
std::optional<std::vector<DimmInfo>> read_smbios_memory_devices();
std::optional<int> read_smbios_memory_channel_count();
std::map<int, std::map<std::string, long long>> read_numa_node_stats();
std::optional<std::map<int, long long>> read_process_numa_maps_pages();
std::map<std::string, std::map<std::string, long long>> read_cgroup_memory_numa_stat();
bool bind_current_thread_memory_node(int node);

}  // namespace hwpersonal::platform::linux
