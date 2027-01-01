/*
 * SPDX-License-Identifier: BSD-2-Clause AND BSD-3-Clause
 *
 * Portions of this file are adapted from:
 *
 * open-mpi/hwloc 2.16.0, hwloc/topology-linux.c:
 *   Copyright © 2009 CNRS
 *   Copyright © 2009-2026 Inria.  All rights reserved.
 *   Copyright © 2009-2013, 2015, 2020 Université Bordeaux
 *   Copyright © 2009-2018 Cisco Systems, Inc.  All rights reserved.
 *   Copyright © 2015 Intel, Inc.  All rights reserved.
 *   Copyright © 2010 IBM
 *   BSD-3-Clause (see docs/licenses/hwloc-COPYING)
 *
 * pytorch/cpuinfo commit 0d9e8c783663a96e299a6d9ee5ae5bb5ed96e07a,
 * src/linux/cpulist.c:
 *   Copyright (c) 2019 Google LLC
 *   Copyright (c) 2017-2018 Facebook Inc.
 *   Copyright (C) 2012-2017 Georgia Institute of Technology
 *   Copyright (C) 2010-2012 Marat Dukhan
 *   BSD-2-Clause (see docs/licenses/cpuinfo-LICENSE)
 */

#include "platform/linux/sysfs.hpp"

#if defined(__x86_64__) || defined(__i386__)
#include "platform/x86/cpuid_cache.hpp"
#include "platform/x86/cpuid_topology.hpp"
#endif

#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <tuple>

namespace hwpersonal::platform::linux {
namespace fs = std::filesystem;
namespace {

// ---------------------------------------------------------------------------
// CPU list parsing adapted from pytorch/cpuinfo src/linux/cpulist.c.
// ---------------------------------------------------------------------------

inline bool is_whitespace(char c) {
  switch (c) {
    case ' ':
    case '\t':
    case '\n':
    case '\r':
      return true;
    default:
      return false;
  }
}

inline const char* parse_number(const char* string, const char* end, uint32_t& number) {
  uint32_t value = 0;
  while (string != end) {
    const uint32_t digit = static_cast<uint32_t>(*string) - static_cast<uint32_t>('0');
    if (digit >= 10) {
      break;
    }
    value = value * UINT32_C(10) + digit;
    string += 1;
  }
  number = value;
  return string;
}

bool parse_entry(const char* entry_start, const char* entry_end, std::vector<int>& cpus) {
  for (; entry_start != entry_end; entry_start++) {
    if (!is_whitespace(*entry_start)) {
      break;
    }
  }
  for (; entry_end != entry_start; entry_end--) {
    if (!is_whitespace(entry_end[-1])) {
      break;
    }
  }

  if (entry_start == entry_end) {
    return false;
  }

  uint32_t first_cpu = 0;
  uint32_t last_cpu = 0;
  const char* number_end = parse_number(entry_start, entry_end, first_cpu);
  if (number_end == entry_start) {
    return false;
  } else if (number_end == entry_end) {
    cpus.push_back(static_cast<int>(first_cpu));
    return true;
  }

  if (*number_end != '-') {
    return false;
  }

  const char* number_start = number_end + 1;
  number_end = parse_number(number_start, entry_end, last_cpu);
  if (number_end == number_start) {
    return false;
  }
  if (last_cpu < first_cpu) {
    return false;
  }

  for (uint32_t cpu = first_cpu; cpu <= last_cpu; ++cpu) {
    cpus.push_back(static_cast<int>(cpu));
  }
  return true;
}

void filter_online_and_sort(std::vector<int>& cpus, const std::set<int>& online) {
  cpus.erase(std::remove_if(cpus.begin(), cpus.end(),
                            [&](int cpu) { return online.find(cpu) == online.end(); }),
             cpus.end());
  std::sort(cpus.begin(), cpus.end());
  cpus.erase(std::unique(cpus.begin(), cpus.end()), cpus.end());
}

void append_unique(std::vector<int>& target, const std::vector<int>& values) {
  target.insert(target.end(), values.begin(), values.end());
  std::sort(target.begin(), target.end());
  target.erase(std::unique(target.begin(), target.end()), target.end());
}

std::string join_ints(const std::vector<int>& values) {
  std::ostringstream out;
  for (size_t i = 0; i < values.size(); ++i) {
    if (i != 0) {
      out << ',';
    }
    out << values[i];
  }
  return out.str();
}

std::vector<int> read_topology_group_cpus(const std::string& base,
                                          const char* new_name,
                                          const char* old_name) {
  std::vector<int> cpus;
  if (new_name != nullptr) {
    cpus = read_path_as_cpumask(base + new_name);
    if (cpus.empty()) {
      cpus = read_path_as_cpulist(base + new_name + "_list");
    }
  }
  if (cpus.empty() && old_name != nullptr) {
    cpus = read_path_as_cpumask(base + old_name);
    if (cpus.empty()) {
      cpus = read_path_as_cpulist(base + std::string(old_name) + "_list");
    }
  }
  return cpus;
}

std::optional<uint64_t> read_hex_file(const std::string& path) {
  const auto text = read_text_file(path);
  if (!text || text->empty()) {
    return std::nullopt;
  }
  char* end = nullptr;
  errno = 0;
  const unsigned long long value = std::strtoull(text->c_str(), &end, 0);
  if (errno != 0 || end == text->c_str()) {
    return std::nullopt;
  }
  return static_cast<uint64_t>(value);
}

}  // namespace

std::string trim(const std::string& text) {
  size_t begin = 0;
  while (begin < text.size() && std::isspace(static_cast<unsigned char>(text[begin]))) {
    ++begin;
  }
  size_t end = text.size();
  while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) {
    --end;
  }
  return text.substr(begin, end - begin);
}

