#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace hwpersonal::platform::linux {

struct NumaNodeMemoryInfo {
  long long total_bytes = -1;
  long long free_bytes = -1;
  long long used_bytes = -1;
  long long anon_hugepages_bytes = -1;
};

struct NumaNodeInfo {
  int node = -1;
  std::vector<int> cpus;
  std::vector<int> distance;
  NumaNodeMemoryInfo memory;
};

struct NumaPolicyInfo {
  bool available = false;
  int mode_code = -1;
  std::string mode = "unknown";
  std::vector<int> nodes;
  std::optional<int> preferred_node;
  std::optional<int> interleave_node;
};

struct NumaHugepagePool {
  int node = -1;
  long long page_size_kb = -1;
  long long nr_hugepages = -1;
  long long free_hugepages = -1;
  long long resv_hugepages = -1;
  long long surplus_hugepages = -1;
};

// NUMA node/sysfs and libnuma-compatible policy query helpers.
std::vector<int> read_numa_online_nodes();
std::vector<int> read_numa_possible_nodes();
std::vector<NumaNodeInfo> read_numa_nodes();

NumaPolicyInfo read_numa_policy();
std::optional<std::vector<int>> read_numa_mems_allowed();
std::optional<std::vector<int>> read_numa_run_node_mask();
std::optional<std::vector<int>> read_numa_cpuset_mems_effective();
std::optional<bool> read_numa_balancing();
std::vector<NumaHugepagePool> read_numa_hugepage_pools();
std::optional<std::map<int, long long>> read_numa_weighted_interleave_weights();

}  // namespace hwpersonal::platform::linux
