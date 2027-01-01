#include "hwpersonal/complete_traits_dispatch.hpp"

#include <utility>

#include "hwpersonal/persistence.hpp"
#include "hwpersonal/runtime_dispatch.hpp"
#include "hwpersonal/traits_parts.hpp"

namespace hwpersonal {

CompleteTraitsDispatchBus::CompleteTraitsDispatchBus(
    TraitsDispatchBus static_bus,
    RuntimeTraitsDispatchBus runtime_bus)
    : static_bus_(std::move(static_bus)), runtime_bus_(std::move(runtime_bus)) {}

CompleteTraitsDispatchResult CompleteTraitsDispatchBus::dispatch(
    const FactLayer& static_facts,
    const RuntimeFactSnapshot& runtime_snapshot) const {
  CompleteTraitsDispatchResult result;
  const auto static_result = static_bus_.dispatch(static_facts);
  const auto runtime_result = runtime_bus_.dispatch(runtime_snapshot);

  result.traits.version = static_facts.version.empty() ? "0.1" : static_facts.version;
  result.traits.observed_at =
      !runtime_snapshot.observed_at.empty()
          ? runtime_snapshot.observed_at
          : (static_facts.observed_at.empty() ? utc_timestamp_now()
                                               : static_facts.observed_at);
  result.traits.static_facts = static_result.traits.source_facts;
  result.traits.runtime_snapshot = runtime_snapshot;
  if (result.traits.runtime_snapshot.observed_at.empty()) {
    result.traits.runtime_snapshot.observed_at = runtime_result.traits.observed_at;
  }
  if (result.traits.runtime_snapshot.facts.observed_at.empty()) {
    result.traits.runtime_snapshot.facts.observed_at =
        result.traits.runtime_snapshot.observed_at;
  }
  result.traits.data = JsonValue::object();

  result.scheduled_static_features = static_result.scheduled_features;
  result.scheduled_runtime_features = runtime_result.scheduled_features;
  for (const auto& error : static_result.errors) {
    result.errors.push_back("static traits: " + error);
  }
  for (const auto& error : runtime_result.errors) {
    result.errors.push_back("runtime traits: " + error);
  }

  for (auto it = static_result.traits.data.begin(); it != static_result.traits.data.end();
       ++it) {
    result.traits.data[it.key()] = it.value();
  }
  for (auto it = runtime_result.traits.data.begin();
       it != runtime_result.traits.data.end(); ++it) {
    if (result.traits.data.contains(it.key())) {
      result.errors.push_back("duplicate complete trait key: " + it.key());
      continue;
    }
    result.traits.data[it.key()] = it.value();
  }

  if (result.traits.data.contains("combined_cpu")) {
    result.errors.push_back("duplicate complete trait key: combined_cpu");
  } else {
    traits::append_combined_cpu(static_result.traits.data, runtime_result.traits.data,
                                result.traits.data);
  }

  result.json = complete_traits_to_json(result.traits);
  return result;
}

CompleteTraitsDispatchResult CompleteTraitsDispatchBus::dispatch_from_files(
    const std::string& static_facts_path,
    const std::string& runtime_snapshot_path) const {
  std::string error;
  const auto static_facts = load_fact_layer_file(static_facts_path, &error);
  if (!static_facts) {
    CompleteTraitsDispatchResult result;
    result.traits.version = "0.1";
    result.traits.observed_at = utc_timestamp_now();
    result.errors.push_back(error.empty() ? "failed to load static facts file" : error);
    result.json = complete_traits_to_json(result.traits);
    return result;
  }
  const auto runtime_snapshot = load_runtime_snapshot_file(runtime_snapshot_path, &error);
  if (!runtime_snapshot) {
    CompleteTraitsDispatchResult result;
    result.traits.version = "0.1";
    result.traits.observed_at = utc_timestamp_now();
    result.errors.push_back(error.empty() ? "failed to load runtime snapshot file" : error);
    result.json = complete_traits_to_json(result.traits);
    return result;
  }
  return dispatch(*static_facts, *runtime_snapshot);
}

}  // namespace hwpersonal
