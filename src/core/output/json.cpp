#include "hwpersonal/fact.hpp"

#include <utility>

namespace hwpersonal {

JsonValue fact_layer_to_json_facts(const FactLayer& layer, const std::string& observed_at) {
  JsonValue facts = JsonValue::object();
  for (const Fact& fact : layer.facts) {
    const size_t dot = fact.path.find('.');
    const std::string collector = dot == std::string::npos ? fact.path : fact.path.substr(0, dot);
    const std::string metric = dot == std::string::npos ? fact.path : fact.path.substr(dot + 1);

    JsonValue entry;
    entry["value"] = fact.value;
    entry["unit"] = fact.unit;
    entry["status"] = fact_status_name(fact.status);
    entry["scope"] = fact.scope;
    entry["source"] = fact.source;
    entry["observed_at"] = observed_at;
    facts[collector][metric] = std::move(entry);
  }
  return facts;
}

std::string facts_to_json(const FactLayer& layer) {
  const std::string observed_at =
      layer.observed_at.empty() ? utc_timestamp_now() : layer.observed_at;

  nlohmann::json root;
  root["version"] = layer.version;
  root["observed_at"] = observed_at;
  root["facts"] = fact_layer_to_json_facts(layer, observed_at);
  return root.dump(2) + "\n";
}

std::string facts_to_json(const FactList& facts, const std::string& version) {
  FactLayer layer;
  layer.version = version;
  layer.observed_at = utc_timestamp_now();
  layer.facts = facts;
  return facts_to_json(layer);
}

}  // namespace hwpersonal
