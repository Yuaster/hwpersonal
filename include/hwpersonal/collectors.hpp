#pragma once

#include <string>
#include <vector>

#include "hwpersonal/config.hpp"
#include "hwpersonal/fact.hpp"

namespace hwpersonal {

FactList collect_cpu_arch(const CollectionConfig& config);
FactList collect_cpu_microarch(const CollectionConfig& config);
FactList collect_cpu_cores(const CollectionConfig& config);
FactList collect_cpu_mapping(const CollectionConfig& config);
FactList collect_smt(const CollectionConfig& config);
FactList collect_core_type(const CollectionConfig& config);
FactList collect_cpu_frequency(const CollectionConfig& config);
FactList collect_numa(const CollectionConfig& config);
FactList collect_cache_l1(const CollectionConfig& config);
FactList collect_cache_l1i(const CollectionConfig& config);
FactList collect_cache_l2(const CollectionConfig& config);
FactList collect_cache_l3(const CollectionConfig& config);
FactList collect_cache_other(const CollectionConfig& config);
FactList collect_isa_x86(const CollectionConfig& config);
FactList collect_isa_arm(const CollectionConfig& config);

struct CollectorEntry {
  std::string name;
  FactList (*run)(const CollectionConfig&);
};

const std::vector<CollectorEntry>& registered_collectors();

}  // namespace hwpersonal
