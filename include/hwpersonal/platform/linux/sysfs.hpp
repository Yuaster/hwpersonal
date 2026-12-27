#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace hwpersonal::platform::linux {

std::optional<std::string> read_text_file(const std::string& path);
std::optional<long long> read_integer_file(const std::string& path);
bool path_exists(const std::string& path);
std::vector<std::string> list_directory(const std::string& path);
std::string trim(const std::string& text);
std::vector<int> parse_cpu_list(const std::string& text);
std::optional<long long> parse_size_bytes(const std::string& text);

// Reads a Linux CPU list (for example "0-3,8-9") or a cpumask
// (for example "00000000,0000003f") from a sysfs/procfs file.
std::vector<int> read_path_as_cpulist(const std::string& path);
std::vector<int> read_path_as_cpumask(const std::string& path);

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

std::vector<int> online_cpus();
std::vector<CpuTopologyEntry> read_cpu_topology();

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

std::vector<CacheInstance> read_cache_instances();

struct CoreTypeCpuSets {
  std::vector<int> performance;
  std::vector<int> efficiency;
  bool hybrid = false;
};

CoreTypeCpuSets read_core_type_cpu_sets();

std::optional<long long> read_cpu_max_frequency_khz(int cpu);
std::optional<long long> read_cpu_base_frequency_mhz(int cpu);

}  // namespace hwpersonal::platform::linux