std::optional<std::string> read_text_file(const std::string& path) {
  std::ifstream in(path);
  if (!in) {
    return std::nullopt;
  }
  std::ostringstream buffer;
  buffer << in.rdbuf();
  if (!in.good() && !in.eof()) {
    return std::nullopt;
  }
  return trim(buffer.str());
}

std::optional<long long> read_integer_file(const std::string& path) {
  const auto text = read_text_file(path);
  if (!text || text->empty()) {
    return std::nullopt;
  }
  char* end = nullptr;
  errno = 0;
  const long long value = std::strtoll(text->c_str(), &end, 10);
  if (errno != 0 || end == text->c_str()) {
    return std::nullopt;
  }
  return value;
}

bool path_exists(const std::string& path) {
  std::error_code ec;
  return fs::exists(path, ec);
}

std::vector<std::string> list_directory(const std::string& path) {
  std::vector<std::string> entries;
  std::error_code ec;
  if (!fs::exists(path, ec) || !fs::is_directory(path, ec)) {
    return entries;
  }
  for (const auto& entry : fs::directory_iterator(path, ec)) {
    if (ec) {
      break;
    }
    entries.push_back(entry.path().filename().string());
  }
  std::sort(entries.begin(), entries.end());
  return entries;
}

std::vector<int> parse_cpu_list(const std::string& text) {
  std::vector<int> cpus;
  const char* data = text.data();
  const char* const end = data + text.size();
  const char* entry_start = data;
  for (;;) {
    const char* entry_end = entry_start;
    while (entry_end != end && *entry_end != ',') {
      ++entry_end;
    }
    parse_entry(entry_start, entry_end, cpus);
    if (entry_end == end) {
      break;
    }
    entry_start = entry_end + 1;
  }
  std::sort(cpus.begin(), cpus.end());
  cpus.erase(std::unique(cpus.begin(), cpus.end()), cpus.end());
  return cpus;
}

std::optional<long long> parse_size_bytes(const std::string& text) {
  std::string value = trim(text);
  if (value.empty()) {
    return std::nullopt;
  }
  long long multiplier = 1;
  const char suffix = value.back();
  if (suffix == 'K' || suffix == 'k') {
    multiplier = 1024LL;
    value.pop_back();
  } else if (suffix == 'M' || suffix == 'm') {
    multiplier = 1024LL * 1024LL;
    value.pop_back();
  } else if (suffix == 'G' || suffix == 'g') {
    multiplier = 1024LL * 1024LL * 1024LL;
    value.pop_back();
  }
  value = trim(value);
  if (value.empty()) {
    return std::nullopt;
  }
  char* end = nullptr;
  errno = 0;
  const long long base = std::strtoll(value.c_str(), &end, 10);
  if (errno != 0 || end == value.c_str()) {
    return std::nullopt;
  }
  return base * multiplier;
}

