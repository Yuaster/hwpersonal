#include "hwpersonal/runtime_traits_dispatch.hpp"

#include <utility>

#include "hwpersonal/persistence.hpp"
#include "hwpersonal/runtime_dispatch.hpp"
#include "hwpersonal/traits_parts.hpp"
#include "hwpersonal/utils/file_io.hpp"
#include "hwpersonal/utils/traits_helpers.hpp"

namespace hwpersonal {

const std::vector<RuntimeTraitsFeatureEntry>& registered_runtime_traits_features() {
  static const std::vector<RuntimeTraitsFeatureEntry> features = {
      {"cpu_virtualization_runtime", traits::append_cpu_virtualization_runtime},
      {"cpu_quota_runtime", traits::append_cpu_quota_runtime},
      {"cpu_isolation_runtime", traits::append_cpu_isolation_runtime},
      {"cpu_frequency_runtime", traits::append_cpu_frequency_runtime},
      {"cpu_utilization_runtime", traits::append_cpu_utilization_runtime},
      {"cpu_schedstat_runtime", traits::append_cpu_schedstat_runtime},
      {"cpu_stat_runtime", traits::append_cpu_stat_runtime},
      {"cpu_interrupts_runtime", traits::append_cpu_interrupts_runtime},
      {"cpu_softirqs_runtime", traits::append_cpu_softirqs_runtime},
      {"cpu_softnet_runtime", traits::append_cpu_softnet_runtime},
      {"cpu_thermal_runtime", traits::append_cpu_thermal_runtime},
      {"cpu_rapl_runtime", traits::append_cpu_rapl_runtime},
      {"cpu_resctrl_runtime", traits::append_cpu_resctrl_runtime},
      {"cpu_vulnerabilities_runtime", traits::append_cpu_vulnerabilities_runtime},
      {"cpu_info_runtime", traits::append_cpu_info_runtime},
      {"cpu_capability_runtime", traits::append_cpu_capability_runtime},
      {"cpu_performance_runtime", traits::append_cpu_performance_runtime},
      {"numa_runtime", traits::append_numa_runtime},
  };
  return features;
}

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

std::string runtime_traits_to_json(const RuntimeTraitsLayer& traits) {
  const std::string observed_at =
      traits.observed_at.empty() ? utc_timestamp_now() : traits.observed_at;
  JsonValue root = JsonValue::object();
  root["version"] = traits.version;
  root["mode"] = traits.mode;
  root["sample_window_ms"] = traits.sample_window_ms;
  root["observed_at"] = observed_at;
  root["facts"] = fact_layer_to_json_facts(traits.source_facts, observed_at);
  root["traits"] = traits.data;
  return root.dump(2) + "\n";
}

bool save_runtime_traits_layer_file(const RuntimeTraitsLayer& traits,
                                    const std::string& path,
                                    std::string* error) {
  return utils::write_text_file(path, runtime_traits_to_json(traits),
                                "runtime traits file", error);
}

std::optional<RuntimeTraitsLayer> load_runtime_traits_layer_file(
    const std::string& path, std::string* error) {
  const auto root = utils::read_json_file(path, "runtime traits file", error);
  if (!root) {
    return std::nullopt;
  }
  if (!root->is_object()) {
    if (error != nullptr) *error = "runtime traits root must be an object: " + path;
    return std::nullopt;
  }
  const auto version_it = root->find("version");
  const auto mode_it = root->find("mode");
  const auto window_it = root->find("sample_window_ms");
  const auto observed_it = root->find("observed_at");
  const auto facts_it = root->find("facts");
  const auto traits_it = root->find("traits");
  if (version_it == root->end() || !version_it->is_string() ||
      mode_it == root->end() || !mode_it->is_string() ||
      window_it == root->end() || !window_it->is_number_integer() ||
      window_it->get<long long>() < 0 ||
      observed_it == root->end() || !observed_it->is_string() ||
      facts_it == root->end() || !facts_it->is_object() ||
      traits_it == root->end() || !traits_it->is_object()) {
    if (error != nullptr) {
      *error = "runtime traits file requires version/mode/observed_at strings, "
               "non-negative sample_window_ms and object facts/traits: " + path;
    }
    return std::nullopt;
  }
  auto facts = parse_facts_object(*facts_it, version_it->get<std::string>(),
                                  observed_it->get<std::string>(), error);
  if (!facts) {
    return std::nullopt;
  }
  RuntimeTraitsLayer layer;
  layer.version = version_it->get<std::string>();
  layer.mode = mode_it->get<std::string>();
  layer.sample_window_ms = window_it->get<long long>();
  layer.observed_at = observed_it->get<std::string>();
  layer.source_facts = std::move(*facts);
  layer.data = *traits_it;
  return layer;
}

}  // namespace hwpersonal
