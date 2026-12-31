#pragma once

#include <map>
#include <optional>
#include <vector>

#include "hwpersonal/platform/numa.hpp"

namespace hwpersonal::platform::linux {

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