std::vector<int> read_path_as_cpulist(const std::string& path) {
  const auto text = read_text_file(path);
  if (!text) {
    return {};
  }
  return parse_cpu_list(*text);
}

// ---------------------------------------------------------------------------
// cpumask parsing adapted from hwloc 2.16.0 hwloc__read_path_as_cpumask()
// in hwloc/topology-linux.c. Kernel cpumasks are comma-separated 32-bit
// words, with the least significant word on the right.
// ---------------------------------------------------------------------------

std::vector<int> read_path_as_cpumask(const std::string& path) {
  const auto text = read_text_file(path);
  if (!text) {
    return {};
  }

  std::vector<uint32_t> maps;
  const char* p = text->c_str();
  while (*p != '\0') {
    char* end = nullptr;
    const unsigned long map = std::strtoul(p, &end, 16);
    if (end == p) {
      break;
    }
    maps.push_back(static_cast<uint32_t>(map));
    while (*end == ' ' || *end == '\t') {
      ++end;
    }
    if (*end != ',') {
      break;
    }
    p = end + 1;
  }

  std::vector<int> cpus;
  for (size_t i = 0; i < maps.size(); ++i) {
    const uint32_t map = maps[maps.size() - 1 - i];
    for (uint32_t bit = 0; bit < 32; ++bit) {
      if ((map & (UINT32_C(1) << bit)) != 0) {
        cpus.push_back(static_cast<int>(i * 32 + bit));
      }
    }
  }
  std::sort(cpus.begin(), cpus.end());
  cpus.erase(std::unique(cpus.begin(), cpus.end()), cpus.end());
  return cpus;
}

// ---------------------------------------------------------------------------
// sysfs CPU discovery, topology and cache layout adapted from hwloc 2.16.0
// look_sysfscpu() in hwloc/topology-linux.c.
// ---------------------------------------------------------------------------

std::vector<int> online_cpus() {
  const auto online = read_path_as_cpulist("/sys/devices/system/cpu/online");
  if (!online.empty()) {
    return online;
  }

  // Fallback when the aggregate online file is unavailable.
  std::vector<int> cpus;
  const auto entries = list_directory("/sys/devices/system/cpu");
  for (const auto& entry : entries) {
    if (entry.rfind("cpu", 0) != 0) {
      continue;
    }
    const char* name = entry.c_str() + 3;
    char* end = nullptr;
    const unsigned long cpu = std::strtoul(name, &end, 0);
    if (end == name) {
      continue;
    }
    const std::string base = "/sys/devices/system/cpu/" + entry;
    if (const auto online_text = read_text_file(base + "/online")) {
      if (std::atoi(online_text->c_str()) == 0) {
        continue;
      }
    }
    if (!path_exists(base + "/topology")) {
      continue;
    }
    cpus.push_back(static_cast<int>(cpu));
  }
  std::sort(cpus.begin(), cpus.end());
  cpus.erase(std::unique(cpus.begin(), cpus.end()), cpus.end());
  return cpus;
}

