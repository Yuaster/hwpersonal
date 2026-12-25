#include "hwpersonal/collectors.hpp"

#include "hwpersonal/utils/cache_helpers.hpp"

namespace hwpersonal {

CacheL3Collector::CacheL3Collector() : CollectorBase("cache_l3") {}

FactList CacheL3Collector::run(const CollectionConfig& config) const {
  FactList facts;
  const auto instances = cache_helpers::cache_instances_by_level(3);
  cache_helpers::append_cache_facts(facts, config, "cache_l3", instances,
                                    "sysfs:/sys/devices/system/cpu/cpu*/cache/index*", true);
  return facts;
}

}  // namespace hwpersonal
