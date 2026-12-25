#include "hwpersonal/collectors.hpp"

namespace hwpersonal {

const std::vector<CollectorEntry>& registered_collectors() {
  static const std::vector<CollectorEntry> collectors = {
      {"cpu_arch", collect_cpu_arch},
      {"cpu_microarch", collect_cpu_microarch},
      {"cpu_cores", collect_cpu_cores},
      {"cpu_mapping", collect_cpu_mapping},
      {"smt", collect_smt},
      {"core_type", collect_core_type},
      {"cpu_frequency", collect_cpu_frequency},
      {"numa", collect_numa},
      {"cache_l1", collect_cache_l1},
      {"cache_l1i", collect_cache_l1i},
      {"cache_l2", collect_cache_l2},
      {"cache_l3", collect_cache_l3},
      {"cache_other", collect_cache_other},
      {"isa_x86", collect_isa_x86},
      {"isa_arm", collect_isa_arm},
  };
  return collectors;
}

}  // namespace hwpersonal