std::vector<CpuTopologyEntry> read_cpu_topology() {
  std::vector<CpuTopologyEntry> entries;
  const auto online = online_cpus();
  const std::set<int> online_set(online.begin(), online.end());
  // hwloc look_sysfscpu(): -1 means unknown. Some AMD compute-unit CPUs
  // expose different core_id values for thread siblings; in that case each
  // sibling is treated as its own core.
  int threadwithcoreid = -1;

  for (int cpu : online) {
    const std::string base = "/sys/devices/system/cpu/cpu" + std::to_string(cpu) + "/topology/";
    if (!path_exists(base)) {
      continue;
    }

    CpuTopologyEntry entry;
    entry.cpu = cpu;
    if (const auto package = read_integer_file(base + "physical_package_id")) {
      entry.package = static_cast<int>(*package);
    }
    if (const auto core = read_integer_file(base + "core_id")) {
      entry.core = static_cast<int>(*core);
    }
    if (const auto die = read_integer_file(base + "die_id")) {
      entry.die = static_cast<int>(*die);
    }
    if (const auto cluster = read_integer_file(base + "cluster_id")) {
      entry.cluster = static_cast<int>(*cluster);
    }

    // New kernels expose core_cpus / package_cpus / die_cpus / cluster_cpus;
    // older kernels expose thread_siblings / core_siblings. Prefer the cpumask,
    // then fall back to the *_list variant, matching hwloc look_sysfscpu().
    entry.siblings = read_topology_group_cpus(base, "core_cpus", "thread_siblings");
    filter_online_and_sort(entry.siblings, online_set);
    if (entry.siblings.empty()) {
      entry.siblings.push_back(cpu);
    }

    entry.package_cpus = read_topology_group_cpus(base, "package_cpus", "core_siblings");
    filter_online_and_sort(entry.package_cpus, online_set);
    entry.die_cpus = read_topology_group_cpus(base, "die_cpus", nullptr);
    filter_online_and_sort(entry.die_cpus, online_set);
    entry.cluster_cpus = read_topology_group_cpus(base, "cluster_cpus", nullptr);
    filter_online_and_sort(entry.cluster_cpus, online_set);
    if (const auto capacity = read_integer_file(
            "/sys/devices/system/cpu/cpu" + std::to_string(cpu) + "/cpu_capacity")) {
      entry.capacity = *capacity;
    }

    if (entry.siblings.size() > 1) {
      if (threadwithcoreid == -1) {
        const auto my_core = read_integer_file(base + "core_id");
        int sibling_id = -1;
        for (int sibling : entry.siblings) {
          if (sibling != cpu) {
            sibling_id = sibling;
            break;
          }
        }
        if (my_core && sibling_id >= 0) {
          const std::string sibling_base =
              "/sys/devices/system/cpu/cpu" + std::to_string(sibling_id) + "/topology/";
          if (const auto sibling_core = read_integer_file(sibling_base + "core_id")) {
            threadwithcoreid = (*sibling_core != *my_core) ? 1 : 0;
          }
        }
      }
      if (threadwithcoreid == 1) {
        entry.siblings.assign(1, cpu);
      }
    }

    entries.push_back(std::move(entry));
  }

#if defined(__x86_64__) || defined(__i386__)
  // Topology fallback adapted from hwloc topology-x86.c: fill missing CPUs
  // individually (not only when sysfs provides no entries at all) by binding
  // to each missing CPU and reading CPUID extended topology leaves.
  std::set<int> resolved_cpus;
  for (const auto& entry : entries) {
    resolved_cpus.insert(entry.cpu);
  }
  std::vector<int> fallback_cpus;
  for (int cpu : online) {
    if (resolved_cpus.find(cpu) == resolved_cpus.end()) {
      fallback_cpus.push_back(cpu);
    }
  }
  if (entries.empty() && fallback_cpus.empty()) {
    const long count = sysconf(_SC_NPROCESSORS_ONLN);
    for (long cpu = 0; cpu < count; ++cpu) {
      fallback_cpus.push_back(static_cast<int>(cpu));
    }
  }

  if (!fallback_cpus.empty()) {
    const std::set<int> fallback_set(fallback_cpus.begin(), fallback_cpus.end());
    const auto cpuid_entries = platform::x86::read_cpuid_topology(fallback_cpus);
    for (const auto& cpuid_entry : cpuid_entries) {
      CpuTopologyEntry entry;
      entry.cpu = cpuid_entry.cpu;
      entry.package = cpuid_entry.package;
      entry.die = cpuid_entry.die;
      entry.core = cpuid_entry.core;
      entry.cluster = cpuid_entry.cluster;
      entries.push_back(std::move(entry));
    }
    for (auto& entry : entries) {
      if (fallback_set.find(entry.cpu) == fallback_set.end()) {
        continue;
      }
      entry.siblings.clear();
      for (const auto& other : entries) {
        if (other.package == entry.package && other.core >= 0 && other.core == entry.core) {
          entry.siblings.push_back(other.cpu);
        }
      }
      if (entry.siblings.empty()) {
        entry.siblings.push_back(entry.cpu);
      }
      std::sort(entry.siblings.begin(), entry.siblings.end());
      entry.siblings.erase(std::unique(entry.siblings.begin(), entry.siblings.end()),
                           entry.siblings.end());
    }
  }
#endif

  // Some firmware/sysfs combinations omit core_id even though the sibling
  // mask is available. Derive a stable core key per sibling group, avoiding
  // collisions with real core_id values in the same package/die.
  std::map<std::pair<int, int>, std::set<int>> used_cores;
  for (const auto& entry : entries) {
    if (entry.core >= 0) {
      used_cores[{entry.package, entry.die}].insert(entry.core);
    }
  }
  std::map<std::tuple<int, int, std::vector<int>>, int> synthetic_cores;
  for (auto& entry : entries) {
    if (entry.core >= 0) {
      continue;
    }
    const auto key = std::make_tuple(entry.package, entry.die, entry.siblings);
    if (const auto existing = synthetic_cores.find(key);
        existing != synthetic_cores.end()) {
      entry.core = existing->second;
      continue;
    }
    auto& used = used_cores[{entry.package, entry.die}];
    int candidate = entry.siblings.empty()
                        ? entry.cpu
                        : *std::min_element(entry.siblings.begin(), entry.siblings.end());
    while (used.find(candidate) != used.end()) {
      ++candidate;
    }
    used.insert(candidate);
    synthetic_cores.emplace(key, candidate);
    entry.core = candidate;
  }

  // Fill package/die/cluster CPU sets for CPUs whose sysfs group masks were
  // missing (for example CPUs resolved through the CPUID topology fallback),
  // and for old kernels that only expose per-CPU IDs.
  std::map<int, std::vector<int>> package_members;
  std::map<std::pair<int, int>, std::vector<int>> die_members;
  std::map<std::pair<int, int>, std::vector<int>> cluster_members;
  for (const auto& entry : entries) {
    if (entry.package >= 0) {
      package_members[entry.package].push_back(entry.cpu);
    }
    if (entry.die >= 0) {
      die_members[{entry.package, entry.die}].push_back(entry.cpu);
    }
    if (entry.cluster >= 0) {
      cluster_members[{entry.package, entry.cluster}].push_back(entry.cpu);
    }
  }
  for (auto& entry : entries) {
    if (entry.package_cpus.empty() && entry.package >= 0) {
      entry.package_cpus = package_members[entry.package];
    }
    if (entry.die_cpus.empty() && entry.die >= 0) {
      entry.die_cpus = die_members[{entry.package, entry.die}];
    }
    if (entry.cluster_cpus.empty() && entry.cluster >= 0) {
      entry.cluster_cpus = cluster_members[{entry.package, entry.cluster}];
    }
    for (auto* group : {&entry.package_cpus, &entry.die_cpus, &entry.cluster_cpus}) {
      std::sort(group->begin(), group->end());
      group->erase(std::unique(group->begin(), group->end()), group->end());
    }
  }
  std::sort(entries.begin(), entries.end(),
            [](const CpuTopologyEntry& a, const CpuTopologyEntry& b) {
              return a.cpu < b.cpu;
            });
  return entries;
}

