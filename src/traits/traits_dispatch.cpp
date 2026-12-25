#include "hwpersonal/traits_dispatch.hpp"

#include <exception>
#include <fstream>
#include <utility>

#include "hwpersonal/persistence.hpp"
#include "hwpersonal/traits_parts.hpp"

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
      {"cache_l1i", traits::append_cache_l1i},
      {"cache_l2", traits::append_cache_l2},
      {"cache_l3", traits::append_cache_l3},
      {"cache_other", traits::append_cache_other},
      {"isa_x86", traits::append_isa_x86},
      {"isa_arm", traits::append_isa_arm},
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

  for (const auto& feature : features_) {
    result.scheduled_features.push_back(feature.name);
    if (feature.run == nullptr) {
      result.errors.push_back(feature.name + ": null feature function");
      continue;
    }
    try {
      feature.run(facts, result.traits.data);
    } catch (const std::exception& ex) {
      result.errors.push_back(feature.name + ": " + ex.what());
    } catch (...) {
      result.errors.push_back(feature.name + ": unknown feature error");
    }
  }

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
  std::ofstream out(path);
  if (!out) {
    if (error != nullptr) {
      *error = "cannot open traits file for writing: " + path;
    }
    return false;
  }
  out << traits_to_json(traits);
  if (!out.good()) {
    if (error != nullptr) {
      *error = "failed to write traits file: " + path;
    }
    return false;
  }
  return true;
}

}  // namespace hwpersonal
