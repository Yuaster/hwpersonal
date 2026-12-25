#include "hwpersonal/collectors.hpp"

#include <map>
#include <tuple>

#include "hwpersonal/platform/linux/sysfs.hpp"

namespace hwpersonal {
namespace {

std::map<std::tuple<int, int, int>, int> threads_per_core(
    const std::vector<platform::linux::CpuTopologyEntry>& entries) {
  std::map<std::tuple<int, int, int>, int> counts;
  for (const auto& entry : entries) {
    ++counts[{entry.package, entry.die, entry.core}];
  }
  return counts;
}

}  // namespace

SmtCollector::SmtCollector() : CollectorBase("smt") {}

FactList SmtCollector::run(const CollectionConfig& config) const {
  FactList facts;
  const auto entries = platform::linux::read_cpu_topology();
  const auto counts = threads_per_core(entries);

  if (config.enabled("smt", "smt_active")) {
    bool active = false;
    for (const auto& [key, count] : counts) {
      (void)key;
      if (count > 1) {
        active = true;
        break;
      }
    }
    if (!counts.empty()) {
      add_fact(facts, "smt", "smt_active", active, "bool", FactStatus::Ok,
               "sysfs:/sys/devices/system/cpu/cpu*/topology");
    } else {
      add_fact(facts, "smt", "smt_active", nullptr, "bool", FactStatus::NotAvailable,
               "sysfs:/sys/devices/system/cpu/cpu*/topology");
    }
  }

  if (config.enabled("smt", "threads_per_core")) {
    int max_threads = 0;
    for (const auto& [key, count] : counts) {
      (void)key;
      if (count > max_threads) {
        max_threads = count;
      }
    }
    if (max_threads > 0) {
      add_fact(facts, "smt", "threads_per_core", max_threads, "count", FactStatus::Ok,
               "sysfs:/sys/devices/system/cpu/cpu*/topology");
    } else {
      add_fact(facts, "smt", "threads_per_core", nullptr, "count", FactStatus::NotAvailable,
               "sysfs:/sys/devices/system/cpu/cpu*/topology");
    }
  }

  return facts;
}

}  // namespace hwpersonal
