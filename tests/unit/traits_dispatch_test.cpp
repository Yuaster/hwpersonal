#include <cstdio>
#include "test_paths.hpp"
#include <fstream>
#include <string>

#include <nlohmann/json.hpp>

#include "hwpersonal/config.hpp"
#include "hwpersonal/dispatch.hpp"
#include "hwpersonal/persistence.hpp"
#include "hwpersonal/traits_dispatch.hpp"

int main() {
  hwpersonal::CollectionConfig config;
  if (!config.load("config/collectors.json")) {
    return 1;
  }
  hwpersonal::FactDispatchBus fact_bus(config);
  const auto fact_result = fact_bus.dispatch();
  if (!fact_result.errors.empty() || !fact_result.validation_errors.empty()) {
    return 2;
  }

  const std::string facts_path = temp_test_path("hwpersonal_traits_dispatch_facts.json");
  const std::string traits_path = temp_test_path("hwpersonal_traits_dispatch_traits.json");
  std::string error;
  if (!hwpersonal::save_fact_layer_file(fact_result.facts, facts_path, &error)) {
    return 3;
  }
  const auto loaded = hwpersonal::load_fact_layer_file(facts_path, &error);
  if (!loaded || loaded->facts.size() != fact_result.facts.facts.size() ||
      loaded->observed_at != fact_result.facts.observed_at ||
      loaded->find("cpu_arch.isa_architecture") == nullptr) {
    return 4;
  }

  hwpersonal::TraitsDispatchBus traits_bus;
  const auto direct = traits_bus.dispatch(fact_result.facts);
  if (!direct.errors.empty() ||
      direct.scheduled_features.size() != hwpersonal::registered_traits_features().size() ||
      direct.traits.data.empty()) {
    return 5;
  }

  const auto from_file = traits_bus.dispatch_from_file(facts_path);
  if (!from_file.errors.empty() || from_file.traits.data != direct.traits.data) {
    return 6;
  }
  if (from_file.traits.source_facts.facts.size() != fact_result.facts.facts.size() ||
      direct.traits.source_facts.facts.size() != fact_result.facts.facts.size()) {
    return 14;
  }

  nlohmann::json parsed;
  try {
    parsed = nlohmann::json::parse(from_file.json);
  } catch (const nlohmann::json::exception&) {
    return 7;
  }
  if (!parsed.contains("traits") || !parsed.contains("observed_at") ||
      !parsed.contains("facts") || parsed["observed_at"] != fact_result.facts.observed_at) {
    return 8;
  }
  if (parsed["facts"] != nlohmann::json::parse(fact_result.json)["facts"]) {
    return 15;
  }

  if (!hwpersonal::save_traits_layer_file(from_file.traits, traits_path, &error)) {
    return 9;
  }
  std::ifstream traits_in(traits_path);
  if (!traits_in) {
    return 10;
  }
  nlohmann::json traits_file_json;
  try {
    traits_in >> traits_file_json;
  } catch (const nlohmann::json::exception&) {
    return 11;
  }
  if (!traits_file_json.contains("traits")) {
    return 12;
  }

  const auto loaded_traits =
      hwpersonal::load_traits_layer_file(traits_path, &error);
  if (!loaded_traits || loaded_traits->data != from_file.traits.data ||
      loaded_traits->observed_at != from_file.traits.observed_at ||
      loaded_traits->source_facts.facts.size() !=
          from_file.traits.source_facts.facts.size()) {
    return 16;
  }

  const auto missing = traits_bus.dispatch_from_file(temp_test_path("hwpersonal_missing_facts.json"));
  if (missing.errors.empty()) {
    return 13;
  }

  std::remove(facts_path.c_str());
  std::remove(traits_path.c_str());
  return 0;
}
