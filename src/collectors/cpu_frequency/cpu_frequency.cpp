/*
 * Frequency paths and base-frequency fallback adapted from hwloc 2.16.0
 * hwloc_fill_sysfscpukinds_arrays() in hwloc/topology-linux.c
 * (BSD-3-Clause). See docs/licenses/hwloc-COPYING.
 */

#include "hwpersonal/collectors.hpp"

#include "hwpersonal/platform/linux/sysfs.hpp"

namespace hwpersonal {

CpuFrequencyCollector::CpuFrequencyCollector() : CollectorBase("cpu_frequency") {}

FactList CpuFrequencyCollector::run(const CollectionConfig& config) const {
  FactList facts;
  const auto online = platform::linux::online_cpus();

  if (config.enabled("cpu_frequency", "per_cpu_max_frequency_khz")) {
    JsonValue values = JsonValue::object();
    for (int cpu : online) {
      if (const auto value = platform::linux::read_cpu_max_frequency_khz(cpu)) {
        values["cpu" + std::to_string(cpu)] = *value;
      }
    }
    if (!values.empty()) {
      add_fact(facts, "cpu_frequency", "per_cpu_max_frequency_khz", std::move(values), "khz",
               FactStatus::Ok, "sysfs:/sys/devices/system/cpu/cpu*/cpufreq/cpuinfo_max_freq");
    } else {
      add_fact(facts, "cpu_frequency", "per_cpu_max_frequency_khz", nullptr, "khz",
               FactStatus::NotAvailable,
               "sysfs:/sys/devices/system/cpu/cpu*/cpufreq/cpuinfo_max_freq");
    }
  }

  if (config.enabled("cpu_frequency", "base_frequency_mhz")) {
    JsonValue values = JsonValue::object();
    for (int cpu : online) {
      if (const auto value = platform::linux::read_cpu_base_frequency_mhz(cpu)) {
        values["cpu" + std::to_string(cpu)] = *value;
      }
    }
    if (!values.empty()) {
      add_fact(facts, "cpu_frequency", "base_frequency_mhz", std::move(values), "mhz",
               FactStatus::Ok,
               "sysfs:/sys/devices/system/cpu/cpu*/cpufreq/base_frequency,acpi_cppc/nominal_freq");
    } else {
      add_fact(facts, "cpu_frequency", "base_frequency_mhz", nullptr, "mhz",
               FactStatus::NotAvailable,
               "sysfs:/sys/devices/system/cpu/cpu*/cpufreq/base_frequency,acpi_cppc/nominal_freq");
    }
  }

  return facts;
}

}  // namespace hwpersonal