std::vector<CacheInstance> read_cache_instances() {
  std::vector<CacheInstance> instances;
  std::set<std::string> seen;
  const auto online = online_cpus();
  const std::set<int> online_set(online.begin(), online.end());

  for (int cpu : online) {
    for (int index = 0; index < 10; ++index) {
      const std::string base = "/sys/devices/system/cpu/cpu" + std::to_string(cpu) +
                               "/cache/index" + std::to_string(index) + "/";

      // hwloc reads shared_cpu_map (cpumask) and keeps caches whose first
      // online CPU is the current CPU, which naturally deduplicates the
      // per-CPU symlinks. Use shared_cpu_list as a fallback.
      std::vector<int> cacheset = read_path_as_cpumask(base + "shared_cpu_map");
      if (cacheset.empty()) {
        cacheset = read_path_as_cpulist(base + "shared_cpu_list");
      }
      if (cacheset.empty()) {
        // hwloc fallback: some architectures return an empty shared cache
        // map; use the sibling/core set instead.
        const std::string topology_base =
            "/sys/devices/system/cpu/cpu" + std::to_string(cpu) + "/topology/";
        if (path_exists(topology_base + "core_cpus")) {
          cacheset = read_path_as_cpumask(topology_base + "core_cpus");
        } else if (path_exists(topology_base + "thread_siblings")) {
          cacheset = read_path_as_cpumask(topology_base + "thread_siblings");
        }
        if (cacheset.empty()) {
          cacheset = read_path_as_cpulist(topology_base + "thread_siblings_list");
        }
      }
      filter_online_and_sort(cacheset, online_set);
      if (cacheset.empty() || cacheset.front() != cpu) {
        continue;
      }

      const auto depth = read_integer_file(base + "level");
      if (!depth) {
        continue;
      }

      CacheInstance instance;
      instance.level = static_cast<int>(*depth);

      const auto type = read_text_file(base + "type");
      if (type) {
        if (type->rfind("Data", 0) == 0) {
          instance.type = "Data";
        } else if (type->rfind("Instruction", 0) == 0) {
          instance.type = "Instruction";
        } else if (type->rfind("Unified", 0) == 0) {
          instance.type = "Unified";
        } else {
          instance.type = *type;
        }
      } else {
        instance.type = "Unified";
      }

      const auto size_text = read_text_file(base + "size");
      if (!size_text) {
        continue;
      }
      instance.size_bytes = parse_size_bytes(*size_text).value_or(-1);
      if (instance.size_bytes < 0) {
        continue;
      }

      instance.line_bytes = read_integer_file(base + "coherency_line_size").value_or(-1);
      instance.sets = read_integer_file(base + "number_of_sets").value_or(-1);
      const long long lines_per_tag =
          read_integer_file(base + "physical_line_partition").value_or(1);

      // hwloc intentionally computes associativity from size/line/sets rather
      // than trusting ways_of_associativity, which is inconsistent across
      // architectures. Unknown associativity is represented as 0 by hwloc;
      // our fact model uses -1 for unavailable/unknown.
      if (instance.line_bytes <= 0 || lines_per_tag <= 0 || instance.sets <= 0 ||
          instance.sets == 1) {
        instance.ways = -1;
      } else {
        instance.ways = instance.size_bytes / instance.line_bytes / lines_per_tag /
                        instance.sets;
      }

      instance.shared_cpus = cacheset;
      instance.shared_cpu_text = join_ints(cacheset);
      instance.id = read_integer_file(base + "id").value_or(-1);
      instance.source = "sysfs:" + base;

      const std::string key = std::to_string(instance.level) + "|" + instance.type + "|" +
                              instance.shared_cpu_text + "|" +
                              std::to_string(instance.size_bytes) + "|" +
                              std::to_string(instance.ways) + "|" +
                              std::to_string(instance.sets) + "|" +
                              std::to_string(instance.line_bytes);
      if (seen.insert(key).second) {
        instances.push_back(std::move(instance));
      }
    }
  }

#if defined(__x86_64__) || defined(__i386__)
  // CPUID cache fallback adapted from hwloc topology-x86.c. Merge it with
  // sysfs results at cache level/type granularity so that partially exposed
  // sysfs caches (for example missing L3) can still be completed.
  std::set<std::string> known_cache_types;
  const auto cpuid_caches = platform::x86::read_cpuid_caches();
  for (const auto& instance : instances) {
    known_cache_types.insert(std::to_string(instance.level) + "|" + instance.type);
  }
  // Fill inclusive/exclusive flags from CPUID when sysfs has no such field.
  for (auto& instance : instances) {
    if (instance.inclusive >= 0) {
      continue;
    }
    for (const auto& cpuid_cache : cpuid_caches) {
      if (cpuid_cache.level == instance.level && cpuid_cache.type == instance.type) {
        instance.inclusive = cpuid_cache.inclusive ? 1 : 0;
        break;
      }
    }
  }
  for (const auto& cpuid_cache : cpuid_caches) {
    const std::string cache_type_key =
        std::to_string(cpuid_cache.level) + "|" + cpuid_cache.type;
    if (known_cache_types.find(cache_type_key) != known_cache_types.end()) {
      continue;
    }
    const int shared_threads = cpuid_cache.shared_threads > 0 ? cpuid_cache.shared_threads : 1;
    int instance_count = static_cast<int>(online.size()) / shared_threads;
    if (instance_count < 1) {
      instance_count = 1;
    }
    for (int i = 0; i < instance_count; ++i) {
      CacheInstance instance;
      instance.level = cpuid_cache.level;
      instance.type = cpuid_cache.type;
      instance.size_bytes = cpuid_cache.size_bytes;
      instance.ways = cpuid_cache.ways;
      instance.sets = cpuid_cache.sets;
      instance.line_bytes = cpuid_cache.line_bytes;
      instance.id = -1;
      instance.inclusive = cpuid_cache.inclusive ? 1 : 0;
      instance.source = cpuid_cache.source;

      const size_t begin = static_cast<size_t>(i * shared_threads);
      const size_t end = std::min(online.size(), begin + static_cast<size_t>(shared_threads));
      for (size_t j = begin; j < end; ++j) {
        instance.shared_cpus.push_back(online[j]);
      }
      if (instance.shared_cpus.empty() && !online.empty()) {
        instance.shared_cpus = online;
      }
      instance.shared_cpu_text = join_ints(instance.shared_cpus);
      instances.push_back(std::move(instance));
    }
    known_cache_types.insert(cache_type_key);
  }
#endif

  std::sort(instances.begin(), instances.end(),
            [](const CacheInstance& a, const CacheInstance& b) {
              if (a.level != b.level) return a.level < b.level;
              if (a.type != b.type) return a.type < b.type;
              if (a.size_bytes != b.size_bytes) return a.size_bytes < b.size_bytes;
              if (a.shared_cpu_text != b.shared_cpu_text)
                return a.shared_cpu_text < b.shared_cpu_text;
              return a.source < b.source;
            });
  return instances;
}

