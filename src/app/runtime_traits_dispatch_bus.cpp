#include "hwpersonal/runtime_traits_dispatch.hpp"

#include <utility>

#include "hwpersonal/runtime_dispatch.hpp"
#include "hwpersonal/utils/traits_helpers.hpp"

namespace hwpersonal {

RuntimeTraitsDispatchBus::RuntimeTraitsDispatchBus(
    std::vector<RuntimeTraitsFeatureEntry> features)
    : features_(std::move(features)) {}

RuntimeTraitsDispatchResult RuntimeTraitsDispatchBus::dispatch(
    const RuntimeFactSnapshot& snapshot) const {
  return dispatch(snapshot.facts, snapshot.mode, snapshot.sample_window_ms,
                  snapshot.observed_at);
}

RuntimeTraitsDispatchResult RuntimeTraitsDispatchBus::dispatch_from_file(
    const std::string& runtime_snapshot_path) const {
  std::string error;
  const auto snapshot = load_runtime_snapshot_file(runtime_snapshot_path, &error);
  if (!snapshot) {
    RuntimeTraitsDispatchResult result;
    result.traits.version = "0.1";
    result.traits.observed_at = utc_timestamp_now();
    result.errors.push_back(error.empty() ? "failed to load runtime snapshot file"
                                          : error);
    result.json = runtime_traits_to_json(result.traits);
    return result;
  }
  return dispatch(*snapshot);
}

RuntimeTraitsDispatchResult RuntimeTraitsDispatchBus::dispatch(
    const FactLayer& runtime_facts,
    const std::string& mode,
    long long sample_window_ms,
    const std::string& observed_at) const {
  RuntimeTraitsDispatchResult result;
  result.traits.version = runtime_facts.version.empty() ? "0.1" : runtime_facts.version;
  result.traits.observed_at =
      !observed_at.empty()
          ? observed_at
          : (runtime_facts.observed_at.empty() ? utc_timestamp_now()
                                               : runtime_facts.observed_at);
  result.traits.mode = mode.empty() ? "request" : mode;
  result.traits.sample_window_ms = sample_window_ms;
  result.traits.source_facts = runtime_facts;
  result.traits.source_facts.version = result.traits.version;
  result.traits.source_facts.observed_at = result.traits.observed_at;
  result.traits.data = JsonValue::object();

  traits_helpers::run_trait_features(features_, runtime_facts, result.traits.data,
                                     result.scheduled_features, result.errors);

  result.json = runtime_traits_to_json(result.traits);
  return result;
}

}  // namespace hwpersonal
