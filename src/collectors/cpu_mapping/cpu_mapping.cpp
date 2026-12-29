#include "hwpersonal/collectors.hpp"

#include <algorithm>
#include <map>
#include <set>
#include <sstream>
#include <tuple>
#include <vector>

#include "hwpersonal/platform/arm64/cpu_identity.hpp"
#include "hwpersonal/platform/linux/affinity.hpp"
#include "hwpersonal/platform/linux/numa.hpp"
#include "hwpersonal/platform/linux/sysfs.hpp"
#include "hwpersonal/platform/x86/cpu_identity.hpp"
#include "hwpersonal/utils/json_helpers.hpp"

namespace hwpersonal {

CpuMappingCollector::CpuMappingCollector() : CollectorBase("cpu_mapping") {}

FactList CpuMappingCollector::run(const CollectionConfig& config) const {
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
        row["siblings"] = int_vector_to_json(entry.siblings);
        row["package_cpus"] = int_vector_to_json(entry.package_cpus);
        row["die_cpus"] = int_vector_to_json(entry.die_cpus);
        row["cluster_cpus"] = int_vector_to_json(entry.cluster_cpus);
        row["capacity"] =
            entry.capacity >= 0 ? JsonValue(entry.capacity) : JsonValue(nullptr);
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
        row["siblings"] = int_vector_to_json(entry.siblings);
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
    const auto cpus = platform::linux::read_allowed_cpus();
    if (!cpus.empty()) {
      add_fact(facts, "cpu_mapping", "allowed_cpuset", int_vector_to_json(cpus), "list",
               FactStatus::Ok, "sched_getaffinity(0)", "effective");
    } else {
      add_fact(facts, "cpu_mapping", "allowed_cpuset", nullptr, "list",
               FactStatus::NotAvailable, "sched_getaffinity(0)", "effective");
    }
  }

