#include "hwpersonal/traits_dispatch.hpp"

#include <utility>

#include "hwpersonal/persistence.hpp"
#include "hwpersonal/utils/traits_helpers.hpp"

namespace hwpersonal {

TraitsDispatchBus::TraitsDispatchBus(std::vector<TraitsFeatureEntry> features)
    : features_(std::move(features)) {}

TraitsDispatchResult TraitsDispatchBus::dispatch(const FactLayer& facts) const {
  TraitsDispatchResult result;
  result.traits.version = facts.version.empty() ? "0.1" : facts.version;
  result.traits.observed_at =
      facts.observed_at.empty() ? utc_timestamp_now() : facts.observed_at;
  result.traits.source_facts = facts;
  result.traits.source_facts.version = result.traits.version;
  result.traits.source_facts.observed_at = result.traits.observed_at;
  result.traits.data = JsonValue::object();

  traits_helpers::run_trait_features(features_, facts, result.traits.data,
                                     result.scheduled_features, result.errors);

  result.json = traits_to_json(result.traits);
  return result;
}

TraitsDispatchResult TraitsDispatchBus::dispatch_from_file(
    const std::string& facts_path) const {
  std::string error;
  const auto facts = load_fact_layer_file(facts_path, &error);
  if (!facts) {
    TraitsDispatchResult result;
    result.traits.version = "0.1";
    result.traits.observed_at = utc_timestamp_now();
    result.errors.push_back(error.empty() ? "failed to load facts file" : error);
    result.json = traits_to_json(result.traits);
    return result;
  }
  return dispatch(*facts);
}

}  // namespace hwpersonal
