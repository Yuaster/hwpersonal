#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace hwpersonal::platform::linux {

// /proc/meminfo numeric values as reported (kB for *_kB fields, counts otherwise).
std::map<std::string, long long> read_proc_meminfo();

struct CgroupMemoryInfo {
  std::optional<std::string> max_raw;
  std::optional<long long> max_bytes;
  std::optional<long long> high_bytes;
  std::optional<long long> low_bytes;
  std::optional<long long> min_bytes;
  std::optional<long long> current_bytes;
  std::optional<long long> swap_high_bytes;
  std::optional<std::string> swap_max_raw;
  std::optional<long long> swap_max_bytes;
  std::optional<long long> swap_current_bytes;
  bool max_unlimited = false;
  bool swap_max_unlimited = false;
};

std::optional<CgroupMemoryInfo> read_cgroup_memory();
std::map<std::string, long long> read_cgroup_memory_stat();
std::map<std::string, long long> read_cgroup_memory_events();
std::map<std::string, long long> read_cgroup_memory_events_local();

struct MemoryPressureStats {
  bool present = false;
  double avg10 = 0.0;
  double avg60 = 0.0;
  double avg300 = 0.0;
  long long total_us = 0;
};

struct MemoryPressureSample {
  MemoryPressureStats some;
  MemoryPressureStats full;
};

std::optional<MemoryPressureSample> read_memory_pressure();
std::optional<MemoryPressureSample> read_cgroup_memory_pressure();

struct MemoryAccessAttributes {
  int node = -1;
  int access_class = -1;
  std::vector<int> initiators;
  std::optional<long long> read_bandwidth_mib_per_second;
  std::optional<long long> read_latency_ns;
  std::optional<long long> write_bandwidth_mib_per_second;
  std::optional<long long> write_latency_ns;
};

std::vector<MemoryAccessAttributes> read_memory_access_attributes();

struct MemorySideCacheLevel {
  std::string index;
  std::optional<long long> size_bytes;
  std::optional<long long> line_size_bytes;
  std::optional<long long> indexing;
  std::optional<long long> write_policy;
};

std::map<int, std::vector<MemorySideCacheLevel>> read_memory_side_caches();

struct ThpInfo {
  std::string enabled;
  std::string defrag;
  std::string shmem_enabled;
};

std::optional<ThpInfo> read_thp_info();

struct ZoneWatermarkInfo {
  std::string node;
  std::string zone;
  std::optional<long long> min_bytes;
  std::optional<long long> low_bytes;
  std::optional<long long> high_bytes;
};

std::vector<ZoneWatermarkInfo> read_zone_watermarks(long long page_bytes);

struct HugepagePoolInfo {
  long long page_size_kb = -1;
  std::optional<long long> total_pages;
  std::optional<long long> free_pages;
  std::optional<long long> reserved_pages;
  std::optional<long long> surplus_pages;
};

std::vector<HugepagePoolInfo> read_global_hugepage_pools();

struct MemoryOomPolicyInfo {
  std::optional<long long> cgroup_oom_group;
  std::optional<long long> overcommit_memory;
  std::optional<long long> panic_on_oom;
  std::optional<long long> oom_kill_allocating_task;
  std::optional<std::string> cgroup_oom_group_raw;
};

std::optional<MemoryOomPolicyInfo> read_memory_oom_policy();

struct CxlMemoryEntry {
  std::string kind;
  std::string name;
  std::optional<long long> size_bytes;
  std::optional<long long> ram_size_bytes;
  std::optional<long long> pmem_size_bytes;
  std::optional<int> numa_node;
  std::optional<int> interleave_ways;
  std::optional<int> interleave_granularity;
  std::optional<int> target_count;
};

std::vector<CxlMemoryEntry> read_cxl_memory_entries();

struct DimmInfo {
  std::string device_type_name;
  int device_type_id = -1;
  int data_width_bits = -1;
  std::optional<long long> size_bytes;
  std::optional<int> speed_mtps;
  std::optional<int> configured_speed_mtps;
  std::optional<int> memory_technology;
  std::optional<long long> non_volatile_size_bytes;
  std::optional<long long> volatile_size_bytes;
};

std::optional<std::vector<DimmInfo>> parse_smbios_memory_devices(
    const std::vector<unsigned char>& data);
std::optional<int> parse_smbios_memory_channel_count(
    const std::vector<unsigned char>& data);
std::optional<std::vector<DimmInfo>> read_smbios_memory_devices();
std::optional<int> read_smbios_memory_channel_count();

std::map<int, std::map<std::string, long long>> read_numa_node_stats();
std::optional<std::map<int, long long>> read_process_numa_maps_pages();
std::map<std::string, std::map<std::string, long long>> read_cgroup_memory_numa_stat();

// Apply MPOL_BIND to the calling thread so subsequent allocations/first-touch
// use the requested NUMA node. Returns false when the kernel rejects the policy.
bool bind_current_thread_memory_node(int node);

}  // namespace hwpersonal::platform::linux