// ---------------------------------------------------------------------------
// Frequency/capacity and CPU-kind helpers adapted from hwloc 2.16.0
// hwloc_fill_sysfscpukinds_arrays() and look_sysfscpukinds_by_pmu_sets()
// in hwloc/topology-linux.c.
// ---------------------------------------------------------------------------

std::optional<long long> read_cpu_max_frequency_khz(int cpu) {
  return read_integer_file("/sys/devices/system/cpu/cpu" + std::to_string(cpu) +
                           "/cpufreq/cpuinfo_max_freq");
}

std::optional<long long> read_cpu_base_frequency_mhz(int cpu) {
  const std::string prefix = "/sys/devices/system/cpu/cpu" + std::to_string(cpu) + "/";

  bool has_base_frequency = false;
  if (const auto base = read_integer_file(prefix + "cpufreq/base_frequency")) {
    has_base_frequency = true;
    if (*base > 0) {
      // base_frequency is reported in kHz by intel_pstate.
      return *base / 1000;
    }
  }

  if (!has_base_frequency) {
    // hwloc falls back to acpi_cppc/nominal_freq when cpufreq/base_frequency
    // is unavailable; nominal_freq is already in MHz.
    if (const auto nominal = read_integer_file(prefix + "acpi_cppc/nominal_freq")) {
      if (*nominal > 0) {
        return *nominal;
      }
    }
  }
  return std::nullopt;
}

