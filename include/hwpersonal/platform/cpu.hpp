#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace hwpersonal::platform {

struct CpuTopologyEntry {
  int cpu = -1;
  int package = -1;
  int die = -1;
  int core = -1;
  int cluster = -1;
  std::vector<int> siblings;
  std::vector<int> package_cpus;
  std::vector<int> die_cpus;
  std::vector<int> cluster_cpus;
  long long capacity = -1;
};

struct CacheInstance {
  int level = 0;
  std::string type;
  long long size_bytes = -1;
  long long ways = -1;
  long long sets = -1;
  long long line_bytes = -1;
  long long id = -1;
  int inclusive = -1;  // -1 unknown, 0 exclusive, 1 inclusive
  std::vector<int> shared_cpus;
  std::string shared_cpu_text;
  std::string source;
};

struct CoreTypeCpuSets {
  std::vector<int> performance;
  std::vector<int> efficiency;
  bool hybrid = false;
};

std::vector<int> online_cpus();
std::vector<CpuTopologyEntry> read_cpu_topology();
std::vector<CacheInstance> read_cache_instances();
CoreTypeCpuSets read_core_type_cpu_sets();
std::optional<long long> read_cpu_max_frequency_khz(int cpu);
std::optional<long long> read_cpu_base_frequency_mhz(int cpu);
std::vector<int> read_allowed_cpus();
bool bind_current_thread_to_cpu(int cpu);
std::optional<std::map<std::string, bool>> read_cpu_online_map();
std::optional<bool> read_smt_active();

}  // namespace hwpersonal::platform