  if (config.enabled("cpu_mapping", "allowed_topology_summary")) {
    const auto allowed_cpus = platform::linux::read_allowed_cpus();
    const std::set<int> allowed_set(allowed_cpus.begin(), allowed_cpus.end());
    if (allowed_cpus.empty() || entries.empty()) {
      add_fact(facts, "cpu_mapping", "allowed_topology_summary", nullptr, "table",
               FactStatus::NotAvailable,
               "sched_getaffinity(0),sysfs:/sys/devices/system/cpu/cpu*/topology",
               "effective");
    } else {
      std::map<std::tuple<int, int, int>, int> core_threads;
      std::set<int> packages;
      std::set<std::pair<int, int>> die_pairs;
      std::set<std::pair<int, int>> cluster_pairs;
      for (const auto& entry : entries) {
        if (allowed_set.find(entry.cpu) == allowed_set.end()) continue;
        ++core_threads[{entry.package, entry.die, entry.core}];
        if (entry.package >= 0) {
          packages.insert(entry.package);
          if (entry.die >= 0) die_pairs.insert({entry.package, entry.die});
          if (entry.cluster >= 0) cluster_pairs.insert({entry.package, entry.cluster});
        }
      }
      if (core_threads.empty()) {
        add_fact(facts, "cpu_mapping", "allowed_topology_summary", nullptr, "table",
                 FactStatus::NotAvailable,
                 "sched_getaffinity(0),sysfs:/sys/devices/system/cpu/cpu*/topology",
                 "effective");
      } else {
        int max_threads_per_core = 0;
        for (const auto& [key, count] : core_threads) {
          (void)key;
          max_threads_per_core = std::max(max_threads_per_core, count);
        }
        JsonValue summary = JsonValue::object();
        summary["logical_cpus"] = static_cast<int>(allowed_cpus.size());
        summary["physical_cores"] = static_cast<int>(core_threads.size());
        summary["max_threads_per_core"] = max_threads_per_core;
        summary["package_count"] = static_cast<int>(packages.size());
        summary["die_count"] = static_cast<int>(die_pairs.size());
        summary["cluster_count"] = static_cast<int>(cluster_pairs.size());

        const auto nodes = platform::linux::read_numa_nodes();
        if (!nodes.empty()) {
          std::vector<int> allowed_nodes;
          for (const auto& node : nodes) {
            const bool has_allowed = std::any_of(
                node.cpus.begin(), node.cpus.end(),
                [&](int cpu) { return allowed_set.find(cpu) != allowed_set.end(); });
            if (has_allowed) allowed_nodes.push_back(node.node);
          }
          summary["numa_node_count"] = static_cast<int>(allowed_nodes.size());
          summary["numa_nodes"] = int_vector_to_json(allowed_nodes);
        }
        add_fact(facts, "cpu_mapping", "allowed_topology_summary", std::move(summary),
                 "table", FactStatus::Ok,
                 "sched_getaffinity(0),sysfs:/sys/devices/system/cpu/cpu*/topology,"
                 "sysfs:/sys/devices/system/node/node*/cpulist",
                 "effective");
      }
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
        row["logical_cpus"] = int_vector_to_json(group.logical_cpus);
        row["threads_per_core"] = static_cast<int>(group.logical_cpus.size());
        long long capacity = -1;
        for (const auto& entry : entries) {
          if (entry.capacity >= 0 &&
              std::find(group.logical_cpus.begin(), group.logical_cpus.end(), entry.cpu) !=
                  group.logical_cpus.end()) {
            capacity = std::max(capacity, entry.capacity);
          }
        }
        row["capacity"] = capacity >= 0 ? JsonValue(capacity) : JsonValue(nullptr);

#if defined(__x86_64__) || defined(__i386__)
        {
          const auto identity = platform::x86::read_cpu_identity();
          if (identity.supported) {
            row["microarchitecture"] = identity.microarchitecture;
          }
        }
#elif defined(__aarch64__)
        {
          const int cpu = group.logical_cpus.empty() ? 0 : group.logical_cpus.front();
          const auto identity = platform::arm64::read_cpu_identity(cpu);
          if (identity.supported) {
            row["microarchitecture"] = identity.microarchitecture;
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
          cache_row["shared_cpu_list"] = int_vector_to_json(cache.shared_cpus);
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
      std::map<std::pair<int, int>, std::vector<int>> die_cpus;
      std::map<std::pair<int, int>, std::vector<int>> cluster_cpus;
      std::map<std::pair<int, int>, std::set<int>> die_cores;
      std::map<std::pair<int, int>, std::set<int>> cluster_cores;
      JsonValue capacity_by_cpu = JsonValue::object();
      for (const auto& entry : entries) {
        if (entry.package >= 0) {
          packages.insert(entry.package);
          package_cpus[entry.package].push_back(entry.cpu);
        }
        if (entry.die >= 0) {
          dies.insert(entry.die);
          if (entry.package >= 0) package_dies[entry.package].insert(entry.die);
          const auto key = std::make_pair(entry.package, entry.die);
          die_cpus[key].push_back(entry.cpu);
          if (entry.core >= 0) die_cores[key].insert(entry.core);
        }
        if (entry.cluster >= 0) {
          clusters.insert(entry.cluster);
          if (entry.package >= 0) package_clusters[entry.package].insert(entry.cluster);
          const auto key = std::make_pair(entry.package, entry.cluster);
          cluster_cpus[key].push_back(entry.cpu);
          if (entry.core >= 0) cluster_cores[key].insert(entry.core);
        }
        if (entry.package >= 0 && entry.core >= 0) {
          package_cores[entry.package].insert({entry.die, entry.core});
        }
        if (entry.capacity >= 0) {
          capacity_by_cpu["cpu" + std::to_string(entry.cpu)] = entry.capacity;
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
        row["logical_cpus"] = int_vector_to_json(package_cpus[package]);
        row["physical_cores"] = static_cast<int>(package_cores[package].size());
        JsonValue die_list = JsonValue::array();
        for (int die : package_dies[package]) die_list.push_back(die);
        row["dies"] = std::move(die_list);
        JsonValue cluster_list = JsonValue::array();
        for (int cluster : package_clusters[package]) cluster_list.push_back(cluster);
        row["clusters"] = std::move(cluster_list);

        JsonValue die_details = JsonValue::array();
        for (const int die : package_dies[package]) {
          const auto key = std::make_pair(package, die);
          JsonValue detail = JsonValue::object();
          detail["die"] = die;
          detail["logical_cpus"] = int_vector_to_json(die_cpus[key]);
          detail["physical_cores"] = static_cast<int>(die_cores[key].size());
          die_details.push_back(std::move(detail));
        }
        row["die_details"] = std::move(die_details);

        JsonValue cluster_details = JsonValue::array();
        for (const int cluster : package_clusters[package]) {
          const auto key = std::make_pair(package, cluster);
          JsonValue detail = JsonValue::object();
          detail["cluster"] = cluster;
          detail["logical_cpus"] = int_vector_to_json(cluster_cpus[key]);
          detail["physical_cores"] = static_cast<int>(cluster_cores[key].size());
          cluster_details.push_back(std::move(detail));
        }
        row["cluster_details"] = std::move(cluster_details);
        package_rows.push_back(std::move(row));
      }
      summary["packages"] = std::move(package_rows);
      if (!capacity_by_cpu.empty()) {
        summary["cpu_capacity"] = std::move(capacity_by_cpu);
      }
      add_fact(facts, "cpu_mapping", "topology_summary", std::move(summary), "table",
               FactStatus::Ok, "sysfs:/sys/devices/system/cpu/cpu*/topology");
    }
  }

  return facts;
}

}  // namespace hwpersonal
