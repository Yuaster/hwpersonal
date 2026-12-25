#include "hwpersonal/collectors.hpp"

#include "hwpersonal/utils/cache_helpers.hpp"

namespace hwpersonal {

CacheL1Collector::CacheL1Collector() : CollectorBase("cache_l1") {}

FactList CacheL1Collector::run(const CollectionConfig& config) const {
  FactList facts;
  const auto instances = cache_helpers::cache_instances_by_level(1, "Data");
  cache_helpers::append_cache_facts(facts, config, "cache_l1", instances,
                                    "sysfs:/sys/devices/system/cpu/cpu*/cache/index*", false);
  return facts;
}

}  // namespace hwpersonal
