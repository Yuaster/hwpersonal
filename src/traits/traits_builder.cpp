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

  // Preserve the complete fact-layer projection in the feature output.
  nlohmann::json facts = nlohmann::json::object();
  for (const Fact& fact : traits.source_facts.facts) {
    const size_t dot = fact.path.find('.');
    const std::string collector =
        dot == std::string::npos ? fact.path : fact.path.substr(0, dot);
    const std::string metric = dot == std::string::npos ? fact.path : fact.path.substr(dot + 1);
    nlohmann::json entry;
    entry["value"] = fact.value;
    entry["unit"] = fact.unit;
    entry["status"] = fact_status_name(fact.status);
    entry["scope"] = fact.scope;
    entry["source"] = fact.source;
    entry["observed_at"] = traits.observed_at;
    facts[collector][metric] = std::move(entry);
  }
  root["facts"] = std::move(facts);
  root["traits"] = traits.data;
  return root.dump(2) + "\n";
}

}  // namespace hwpersonal
