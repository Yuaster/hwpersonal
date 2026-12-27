#include "hwpersonal/complete_traits_dispatch.hpp"

#include <utility>

#include "hwpersonal/persistence.hpp"
#include "hwpersonal/traits_parts.hpp"
#include "hwpersonal/utils/file_io.hpp"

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

std::string complete_traits_to_json(const CompleteTraitsLayer& traits) {
  const std::string observed_at =
      traits.observed_at.empty() ? utc_timestamp_now() : traits.observed_at;
  const std::string static_observed_at =
      traits.static_facts.observed_at.empty() ? observed_at : traits.static_facts.observed_at;
  const std::string runtime_observed_at =
      traits.runtime_snapshot.observed_at.empty() ? observed_at
                                                  : traits.runtime_snapshot.observed_at;

  JsonValue runtime = JsonValue::object();
  runtime["version"] = traits.runtime_snapshot.version.empty()
                           ? "0.1"
                           : traits.runtime_snapshot.version;
  runtime["mode"] = traits.runtime_snapshot.mode;
  runtime["sample_window_ms"] = traits.runtime_snapshot.sample_window_ms;
  runtime["observed_at"] = runtime_observed_at;
  runtime["facts"] =
      fact_layer_to_json_facts(traits.runtime_snapshot.facts, runtime_observed_at);

  JsonValue root = JsonValue::object();
  root["version"] = traits.version;
  root["observed_at"] = observed_at;
  root["facts"] = fact_layer_to_json_facts(traits.static_facts, static_observed_at);
  root["runtime"] = std::move(runtime);
  root["traits"] = traits.data;
  return root.dump(2) + "\n";
}

bool save_complete_traits_layer_file(const CompleteTraitsLayer& traits,
                                     const std::string& path,
                                     std::string* error) {
  return utils::write_text_file(path, complete_traits_to_json(traits),
                                "complete traits file", error);
}

std::optional<CompleteTraitsLayer> load_complete_traits_layer_file(
    const std::string& path, std::string* error) {
  const auto root = utils::read_json_file(path, "complete traits file", error);
  if (!root) {
    return std::nullopt;
  }
  if (!root->is_object()) {
    if (error != nullptr) *error = "complete traits root must be an object: " + path;
    return std::nullopt;
  }
  const auto version_it = root->find("version");
  const auto observed_it = root->find("observed_at");
  const auto facts_it = root->find("facts");
  const auto runtime_it = root->find("runtime");
  const auto traits_it = root->find("traits");
  if (version_it == root->end() || !version_it->is_string() ||
      observed_it == root->end() || !observed_it->is_string() ||
      facts_it == root->end() || !facts_it->is_object() ||
      runtime_it == root->end() || !runtime_it->is_object() ||
      traits_it == root->end() || !traits_it->is_object()) {
    if (error != nullptr) {
      *error = "complete traits file requires string version/observed_at and object "
               "facts/runtime/traits: " + path;
    }
    return std::nullopt;
  }
  auto static_facts =
      parse_facts_object(*facts_it, version_it->get<std::string>(),
                         observed_it->get<std::string>(), error);
  if (!static_facts) {
    return std::nullopt;
  }

  const auto runtime_version = runtime_it->find("version");
  const auto runtime_mode = runtime_it->find("mode");
  const auto runtime_window = runtime_it->find("sample_window_ms");
  const auto runtime_observed = runtime_it->find("observed_at");
  const auto runtime_facts_it = runtime_it->find("facts");
  if (runtime_version == runtime_it->end() || !runtime_version->is_string() ||
      runtime_mode == runtime_it->end() || !runtime_mode->is_string() ||
      runtime_window == runtime_it->end() || !runtime_window->is_number_integer() ||
      runtime_window->get<long long>() < 0 ||
      runtime_observed == runtime_it->end() || !runtime_observed->is_string() ||
      runtime_facts_it == runtime_it->end() || !runtime_facts_it->is_object()) {
    if (error != nullptr) {
      *error = "complete traits runtime requires version/mode/observed_at strings, "
               "non-negative sample_window_ms and object facts: " + path;
    }
    return std::nullopt;
  }
  auto runtime_facts =
      parse_facts_object(*runtime_facts_it, runtime_version->get<std::string>(),
                         runtime_observed->get<std::string>(), error);
  if (!runtime_facts) {
    return std::nullopt;
  }

  CompleteTraitsLayer layer;
  layer.version = version_it->get<std::string>();
  layer.observed_at = observed_it->get<std::string>();
  layer.static_facts = std::move(*static_facts);
  layer.runtime_snapshot.version = runtime_version->get<std::string>();
  layer.runtime_snapshot.mode = runtime_mode->get<std::string>();
  layer.runtime_snapshot.sample_window_ms = runtime_window->get<long long>();
  layer.runtime_snapshot.observed_at = runtime_observed->get<std::string>();
  layer.runtime_snapshot.facts = std::move(*runtime_facts);
  layer.runtime_snapshot.json = runtime_snapshot_to_json(layer.runtime_snapshot);
  layer.data = *traits_it;
  return layer;
}

}  // namespace hwpersonal
