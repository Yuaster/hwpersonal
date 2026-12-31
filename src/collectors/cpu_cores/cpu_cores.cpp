#include "hwpersonal/collectors.hpp"

#include <set>
#include <tuple>

#include "hwpersonal/utils/json_helpers.hpp"
#include "hwpersonal/platform/api.hpp"

namespace hwpersonal {

CpuCoresCollector::CpuCoresCollector() : CollectorBase("cpu_cores") {}

FactList CpuCoresCollector::run(const CollectionConfig& config) const {
  FactList facts;
  const auto entries = platform::read_cpu_topology();
  const auto online = platform::online_cpus();

  if (config.enabled("cpu_cores", "physical_cores")) {
    std::set<std::tuple<int, int, int>> cores;
    for (const auto& entry : entries) {
      cores.insert({entry.package, entry.die, entry.core});
    }
    if (!cores.empty()) {
      add_fact(facts, "cpu_cores", "physical_cores", static_cast<int>(cores.size()), "count",
               FactStatus::Ok, "sysfs:/sys/devices/system/cpu/cpu*/topology");
    } else {
      add_fact(facts, "cpu_cores", "physical_cores", nullptr, "count", FactStatus::NotAvailable,
               "sysfs:/sys/devices/system/cpu/cpu*/topology");
    }
  }

  if (config.enabled("cpu_cores", "logical_cpus")) {
    if (!online.empty()) {
      add_fact(facts, "cpu_cores", "logical_cpus", static_cast<int>(online.size()), "count",
               FactStatus::Ok, "sysfs:/sys/devices/system/cpu/online");
    } else {
      const int count = platform::logical_processor_count();
      if (count > 0) {
        add_fact(facts, "cpu_cores", "logical_cpus", count, "count",
                 FactStatus::Ok, "platform:logical_processor_count");
      } else {
        add_fact(facts, "cpu_cores", "logical_cpus", nullptr, "count", FactStatus::NotAvailable,
                 "platform:logical_processor_count");
      }
    }
  }

  if (config.enabled("cpu_cores", "online_cpu_list")) {
    if (!online.empty()) {
      add_fact(facts, "cpu_cores", "online_cpu_list", int_vector_to_json(online), "list",
               FactStatus::Ok, "platform:online_cpus");
    } else {
      add_fact(facts, "cpu_cores", "online_cpu_list", nullptr, "list",
               FactStatus::NotAvailable, "platform:online_cpus");
    }
  }
  return facts;
}

}  // namespace hwpersonal
