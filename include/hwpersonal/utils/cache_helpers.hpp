#pragma once

#include <string>
#include <vector>

#include "hwpersonal/config.hpp"
#include "hwpersonal/fact.hpp"
#include "hwpersonal/platform/linux/sysfs.hpp"

namespace hwpersonal::cache_helpers {

std::vector<platform::linux::CacheInstance> cache_instances_by_level(
    int level, const std::string& type = {});

JsonValue cache_field_values(const std::vector<platform::linux::CacheInstance>& instances,
                             long long platform::linux::CacheInstance::* member);

void append_cache_facts(FactList& facts,
                        const CollectionConfig& config,
                        const std::string& collector,
                        const std::vector<platform::linux::CacheInstance>& instances,
                        const std::string& source,
                        bool include_l3_totals);

}  // namespace hwpersonal::cache_helpers
