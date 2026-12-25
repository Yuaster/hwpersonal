#include "hwpersonal/collectors.hpp"

#include "hwpersonal/utils/cache_helpers.hpp"

namespace hwpersonal {

CacheL2Collector::CacheL2Collector() : CollectorBase("cache_l2") {}

FactList CacheL2Collector::run(const CollectionConfig& config) const {
  FactList facts;
  const auto instances = cache_helpers::cache_instances_by_level(2);
  cache_helpers::append_cache_facts(facts, config, "cache_l2", instances,
                                    "sysfs:/sys/devices/system/cpu/cpu*/cache/index*", false);
  return facts;
}

}  // namespace hwpersonal
