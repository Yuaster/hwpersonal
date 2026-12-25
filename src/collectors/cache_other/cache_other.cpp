#include "hwpersonal/collectors.hpp"

#include "hwpersonal/platform/linux/sysfs.hpp"

namespace hwpersonal {

CacheOtherCollector::CacheOtherCollector() : CollectorBase("cache_other") {}

FactList CacheOtherCollector::run(const CollectionConfig& config) const {
  FactList facts;
  if (!config.enabled("cache_other", "line_bytes")) {
    return facts;
  }

  const auto instances = platform::linux::read_cache_instances();
  for (const auto& instance : instances) {
    if (instance.line_bytes > 0) {
      add_fact(facts, "cache_other", "line_bytes", instance.line_bytes, "bytes",
               FactStatus::Ok, "sysfs:/sys/devices/system/cpu/cpu*/cache/index*/coherency_line_size");
      return facts;
    }
  }
  add_fact(facts, "cache_other", "line_bytes", nullptr, "bytes", FactStatus::NotAvailable,
           "sysfs:/sys/devices/system/cpu/cpu*/cache/index*/coherency_line_size");
  return facts;
}

}  // namespace hwpersonal
