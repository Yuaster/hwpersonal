#include "hwpersonal/traits.hpp"

#include "hwpersonal/traits_parts.hpp"

namespace hwpersonal {

TraitsLayer build_traits_layer(const FactLayer& facts) {
  TraitsLayer traits;
  traits.version = facts.version;
  traits.observed_at = facts.observed_at;
  traits.data = JsonValue::object();

  traits::append_cpu_arch(facts, traits.data);
  traits::append_cpu_microarch(facts, traits.data);
  traits::append_cpu_cores(facts, traits.data);
  traits::append_cpu_mapping(facts, traits.data);
  traits::append_smt(facts, traits.data);
  traits::append_core_type(facts, traits.data);
  traits::append_cpu_frequency(facts, traits.data);
  traits::append_numa(facts, traits.data);
  traits::append_cache_l1(facts, traits.data);
  traits::append_cache_l2(facts, traits.data);
  traits::append_cache_l3(facts, traits.data);
  traits::append_cache_other(facts, traits.data);
  traits::append_isa_x86(facts, traits.data);
  traits::append_isa_arm(facts, traits.data);
  return traits;
}

std::string traits_to_json(const TraitsLayer& traits) {
  nlohmann::json root;
  root["version"] = traits.version;
  root["observed_at"] = traits.observed_at;
  root["traits"] = traits.data;
  return root.dump(2) + "\n";
}

}  // namespace hwpersonal
