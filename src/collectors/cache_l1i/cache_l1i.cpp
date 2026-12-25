#include "hwpersonal/collectors.hpp"

#include "hwpersonal/utils/cache_helpers.hpp"

namespace hwpersonal {

CacheL1iCollector::CacheL1iCollector() : CollectorBase("cache_l1i") {}

FactList CacheL1iCollector::run(const CollectionConfig& config) const {
  FactList facts;
  const auto instances = cache_helpers::cache_instances_by_level(1, "Instruction");
  cache_helpers::append_cache_facts(facts, config, "cache_l1i", instances,
                                    "sysfs:/sys/devices/system/cpu/cpu*/cache/index*", false);
  return facts;
}

}  // namespace hwpersonal
