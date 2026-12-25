#include "hwpersonal/collectors.hpp"

#include "hwpersonal/utils/cache_helpers.hpp"

namespace hwpersonal {

FactList collect_cache_l3(const CollectionConfig& config) {
  FactList facts;
  const auto instances = cache_helpers::cache_instances_by_level(3);
  cache_helpers::append_cache_facts(facts, config, "cache_l3", instances,
                                    "sysfs:/sys/devices/system/cpu/cpu*/cache/index*", true);
  return facts;
}

}  // namespace hwpersonal
