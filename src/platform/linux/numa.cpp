/*
 * NUMA node sysfs and policy readers adapted from numactl/numactl
 * (libnuma.c, sysfs.c, numaif.h; Copyright (C) 2003,2004,2005 Andi Kleen,
 * SuSE Labs and Cliff Wickman, SGI; LGPL-2.1; see
 * docs/licenses/numactl-LICENSE.LGPL2.1). The original C code is reorganized
 * into C++ readers that return project fact-layer data and do not link libnuma.
 */

#include "hwpersonal/platform/linux/numa.hpp"

#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#ifdef __linux__
#include <sys/syscall.h>
#endif

#include "hwpersonal/platform/linux/affinity.hpp"
#include "hwpersonal/platform/linux/runtime.hpp"
#include "hwpersonal/platform/linux/sysfs.hpp"

namespace hwpersonal::platform::linux {
namespace {

// Linux mempolicy constants from numactl numaif.h / linux/mempolicy.h.
constexpr int kMpolDefault = 0;
constexpr int kMpolPreferred = 1;
constexpr int kMpolBind = 2;
constexpr int kMpolInterleave = 3;
constexpr int kMpolLocal = 4;
constexpr int kMpolPreferredMany = 5;
constexpr int kMpolWeightedInterleave = 6;
constexpr unsigned long kMpolFNode = 1UL << 0;
constexpr unsigned long kMpolFMemsAllowed = 1UL << 2;

std::string policy_name(int mode) {
  switch (mode) {
    case kMpolDefault:
      return "default";
    case kMpolPreferred:
      return "preferred";
    case kMpolBind:
      return "bind";
    case kMpolInterleave:
      return "interleave";
    case kMpolLocal:
      return "local";
    case kMpolPreferredMany:
      return "preferred_many";
    case kMpolWeightedInterleave:
      return "weighted_interleave";
    default:
      return "unknown";
  }
}

std::optional<long long> parse_ll(const std::string& text) {
  if (text.empty()) return std::nullopt;
  char* end = nullptr;
  errno = 0;
  const long long value = std::strtoll(text.c_str(), &end, 10);
  if (errno != 0 || end == text.c_str()) return std::nullopt;
  return value;
}

std::optional<long long> parse_kb_value(const std::string& text) {
  std::istringstream in(text);
  long long kb = 0;
  if (!(in >> kb) || kb < 0) return std::nullopt;
  return kb;
}

std::optional<long long> parse_meminfo_kb(const std::string& text, const char* field) {
  std::istringstream lines(text);
  std::string line;
  while (std::getline(lines, line)) {
    if (line.find(field) == std::string::npos) continue;
    const auto colon = line.find(':');
    if (colon == std::string::npos) continue;
    const auto kb = parse_kb_value(trim(line.substr(colon + 1)));
    if (kb) return kb;
  }
  return std::nullopt;
}

std::vector<int> parse_distance_row(const std::string& text) {
  std::vector<int> values;
  std::istringstream in(text);
  long long value = 0;
  while (in >> value) {
    values.push_back(static_cast<int>(value));
  }
  return values;
}

std::vector<int> decode_node_mask(const std::vector<unsigned long>& mask,
                                  size_t maxnode) {
  std::vector<int> nodes;
  const size_t bits = sizeof(unsigned long) * 8;
  for (size_t i = 0; i < maxnode; ++i) {
    if ((mask[i / bits] & (1UL << (i % bits))) != 0) {
      nodes.push_back(static_cast<int>(i));
    }
  }
  return nodes;
}

bool numa_syscall_available() {
#ifdef SYS_get_mempolicy
  errno = 0;
  const long rc = syscall(SYS_get_mempolicy, nullptr, nullptr, 0UL, nullptr, 0UL);
  if (rc < 0 && (errno == ENOSYS || errno == EPERM)) {
    return false;
  }
  return true;
#else
  return false;
#endif
}

bool query_policy_mask(int* mode, std::vector<int>* nodes) {
#ifdef SYS_get_mempolicy
  size_t maxnode = 128;
  while (maxnode <= 32768) {
    const size_t bits = sizeof(unsigned long) * 8;
    std::vector<unsigned long> mask((maxnode + bits - 1) / bits, 0);
    int local_mode = 0;
    errno = 0;
    const long rc = syscall(SYS_get_mempolicy, &local_mode, mask.data(),
                            static_cast<unsigned long>(maxnode), nullptr, 0UL);
    if (rc == 0) {
      if (mode != nullptr) *mode = local_mode;
      if (nodes != nullptr) *nodes = decode_node_mask(mask, maxnode);
      return true;
    }
    if (errno == EINVAL && maxnode < 32768) {
      maxnode *= 2;
      continue;
    }
    return false;
  }
  return false;
#else
  (void)mode;
  (void)nodes;
  return false;
#endif
}

bool query_mems_allowed(std::vector<int>* nodes) {
#ifdef SYS_get_mempolicy
  size_t maxnode = 128;
  while (maxnode <= 32768) {
    const size_t bits = sizeof(unsigned long) * 8;
    std::vector<unsigned long> mask((maxnode + bits - 1) / bits, 0);
    errno = 0;
    const long rc = syscall(SYS_get_mempolicy, nullptr, mask.data(),
                            static_cast<unsigned long>(maxnode), nullptr,
                            kMpolFMemsAllowed);
    if (rc == 0) {
      if (nodes != nullptr) *nodes = decode_node_mask(mask, maxnode);
      return true;
    }
    if (errno == EINVAL && maxnode < 32768) {
      maxnode *= 2;
      continue;
    }
    return false;
  }
  return false;
#else
  (void)nodes;
  return false;
#endif
}

std::optional<std::vector<int>> parse_status_mems_allowed() {
  std::ifstream in("/proc/self/status");
  std::string line;
  while (std::getline(in, line)) {
    if (line.rfind("Mems_allowed_list:", 0) == 0) {
      std::string value = trim(line.substr(std::string("Mems_allowed_list:").size()));
      return parse_cpu_list(value);
    }
  }
  return std::nullopt;
}

}  // namespace

std::vector<int> read_numa_online_nodes() {
  auto nodes = read_path_as_cpulist("/sys/devices/system/node/online");
  if (!nodes.empty()) {
    return nodes;
  }
  for (const auto& entry : list_directory("/sys/devices/system/node")) {
    if (entry.rfind("node", 0) != 0) continue;
    const auto node = parse_ll(entry.substr(4));
    if (node && *node >= 0) nodes.push_back(static_cast<int>(*node));
  }
  std::sort(nodes.begin(), nodes.end());
  nodes.erase(std::unique(nodes.begin(), nodes.end()), nodes.end());
  return nodes;
}

std::vector<int> read_numa_possible_nodes() {
  return read_path_as_cpulist("/sys/devices/system/node/possible");
}

std::vector<NumaNodeInfo> read_numa_nodes() {
  std::vector<NumaNodeInfo> result;
  for (int node : read_numa_online_nodes()) {
    const std::string base =
        "/sys/devices/system/node/node" + std::to_string(node);
    if (!path_exists(base)) continue;
    NumaNodeInfo info;
    info.node = node;
    info.cpus = read_path_as_cpumask(base + "/cpumap");
    if (info.cpus.empty()) {
      info.cpus = read_path_as_cpulist(base + "/cpulist");
    }
    if (const auto distance_text = read_text_file(base + "/distance")) {
      info.distance = parse_distance_row(*distance_text);
    }
    if (const auto meminfo = read_text_file(base + "/meminfo")) {
      const auto total = parse_meminfo_kb(*meminfo, "MemTotal");
      const auto free_kb = parse_meminfo_kb(*meminfo, "MemFree");
      const auto used_kb = parse_meminfo_kb(*meminfo, "MemUsed");
      const auto anon_huge_kb = parse_meminfo_kb(*meminfo, "AnonHugePages");
      if (total) info.memory.total_bytes = *total * 1024LL;
      if (free_kb) info.memory.free_bytes = *free_kb * 1024LL;
      if (used_kb) {
        info.memory.used_bytes = *used_kb * 1024LL;
      } else if (total && free_kb) {
        info.memory.used_bytes = (*total - *free_kb) * 1024LL;
      }
      if (anon_huge_kb) info.memory.anon_hugepages_bytes = *anon_huge_kb * 1024LL;
    }
    result.push_back(std::move(info));
  }
  return result;
}

NumaPolicyInfo read_numa_policy() {
  NumaPolicyInfo info;
  info.available = numa_syscall_available();
  if (!info.available) {
    info.mode = "unavailable";
    return info;
  }
  int mode = 0;
  std::vector<int> nodes;
  if (!query_policy_mask(&mode, &nodes)) {
    info.mode = "unknown";
    return info;
  }
  info.mode_code = mode;
  info.mode = policy_name(mode);
  info.nodes = std::move(nodes);
  // Match libnuma numa_get_membind semantics: DEFAULT/LOCAL do not carry a
  // kernel nodemask, so report all online nodes as the effective node set.
  if (info.nodes.empty() && (mode == kMpolDefault || mode == kMpolLocal)) {
    info.nodes = read_numa_online_nodes();
  }
  if ((mode == kMpolPreferred || mode == kMpolPreferredMany || mode == kMpolBind) &&
      !info.nodes.empty()) {
    info.preferred_node = info.nodes.front();
  }
  if (mode == kMpolInterleave || mode == kMpolWeightedInterleave) {
#ifdef SYS_get_mempolicy
    int next_node = -1;
    errno = 0;
    if (syscall(SYS_get_mempolicy, &next_node, nullptr, 0UL, nullptr, kMpolFNode) == 0) {
      info.interleave_node = next_node;
    }
#endif
  }
  return info;
}

std::optional<std::vector<int>> read_numa_mems_allowed() {
  std::vector<int> nodes;
  if (query_mems_allowed(&nodes)) {
    return nodes;
  }
  return parse_status_mems_allowed();
}

std::optional<std::vector<int>> read_numa_run_node_mask() {
  const auto nodes = read_numa_nodes();
  if (nodes.empty()) return std::nullopt;
  const auto allowed = read_allowed_cpus();
  const std::set<int> allowed_set(allowed.begin(), allowed.end());
  std::vector<int> result;
  for (const auto& node : nodes) {
    for (int cpu : node.cpus) {
      if (allowed_set.count(cpu) != 0) {
        result.push_back(node.node);
        break;
      }
    }
  }
  return result;
}

std::optional<std::vector<int>> read_numa_cpuset_mems_effective() {
  const auto text = read_cgroup_text("cpuset.mems.effective");
  if (!text) return std::nullopt;
  return parse_cpu_list(*text);
}

std::optional<bool> read_numa_balancing() {
  const auto value = read_integer_file("/proc/sys/kernel/numa_balancing");
  if (!value) return std::nullopt;
  return *value != 0;
}

std::vector<NumaHugepagePool> read_numa_hugepage_pools() {
  std::vector<NumaHugepagePool> pools;
  for (int node : read_numa_online_nodes()) {
    const std::string base =
        "/sys/devices/system/node/node" + std::to_string(node) + "/hugepages";
    if (!path_exists(base)) continue;
    for (const auto& entry : list_directory(base)) {
      if (entry.rfind("hugepages-", 0) != 0) continue;
      const std::string path = base + "/" + entry;
      const auto nr = read_integer_file(path + "/nr_hugepages");
      const auto free = read_integer_file(path + "/free_hugepages");
      const auto resv = read_integer_file(path + "/resv_hugepages");
      const auto surplus = read_integer_file(path + "/surplus_hugepages");
      if (!nr && !free && !resv && !surplus) continue;
      NumaHugepagePool pool;
      pool.node = node;
      std::string size_text = entry.substr(std::string("hugepages-").size());
      if (size_text.size() > 2 && size_text.compare(size_text.size() - 2, 2, "kB") == 0) {
        size_text.resize(size_text.size() - 2);
      }
      if (const auto parsed = parse_ll(size_text)) pool.page_size_kb = *parsed;
      if (nr) pool.nr_hugepages = *nr;
      if (free) pool.free_hugepages = *free;
      if (resv) pool.resv_hugepages = *resv;
      if (surplus) pool.surplus_hugepages = *surplus;
      pools.push_back(std::move(pool));
    }
  }
  return pools;
}

std::optional<std::map<int, long long>> read_numa_weighted_interleave_weights() {
  const std::string base = "/sys/kernel/mm/mempolicy/weighted_interleave";
  if (!path_exists(base)) return std::nullopt;
  std::map<int, long long> weights;
  for (const auto& entry : list_directory(base)) {
    if (entry.rfind("node", 0) != 0) continue;
    const auto node = parse_ll(entry.substr(4));
    if (!node || *node < 0) continue;
    if (const auto weight = read_integer_file(base + "/" + entry)) {
      weights[static_cast<int>(*node)] = *weight;
    }
  }
  if (weights.empty()) return std::nullopt;
  return weights;
}

}  // namespace hwpersonal::platform::linux
