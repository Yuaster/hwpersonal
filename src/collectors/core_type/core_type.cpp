/*
 * CPU core-type classification adapted from hwloc 2.16.0
 * look_sysfscpukinds_by_pmu_sets() and hwloc_fill_sysfscpukinds_arrays()
 * in hwloc/topology-linux.c (BSD-3-Clause).
 * See docs/licenses/hwloc-COPYING.
 */

#include "hwpersonal/collectors.hpp"

#include "hwpersonal/utils/json_helpers.hpp"
#include "hwpersonal/platform/api.hpp"

namespace hwpersonal {

CoreTypeCollector::CoreTypeCollector() : CollectorBase("core_type") {}

FactList CoreTypeCollector::run(const CollectionConfig& config) const {
  FactList facts;
  const auto online = platform::online_cpus();
  const auto sets = platform::read_core_type_cpu_sets();
  const bool hybrid = sets.hybrid;
  const std::string hybrid_source =
      sets.source.empty() ? "sysfs:/sys/devices/cpu_core/cpus" : sets.source;

  if (config.enabled("core_type", "core_types")) {
    if (!online.empty()) {
      add_fact(facts, "core_type", "core_types", hybrid ? "hybrid" : "homogeneous", "enum",
               FactStatus::Ok, hybrid ? hybrid_source
                                      : "sysfs:/sys/devices/system/cpu/cpu*/topology");
    } else {
      add_fact(facts, "core_type", "core_types", nullptr, "enum", FactStatus::NotAvailable,
               "sysfs:/sys/devices/system/cpu");
    }
  }

  if (config.enabled("core_type", "core_type_cpu_lists")) {
    JsonValue lists = JsonValue::object();
    if (hybrid) {
      lists["performance"] = int_vector_to_json(sets.performance);
      lists["efficiency"] = int_vector_to_json(sets.efficiency);
    } else if (!online.empty()) {
      lists["homogeneous"] = int_vector_to_json(online);
    }
    if (!lists.empty()) {
      add_fact(facts, "core_type", "core_type_cpu_lists", std::move(lists), "table",
               FactStatus::Ok, hybrid ? hybrid_source
                                      : "sysfs:/sys/devices/system/cpu/online");
    } else {
      add_fact(facts, "core_type", "core_type_cpu_lists", nullptr, "table",
               FactStatus::NotAvailable, "sysfs:/sys/devices/system/cpu");
    }
  }

  return facts;
}

}  // namespace hwpersonal
