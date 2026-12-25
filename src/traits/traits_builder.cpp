#include "hwpersonal/traits.hpp"

#include "hwpersonal/traits_dispatch.hpp"

namespace hwpersonal {

TraitsLayer build_traits_layer(const FactLayer& facts) {
  return TraitsDispatchBus().dispatch(facts).traits;
}

std::string traits_to_json(const TraitsLayer& traits) {
  nlohmann::json root;
  root["version"] = traits.version;
  root["observed_at"] = traits.observed_at;
  root["facts"] = fact_layer_to_json_facts(traits.source_facts, traits.observed_at);
  root["traits"] = traits.data;
  return root.dump(2) + "\n";
}

}  // namespace hwpersonal