CoreTypeCpuSets read_core_type_cpu_sets() {
  CoreTypeCpuSets result;

  // hwloc look_sysfscpukinds_by_pmu_sets(): Intel core/atom/lowpower PMU
  // sets expose performance and efficiency CPU groups.
  const auto atom = read_path_as_cpulist("/sys/devices/cpu_atom/cpus");
  const auto core = read_path_as_cpulist("/sys/devices/cpu_core/cpus");
  const auto lowpower = read_path_as_cpulist("/sys/devices/cpu_lowpower/cpus");

  result.performance = core;
  result.efficiency = atom;
  append_unique(result.efficiency, lowpower);
  result.hybrid = !result.performance.empty() && !result.efficiency.empty();
  if (result.hybrid) {
    result.source =
        "sysfs:/sys/devices/cpu_core/cpus,sysfs:/sys/devices/cpu_atom/cpus";
    if (!lowpower.empty()) {
      result.source += ",sysfs:/sys/devices/cpu_lowpower/cpus";
    }
  }

  if (!result.hybrid) {
    const auto online = online_cpus();

#if defined(__x86_64__) || defined(__i386__)
    // hwloc topology-x86.c look_cpukinds_intel()/look_cpukinds_amd():
    // CPUID.1AH / CPUID.80000026H hybrid core-type fallback.
    for (const auto& cpuid_type : platform::x86::read_cpuid_hybrid_core_types(online)) {
      if (cpuid_type.core_type == 1) {
        result.performance.push_back(cpuid_type.cpu);
      } else if (cpuid_type.core_type == 2) {
        result.efficiency.push_back(cpuid_type.cpu);
      }
    }
    result.hybrid = !result.performance.empty() && !result.efficiency.empty();
    if (!result.hybrid) {
      result.performance.clear();
      result.efficiency.clear();
    } else {
      result.source = "cpuid:leaf_1ah,cpuid:leaf_80000026h";
    }
#endif

    if (!result.hybrid) {
      // hwloc look_sysfscpukinds_by_freq() / look_sysfscpukinds_by_midr_regs()
      // use capacity, base/max frequency and ARM MIDR to distinguish CPU kinds
      // when Intel PMU CPU sets are unavailable.
      std::map<long long, std::vector<int>> by_capacity;
      std::map<long long, std::vector<int>> by_base_frequency;
      std::map<long long, std::vector<int>> by_max_frequency;
      std::map<uint64_t, std::vector<int>> by_midr;

      for (int cpu : online) {
        const std::string prefix =
            "/sys/devices/system/cpu/cpu" + std::to_string(cpu) + "/";
        if (const auto capacity = read_integer_file(prefix + "cpu_capacity")) {
          if (*capacity > 0) {
            by_capacity[*capacity].push_back(cpu);
          }
        }
        if (const auto max_frequency = read_cpu_max_frequency_khz(cpu)) {
          if (*max_frequency > 0) {
            by_max_frequency[*max_frequency].push_back(cpu);
          }
        }
        if (const auto base_frequency = read_cpu_base_frequency_mhz(cpu)) {
          if (*base_frequency > 0) {
            by_base_frequency[*base_frequency].push_back(cpu);
          }
        }
        if (const auto midr = read_hex_file(prefix + "regs/identification/midr_el1")) {
          if (*midr != 0) {
            // Group by implementer and part number; architecture, variant and
            // revision bits must not split the same core type across clusters.
            by_midr[*midr & UINT32_C(0xFF00FFF0)].push_back(cpu);
          }
        }
      }

      auto apply_groups = [&](const auto& groups, const char* source) -> bool {
        if (groups.size() < 2) {
          return false;
        }
        auto highest = std::prev(groups.end());
        result.performance = highest->second;
        result.efficiency.clear();
        for (auto it = groups.begin(); it != highest; ++it) {
          append_unique(result.efficiency, it->second);
        }
        result.hybrid = !result.performance.empty() && !result.efficiency.empty();
        if (result.hybrid) {
          result.source = source;
        }
        return result.hybrid;
      };

      // Capacity is the most reliable generic signal (ARM big.LITTLE and
      // x86 hybrid CPUs).
      if (apply_groups(
              by_capacity,
              "sysfs:/sys/devices/system/cpu/cpu*/cpu_capacity")) {
        // classified
      } else if (apply_groups(
                     by_base_frequency,
                     "sysfs:/sys/devices/system/cpu/cpu*/cpufreq/base_frequency,"
                     "acpi_cppc/nominal_freq")) {
        // classified
      } else if (by_max_frequency.size() >= 2) {
        // hwloc ignores small turbo-max differences up to 10% when base
        // frequency is unavailable.
        const long long min_frequency = by_max_frequency.begin()->first;
        const long long max_frequency = by_max_frequency.rbegin()->first;
        if (min_frequency > 0 &&
            (max_frequency - min_frequency) * 100 >= min_frequency * 10) {
          apply_groups(
              by_max_frequency,
              "sysfs:/sys/devices/system/cpu/cpu*/cpufreq/cpuinfo_max_freq");
        }
      }

      if (!result.hybrid && by_midr.size() >= 2) {
        // Last-resort ARM MIDR grouping when capacity/frequency attributes are
        // unavailable; MIDR part values identify distinct core types.
        apply_groups(
            by_midr,
            "sysfs:/sys/devices/system/cpu/cpu*/regs/identification/midr_el1");
      }
    }
  }

  std::sort(result.performance.begin(), result.performance.end());
  result.performance.erase(
      std::unique(result.performance.begin(), result.performance.end()),
      result.performance.end());
  std::sort(result.efficiency.begin(), result.efficiency.end());
  result.efficiency.erase(
      std::unique(result.efficiency.begin(), result.efficiency.end()),
      result.efficiency.end());
  return result;
}

}  // namespace hwpersonal::platform::linux
