#include "hwpersonal/traits_dispatch.hpp"

#include <utility>

#include "hwpersonal/persistence.hpp"
#include "hwpersonal/traits_parts.hpp"
#include "hwpersonal/utils/file_io.hpp"
#include "hwpersonal/utils/traits_helpers.hpp"

namespace hwpersonal {

const std::vector<TraitsFeatureEntry>& registered_traits_features() {
  static const std::vector<TraitsFeatureEntry> features = {
      {"cpu_arch", traits::append_cpu_arch},
      {"cpu_microarch", traits::append_cpu_microarch},
      {"cpu_cores", traits::append_cpu_cores},
      {"cpu_mapping", traits::append_cpu_mapping},
      {"smt", traits::append_smt},
      {"core_type", traits::append_core_type},
      {"cpu_frequency", traits::append_cpu_frequency},
      {"numa", traits::append_numa},
      {"cache_l1", traits::append_cache_l1},
      {"cache_l2", traits::append_cache_l2},
      {"cache_l3", traits::append_cache_l3},
      {"cache_other", traits::append_cache_other},
      {"isa_x86", traits::append_isa_x86},
      {"isa_arm", traits::append_isa_arm},
      {"cpu_capability", traits::append_cpu_capability},
      {"disk_devices", traits::append_disk_devices},
      {"memory_topology", traits::append_memory_topology},
      {"memory_devices", traits::append_memory_devices},
  };
  return features;
}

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

bool save_traits_layer_file(const TraitsLayer& traits,
                            const std::string& path,
                            std::string* error) {
  return utils::write_text_file(path, traits_to_json(traits), "traits file", error);
}

std::optional<TraitsLayer> load_traits_layer_file(const std::string& path,
                                                  std::string* error) {
  const auto root = utils::read_json_file(path, "traits file", error);
  if (!root) {
    return std::nullopt;
  }
  if (!root->is_object()) {
    if (error != nullptr) *error = "traits file root must be an object: " + path;
    return std::nullopt;
  }
  const auto version_it = root->find("version");
  const auto observed_it = root->find("observed_at");
  const auto facts_it = root->find("facts");
  const auto traits_it = root->find("traits");
  if (version_it == root->end() || !version_it->is_string() ||
      observed_it == root->end() || !observed_it->is_string() ||
      facts_it == root->end() || !facts_it->is_object() ||
      traits_it == root->end() || !traits_it->is_object()) {
    if (error != nullptr) {
      *error = "traits file requires string version/observed_at and object facts/traits: " +
               path;
    }
    return std::nullopt;
  }
  auto facts = parse_facts_object(*facts_it, version_it->get<std::string>(),
                                  observed_it->get<std::string>(), error);
  if (!facts) {
    return std::nullopt;
  }
  TraitsLayer layer;
  layer.version = version_it->get<std::string>();
  layer.observed_at = observed_it->get<std::string>();
  layer.source_facts = std::move(*facts);
  layer.data = *traits_it;
  return layer;
}

}  // namespace hwpersonal
