/*
 * Runtime memory capacity facts. /proc/meminfo field set follows
 * prometheus/node_exporter collector/meminfo_linux.go (Apache-2.0; see
 * docs/licenses/node-exporter-LICENSE). Cgroup v2 memory file layout and
 * field names follow Linux cgroup v2 and are aligned with google/cadvisor and
 * influxdata/telegraf references.
 */

#include "hwpersonal/runtime_collectors.hpp"

#include <cctype>
#include <map>
#include <string>
#include <utility>

#include "hwpersonal/platform/linux/memory.hpp"

namespace hwpersonal {
namespace {

std::string normalize_key(const std::string& input) {
  std::string out;
  out.reserve(input.size() + 8);
  for (size_t i = 0; i < input.size(); ++i) {
    const unsigned char c = static_cast<unsigned char>(input[i]);
    if (c == ':') continue;
    if (c == '(' || c == ' ' || c == '-') {
      if (!out.empty() && out.back() != '_') out.push_back('_');
      continue;
    }
    if (c == ')') continue;
    if (std::isupper(c)) {
      const bool prev_lower = i > 0 &&
                              (std::islower(static_cast<unsigned char>(input[i - 1])) ||
                               std::isdigit(static_cast<unsigned char>(input[i - 1])));
      if (!out.empty() && out.back() != '_' && prev_lower) out.push_back('_');
      out.push_back(static_cast<char>(std::tolower(c)));
    } else {
      out.push_back(static_cast<char>(c));
    }
  }
  return out;
}

}  // namespace

MemoryCapacityRuntimeCollector::MemoryCapacityRuntimeCollector()
    : RuntimeCollectorBase("memory_capacity_runtime") {}

FactList MemoryCapacityRuntimeCollector::run(
    const CollectionConfig& config,
    const RuntimeCollectionContext& context) const {
  FactList facts;
  const std::string collector = "memory_capacity_runtime";
  if (config.enabled(collector, "sample_window_ms")) {
    add_fact(facts, collector, "sample_window_ms", context.sample_window_ms, "ms",
             FactStatus::Ok, "runtime");
  }

  if (config.enabled(collector, "meminfo")) {
    static const char* const kSelectedKeys[] = {
        "MemTotal",       "MemFree",       "MemAvailable",   "Buffers",
        "Cached",         "SwapCached",    "Active",         "Inactive",
        "Active(anon)",   "Inactive(anon)", "Active(file)",  "Inactive(file)",
        "Unevictable",    "Mlocked",       "SwapTotal",      "SwapFree",
        "Dirty",          "Writeback",     "AnonPages",      "Mapped",
        "Shmem",          "Slab",          "SReclaimable",   "SUnreclaim",
        "KernelStack",    "PageTables",    "CommitLimit",    "Committed_AS",
        "AnonHugePages",  "ShmemHugePages", "ShmemPmdMapped", "FilePmdMapped",
        "Zswap",          "Zswapped",      "PerCpu",
    };
    const auto values = platform::linux::read_proc_meminfo();
    JsonValue table = JsonValue::object();
    for (const auto& [key, value] : values) {
      bool selected = false;
      for (const char* candidate : kSelectedKeys) {
        if (key == candidate) {
          selected = true;
          break;
        }
      }
      if (!selected) continue;
      std::string name = normalize_key(key);
      if (!name.empty() && name.back() != '_') name.push_back('_');
      name += "bytes";
      table[name] = value * 1024LL;
    }
    if (!table.empty()) {
      add_fact(facts, collector, "meminfo", std::move(table), "table", FactStatus::Ok,
               "procfs:/proc/meminfo");
    } else {
      add_fact(facts, collector, "meminfo", nullptr, "table",
               FactStatus::NotAvailable, "procfs:/proc/meminfo");
    }
  }

  if (config.enabled(collector, "cgroup_memory")) {
    if (const auto info = platform::linux::read_cgroup_memory()) {
      JsonValue row = JsonValue::object();
      if (info->max_raw) row["max_raw"] = *info->max_raw;
      if (info->max_unlimited) row["max_unlimited"] = true;
      row["max_bytes"] = info->max_bytes ? JsonValue(*info->max_bytes) : JsonValue(nullptr);
      if (info->high_bytes) row["high_bytes"] = *info->high_bytes;
      if (info->low_bytes) row["low_bytes"] = *info->low_bytes;
      if (info->min_bytes) row["min_bytes"] = *info->min_bytes;
      if (info->current_bytes) row["current_bytes"] = *info->current_bytes;
      if (info->swap_high_bytes) row["swap_high_bytes"] = *info->swap_high_bytes;
      if (info->swap_max_raw) row["swap_max_raw"] = *info->swap_max_raw;
      if (info->swap_max_unlimited) row["swap_max_unlimited"] = true;
      row["swap_max_bytes"] =
          info->swap_max_bytes ? JsonValue(*info->swap_max_bytes) : JsonValue(nullptr);
      if (info->swap_current_bytes) row["swap_current_bytes"] = *info->swap_current_bytes;
      add_fact(facts, collector, "cgroup_memory", std::move(row), "table",
               FactStatus::Ok, "cgroup:/sys/fs/cgroup/memory.*");
    } else {
      add_fact(facts, collector, "cgroup_memory", nullptr, "table",
               FactStatus::NotAvailable, "cgroup:/sys/fs/cgroup/memory.*");
    }
  }

  if (config.enabled(collector, "cgroup_memory_stat")) {
    static const char* const kSelectedStatKeys[] = {
        "anon", "file", "kernel", "slab", "slab_reclaimable", "slab_unreclaimable",
        "sock", "shmem", "file_mapped", "file_dirty", "file_writeback",
        "inactive_anon", "active_anon", "inactive_file", "active_file",
        "unevictable", "anon_thp", "file_thp", "shmem_thp", "kernel_stack",
        "pagetables", "sec_pagetables", "hugetlb", "swapcached",
        "workingset_refault_anon", "workingset_refault_file", "pgfault",
        "pgmajfault", "pgscan", "pgscan_kswapd", "pgscan_direct",
        "pgsteal", "pgsteal_kswapd", "pgsteal_direct", "pgactivate",
        "pgdeactivate", "pgrefill", "pswpin", "pswpout",
    };
    const auto stat = platform::linux::read_cgroup_memory_stat();
    JsonValue table = JsonValue::object();
    for (const auto& [key, value] : stat) {
      bool selected = false;
      for (const char* candidate : kSelectedStatKeys) {
        if (key == candidate) {
          selected = true;
          break;
        }
      }
      if (selected) table[key] = value;
    }
    if (!table.empty()) {
      add_fact(facts, collector, "cgroup_memory_stat", std::move(table), "table",
               FactStatus::Ok, "cgroup:/sys/fs/cgroup/memory.stat");
    } else {
      add_fact(facts, collector, "cgroup_memory_stat", nullptr, "table",
               FactStatus::NotAvailable, "cgroup:/sys/fs/cgroup/memory.stat");
    }
  }

  if (config.enabled(collector, "cgroup_memory_numa_stat")) {
    static const char* const kSelectedNumaStatKeys[] = {
        "anon", "file", "kernel_stack", "pagetables", "shmem", "slab_reclaimable",
        "slab_unreclaimable", "anon_thp", "file_thp", "shmem_thp", "unevictable",
        "hugetlb", "swapcached", "workingset_refault_anon",
        "workingset_refault_file",
    };
    const auto numa_stat = platform::linux::read_cgroup_memory_numa_stat();
    JsonValue table = JsonValue::object();
    for (const auto& [key, nodes] : numa_stat) {
      bool selected = false;
      for (const char* candidate : kSelectedNumaStatKeys) {
        if (key == candidate) {
          selected = true;
          break;
        }
      }
      if (!selected) continue;
      JsonValue node_row = JsonValue::object();
      for (const auto& [node, value] : nodes) node_row[node] = value;
      table[key] = std::move(node_row);
    }
    if (!table.empty()) {
      add_fact(facts, collector, "cgroup_memory_numa_stat", std::move(table), "table",
               FactStatus::Ok, "cgroup:/sys/fs/cgroup/memory.numa_stat");
    } else {
      add_fact(facts, collector, "cgroup_memory_numa_stat", nullptr, "table",
               FactStatus::NotAvailable, "cgroup:/sys/fs/cgroup/memory.numa_stat");
    }
  }

  if (config.enabled(collector, "oom_policy")) {
    if (const auto policy = platform::linux::read_memory_oom_policy()) {
      JsonValue row = JsonValue::object();
      if (policy->cgroup_oom_group_raw) row["cgroup_oom_group_raw"] = *policy->cgroup_oom_group_raw;
      if (policy->cgroup_oom_group) row["cgroup_oom_group"] = *policy->cgroup_oom_group;
      if (policy->overcommit_memory) row["overcommit_memory"] = *policy->overcommit_memory;
      if (policy->panic_on_oom) row["panic_on_oom"] = *policy->panic_on_oom;
      if (policy->oom_kill_allocating_task) {
        row["oom_kill_allocating_task"] = *policy->oom_kill_allocating_task;
      }
      add_fact(facts, collector, "oom_policy", std::move(row), "table", FactStatus::Ok,
               "cgroup:/sys/fs/cgroup/memory.oom.group,procfs:/proc/sys/vm/*oom*");
    } else {
      add_fact(facts, collector, "oom_policy", nullptr, "table",
               FactStatus::NotAvailable,
               "cgroup:/sys/fs/cgroup/memory.oom.group,procfs:/proc/sys/vm/*oom*");
    }
  }

  if (config.enabled(collector, "cgroup_memory_events")) {
    const auto events = platform::linux::read_cgroup_memory_events();
    if (!events.empty()) {
      JsonValue table = JsonValue::object();
      for (const auto& [key, value] : events) table[key] = value;
      add_fact(facts, collector, "cgroup_memory_events", std::move(table), "table",
               FactStatus::Ok, "cgroup:/sys/fs/cgroup/memory.events");
    } else {
      add_fact(facts, collector, "cgroup_memory_events", nullptr, "table",
               FactStatus::NotAvailable, "cgroup:/sys/fs/cgroup/memory.events");
    }
  }
  if (config.enabled(collector, "cgroup_memory_events_local")) {
    const auto events = platform::linux::read_cgroup_memory_events_local();
    if (!events.empty()) {
      JsonValue table = JsonValue::object();
      for (const auto& [key, value] : events) table[key] = value;
      add_fact(facts, collector, "cgroup_memory_events_local", std::move(table), "table",
               FactStatus::Ok, "cgroup:/sys/fs/cgroup/memory.events.local");
    } else {
      add_fact(facts, collector, "cgroup_memory_events_local", nullptr, "table",
               FactStatus::NotAvailable, "cgroup:/sys/fs/cgroup/memory.events.local");
    }
  }
  return facts;
}

}  // namespace hwpersonal
