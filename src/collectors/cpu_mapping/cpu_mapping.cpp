/*
 * Allowed CPU-set reading adapted from hwloc 2.16.0
 * hwloc_linux_find_kernel_nr_cpus() and hwloc_linux_get_tid_cpubind()
 * in hwloc/topology-linux.c (BSD-3-Clause).
 * See docs/licenses/hwloc-COPYING.
 */

#include "hwpersonal/collectors.hpp"

#include <sched.h>

#include <algorithm>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <tuple>
#include <vector>

#include "hwpersonal/platform/arm64/cpu_identity.hpp"
#include "hwpersonal/platform/linux/sysfs.hpp"
#include "hwpersonal/platform/x86/cpu_identity.hpp"

namespace hwpersonal {
namespace {

std::vector<int> read_allowed_cpus() {
  // hwloc sizes the CPU set dynamically so it also works on systems with
  // more CPUs than the compile-time CPU_SETSIZE.
  int nr_cpus = 1;
  if (const auto possible =
          platform::linux::read_path_as_cpulist("/sys/devices/system/cpu/possible");
      !possible.empty()) {
    nr_cpus = possible.back() + 1;
  }

  while (nr_cpus > 0) {
    const size_t setsize = CPU_ALLOC_SIZE(nr_cpus);
    cpu_set_t* set = CPU_ALLOC(nr_cpus);
    if (set == nullptr) {
      break;
    }
    const int err = sched_getaffinity(0, setsize, set);
    if (err == 0) {
      std::vector<int> cpus;
      for (int cpu = 0; cpu < nr_cpus; ++cpu) {
        if (CPU_ISSET_S(cpu, setsize, set)) {
          cpus.push_back(cpu);
        }
      }
      CPU_FREE(set);
      return cpus;
    }
    CPU_FREE(set);
    nr_cpus *= 2;
    if (nr_cpus > 65536) {
      break;
    }
  }

  std::ifstream in("/proc/self/status");
  std::string line;
  while (std::getline(in, line)) {
    if (line.rfind("Cpus_allowed_list:", 0) == 0) {
      return platform::linux::parse_cpu_list(line.substr(18));
    }
  }
  return {};
}

JsonValue ints_to_array(const std::vector<int>& values) {
  JsonValue array = JsonValue::array();
  for (int value : values) {
    array.push_back(value);
  }
  return array;
}

}  // namespace

FactList collect_cpu_mapping(const CollectionConfig& config) {
  FactList facts;
  const auto entries = platform::linux::read_cpu_topology();

  if (config.enabled("cpu_mapping", "logical_to_physical")) {
    if (!entries.empty()) {
      JsonValue rows = JsonValue::array();
      for (const auto& entry : entries) {
        JsonValue row = JsonValue::object();
        row["cpu"] = entry.cpu;
        row["package"] = entry.package;
        row["die"] = entry.die;
        row["core"] = entry.core;
        row["cluster"] = entry.cluster;
        row["siblings"] = ints_to_array(entry.siblings);
        rows.push_back(std::move(row));
      }
      add_fact(facts, "cpu_mapping", "logical_to_physical", std::move(rows), "table",
               FactStatus::Ok, "sysfs:/sys/devices/system/cpu/cpu*/topology");
    } else {
      add_fact(facts, "cpu_mapping", "logical_to_physical", nullptr, "table",
               FactStatus::NotAvailable, "sysfs:/sys/devices/system/cpu/cpu*/topology");
    }
  }

  if (config.enabled("cpu_mapping", "thread_siblings")) {
    if (!entries.empty()) {
      JsonValue rows = JsonValue::array();
      for (const auto& entry : entries) {
        JsonValue row = JsonValue::object();
        row["cpu"] = entry.cpu;
        row["siblings"] = ints_to_array(entry.siblings);
        rows.push_back(std::move(row));
      }
      add_fact(facts, "cpu_mapping", "thread_siblings", std::move(rows), "table",
               FactStatus::Ok, "sysfs:/sys/devices/system/cpu/cpu*/topology");
    } else {
      add_fact(facts, "cpu_mapping", "thread_siblings", nullptr, "table",
               FactStatus::NotAvailable, "sysfs:/sys/devices/system/cpu/cpu*/topology");
    }
  }

  if (config.enabled("cpu_mapping", "allowed_cpuset")) {
    const auto cpus = read_allowed_cpus();
    if (!cpus.empty()) {
      add_fact(facts, "cpu_mapping", "allowed_cpuset", ints_to_array(cpus), "list",
               FactStatus::Ok, "sched_getaffinity(0)", "effective");
    } else {
      add_fact(facts, "cpu_mapping", "allowed_cpuset", nullptr, "list",
               FactStatus::NotAvailable, "sched_getaffinity(0)", "effective");
    }
  }

  if (config.enabled("cpu_mapping", "per_core_details")) {
    struct CoreGroup {
      int package = -1;
      int die = -1;
      int core = -1;
      int cluster = -1;
      std::vector<int> logical_cpus;
    };

    std::map<std::tuple<int, int, int>, CoreGroup> groups;
    for (const auto& entry : entries) {
      const auto key = std::make_tuple(entry.package, entry.die, entry.core);
      auto& group = groups[key];
      group.package = entry.package;
      group.die = entry.die;
      group.core = entry.core;
      group.cluster = entry.cluster;
      group.logical_cpus.push_back(entry.cpu);
    }

    if (groups.empty()) {
      add_fact(facts, "cpu_mapping", "per_core_details", nullptr, "table",
               FactStatus::NotAvailable, "sysfs:/sys/devices/system/cpu/cpu*/topology");
    } else {
      const auto core_sets = platform::linux::read_core_type_cpu_sets();
      const auto cache_instances = platform::linux::read_cache_instances();
      JsonValue rows = JsonValue::array();
      for (auto& [key, group] : groups) {
        (void)key;
        std::sort(group.logical_cpus.begin(), group.logical_cpus.end());
        group.logical_cpus.erase(
            std::unique(group.logical_cpus.begin(), group.logical_cpus.end()),
            group.logical_cpus.end());

        JsonValue row = JsonValue::object();
        row["package"] = group.package;
        row["die"] = group.die;
        row["core"] = group.core;
        row["cluster"] = group.cluster;
        row["logical_cpus"] = ints_to_array(group.logical_cpus);
        row["threads_per_core"] = static_cast<int>(group.logical_cpus.size());

#if defined(__x86_64__) || defined(__i386__)
        {
          const auto identity = platform::x86::read_cpu_identity();
          if (identity.supported) {
            row["vendor"] = identity.vendor;
            row["microarchitecture"] = identity.microarchitecture;
          }
        }
#elif defined(__aarch64__)
        {
          const int cpu = group.logical_cpus.empty() ? 0 : group.logical_cpus.front();
          const auto identity = platform::arm64::read_cpu_identity(cpu);
          if (identity.supported) {
            row["vendor"] = identity.vendor;
            row["microarchitecture"] = identity.microarchitecture;
            row["arm_midr"] = identity.midr;
            row["arm_implementer"] = identity.implementer;
            row["arm_part"] = identity.part;
          }
        }
#endif

        JsonValue core_caches = JsonValue::array();
        for (const auto& cache : cache_instances) {
          bool shared = false;
          for (int cpu : group.logical_cpus) {
            if (std::find(cache.shared_cpus.begin(), cache.shared_cpus.end(), cpu) !=
                cache.shared_cpus.end()) {
              shared = true;
              break;
            }
          }
          if (!shared) {
            continue;
          }
          JsonValue cache_row = JsonValue::object();
          cache_row["level"] = cache.level;
          cache_row["type"] = cache.type;
          cache_row["size_bytes"] = cache.size_bytes;
          cache_row["ways"] = cache.ways;
          cache_row["sets"] = cache.sets;
          cache_row["shared_cpu_list"] = ints_to_array(cache.shared_cpus);
          core_caches.push_back(std::move(cache_row));
        }
        row["cache_instances"] = std::move(core_caches);

        std::string core_type = "homogeneous";
        if (core_sets.hybrid && !group.logical_cpus.empty()) {
          const int cpu = group.logical_cpus.front();
          if (std::find(core_sets.performance.begin(), core_sets.performance.end(), cpu) !=
              core_sets.performance.end()) {
            core_type = "performance";
          } else if (std::find(core_sets.efficiency.begin(), core_sets.efficiency.end(),
                               cpu) != core_sets.efficiency.end()) {
            core_type = "efficiency";
          } else {
            core_type = "unknown";
          }
        }
        row["core_type"] = core_type;

        std::optional<long long> max_frequency_khz;
        std::optional<long long> base_frequency_mhz;
        for (int cpu : group.logical_cpus) {
          if (const auto value = platform::linux::read_cpu_max_frequency_khz(cpu)) {
            if (!max_frequency_khz || *value > *max_frequency_khz) {
              max_frequency_khz = value;
            }
          }
          if (const auto value = platform::linux::read_cpu_base_frequency_mhz(cpu)) {
            if (!base_frequency_mhz || *value > *base_frequency_mhz) {
              base_frequency_mhz = value;
            }
          }
        }
        row["max_frequency_khz"] =
            max_frequency_khz ? JsonValue(*max_frequency_khz) : JsonValue(nullptr);
        row["base_frequency_mhz"] =
            base_frequency_mhz ? JsonValue(*base_frequency_mhz) : JsonValue(nullptr);
        rows.push_back(std::move(row));
      }
      add_fact(facts, "cpu_mapping", "per_core_details", std::move(rows), "table",
               FactStatus::Ok, "sysfs:/sys/devices/system/cpu/cpu*/topology");
    }
  }

  if (config.enabled("cpu_mapping", "topology_summary")) {
    if (entries.empty()) {
      add_fact(facts, "cpu_mapping", "topology_summary", nullptr, "table",
               FactStatus::NotAvailable, "sysfs:/sys/devices/system/cpu/cpu*/topology");
    } else {
      std::set<int> packages;
      std::set<int> dies;
      std::set<int> clusters;
      std::map<int, std::vector<int>> package_cpus;
      std::map<int, std::set<int>> package_dies;
      std::map<int, std::set<int>> package_clusters;
      std::map<int, std::set<std::tuple<int, int>>> package_cores;
      for (const auto& entry : entries) {
        if (entry.package >= 0) {
          packages.insert(entry.package);
          package_cpus[entry.package].push_back(entry.cpu);
        }
        if (entry.die >= 0) {
          dies.insert(entry.die);
          if (entry.package >= 0) package_dies[entry.package].insert(entry.die);
        }
        if (entry.cluster >= 0) {
          clusters.insert(entry.cluster);
          if (entry.package >= 0) package_clusters[entry.package].insert(entry.cluster);
        }
        if (entry.package >= 0 && entry.core >= 0) {
          package_cores[entry.package].insert({entry.die, entry.core});
        }
      }

      JsonValue summary = JsonValue::object();
      summary["package_count"] = static_cast<int>(packages.size());
      summary["die_count"] = static_cast<int>(dies.size());
      summary["cluster_count"] = static_cast<int>(clusters.size());
      summary["logical_cpus"] = static_cast<int>(entries.size());
      JsonValue package_rows = JsonValue::array();
      for (const int package : packages) {
        JsonValue row = JsonValue::object();
        row["package"] = package;
        row["logical_cpus"] = ints_to_array(package_cpus[package]);
        row["physical_cores"] = static_cast<int>(package_cores[package].size());
        JsonValue die_list = JsonValue::array();
        for (int die : package_dies[package]) die_list.push_back(die);
        row["dies"] = std::move(die_list);
        JsonValue cluster_list = JsonValue::array();
        for (int cluster : package_clusters[package]) cluster_list.push_back(cluster);
        row["clusters"] = std::move(cluster_list);
        package_rows.push_back(std::move(row));
      }
      summary["packages"] = std::move(package_rows);
      add_fact(facts, "cpu_mapping", "topology_summary", std::move(summary), "table",
               FactStatus::Ok, "sysfs:/sys/devices/system/cpu/cpu*/topology");
    }
  }

  return facts;
}

}  // namespace hwpersonal
