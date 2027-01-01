/*
 * Runtime memory PSI facts. /proc/pressure/memory parsing follows
 * prometheus/node_exporter collector/pressure_linux.go (Apache-2.0); cgroup
 * memory.pressure uses the same PSI format.
 */

#include "hwpersonal/runtime_collectors.hpp"

#include <string>
#include <utility>
#include "hwpersonal/platform/api.hpp"
#include "hwpersonal/platform/linux_capabilities.hpp"


namespace hwpersonal {
namespace {

JsonValue stats_json(const platform::MemoryPressureStats& stats) {
  JsonValue row = JsonValue::object();
  row["present"] = stats.present;
  if (!stats.present) return row;
  row["avg10"] = stats.avg10;
  row["avg60"] = stats.avg60;
  row["avg300"] = stats.avg300;
  row["total_us"] = stats.total_us;
  return row;
}

JsonValue pressure_json(const platform::MemoryPressureSample& sample) {
  JsonValue value = JsonValue::object();
  value["some"] = stats_json(sample.some);
  value["full"] = stats_json(sample.full);
  return value;
}

}  // namespace

MemoryPressureRuntimeCollector::MemoryPressureRuntimeCollector()
    : RuntimeCollectorBase("memory_pressure_runtime") {}

FactList MemoryPressureRuntimeCollector::run(
    const CollectionConfig& config,
    const RuntimeCollectionContext& context) const {
  FactList facts;
  const std::string collector = "memory_pressure_runtime";
  if (config.enabled(collector, "sample_window_ms")) {
    add_fact(facts, collector, "sample_window_ms", context.sample_window_ms, "ms",
             FactStatus::Ok, "runtime");
  }
  if (config.enabled(collector, "memory_pressure")) {
    if (const auto sample = platform::read_memory_pressure()) {
      add_fact(facts, collector, "memory_pressure", pressure_json(*sample), "table",
               FactStatus::Ok, "procfs:/proc/pressure/memory");
    } else {
      add_fact(facts, collector, "memory_pressure", nullptr, "table",
               FactStatus::NotAvailable, "procfs:/proc/pressure/memory");
    }
  }
  if (config.enabled(collector, "cgroup_memory_pressure")) {
    if (const auto sample = platform::read_cgroup_memory_pressure()) {
      add_fact(facts, collector, "cgroup_memory_pressure", pressure_json(*sample),
               "table", FactStatus::Ok, "cgroup:/sys/fs/cgroup/memory.pressure");
    } else {
      add_fact(facts, collector, "cgroup_memory_pressure", nullptr, "table",
               FactStatus::NotAvailable, "cgroup:/sys/fs/cgroup/memory.pressure");
    }
  }
  return facts;
}

}  // namespace hwpersonal
