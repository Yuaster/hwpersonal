/*
 * CPU core-type classification adapted from hwloc 2.16.0
 * look_sysfscpukinds_by_pmu_sets() and hwloc_fill_sysfscpukinds_arrays()
 * in hwloc/topology-linux.c (BSD-3-Clause).
 * See docs/licenses/hwloc-COPYING.
 */

#include "hwpersonal/collectors.hpp"

#include "hwpersonal/platform/linux/sysfs.hpp"

namespace hwpersonal {
namespace {

JsonValue ints(const std::vector<int>& values) {
  JsonValue out = JsonValue::array();
  for (int value : values) {
    out.push_back(value);
  }
  return out;
}

}  // namespace

FactList collect_core_type(const CollectionConfig& config) {
  FactList facts;
  const auto online = platform::linux::online_cpus();
  const auto sets = platform::linux::read_core_type_cpu_sets();
  const bool hybrid = sets.hybrid;

  if (config.enabled("core_type", "core_types")) {
    if (!online.empty()) {
      add_fact(facts, "core_type", "core_types", hybrid ? "hybrid" : "homogeneous", "enum",
               FactStatus::Ok, hybrid ? "sysfs:/sys/devices/cpu_core/cpus"
                                      : "sysfs:/sys/devices/system/cpu/cpu*/topology");
    } else {
      add_fact(facts, "core_type", "core_types", nullptr, "enum", FactStatus::NotAvailable,
               "sysfs:/sys/devices/system/cpu");
    }
  }

  if (config.enabled("core_type", "core_type_cpu_lists")) {
    JsonValue lists = JsonValue::object();
    if (hybrid) {
      lists["performance"] = ints(sets.performance);
      lists["efficiency"] = ints(sets.efficiency);
    } else if (!online.empty()) {
      lists["homogeneous"] = ints(online);
    }
    if (!lists.empty()) {
      add_fact(facts, "core_type", "core_type_cpu_lists", std::move(lists), "table",
               FactStatus::Ok, hybrid ? "sysfs:/sys/devices/cpu_core/cpus"
                                      : "sysfs:/sys/devices/system/cpu/online");
    } else {
      add_fact(facts, "core_type", "core_type_cpu_lists", nullptr, "table",
               FactStatus::NotAvailable, "sysfs:/sys/devices/system/cpu");
    }
  }

  return facts;
}

}  // namespace hwpersonal
