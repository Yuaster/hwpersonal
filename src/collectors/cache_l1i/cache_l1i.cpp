#include "hwpersonal/collectors.hpp"

#include "hwpersonal/utils/cache_helpers.hpp"

namespace hwpersonal {

FactList collect_cache_l1i(const CollectionConfig& config) {
  FactList facts;
  const auto instances = cache_helpers::cache_instances_by_level(1, "Instruction");
  cache_helpers::append_cache_facts(facts, config, "cache_l1i", instances,
                                    "sysfs:/sys/devices/system/cpu/cpu*/cache/index*", false);
  return facts;
}

}  // namespace hwpersonal
