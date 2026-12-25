#include "hwpersonal/collectors.hpp"

#include <set>
#include <tuple>
#include <unistd.h>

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

FactList collect_cpu_cores(const CollectionConfig& config) {
  FactList facts;
  const auto entries = platform::linux::read_cpu_topology();
  const auto online = platform::linux::online_cpus();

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
      const long count = sysconf(_SC_NPROCESSORS_ONLN);
      if (count > 0) {
        add_fact(facts, "cpu_cores", "logical_cpus", static_cast<int>(count), "count",
                 FactStatus::Ok, "sysconf(_SC_NPROCESSORS_ONLN)");
      } else {
        add_fact(facts, "cpu_cores", "logical_cpus", nullptr, "count", FactStatus::NotAvailable,
                 "sysconf(_SC_NPROCESSORS_ONLN)");
      }
    }
  }

  const auto add_cpu_list = [&](const std::string& metric, const std::string& path) {
    if (!config.enabled("cpu_cores", metric)) {
      return;
    }
    const auto text = platform::linux::read_text_file(path);
    if (!text) {
      add_fact(facts, "cpu_cores", metric, nullptr, "list", FactStatus::NotAvailable,
               "sysfs:" + path);
      return;
    }
    const auto cpus = platform::linux::parse_cpu_list(*text);
    add_fact(facts, "cpu_cores", metric, ints(cpus), "list", FactStatus::Ok,
             "sysfs:" + path);
  };

  add_cpu_list("online_cpu_list", "/sys/devices/system/cpu/online");
  add_cpu_list("possible_cpu_list", "/sys/devices/system/cpu/possible");
  add_cpu_list("present_cpu_list", "/sys/devices/system/cpu/present");
  add_cpu_list("offline_cpu_list", "/sys/devices/system/cpu/offline");
  return facts;
}

}  // namespace hwpersonal
