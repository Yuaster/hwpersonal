#include <cstdio>
#include "test_paths.hpp"
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "hwpersonal/complete_traits_dispatch.hpp"
#include "hwpersonal/config.hpp"
#include "hwpersonal/dispatch.hpp"
#include "hwpersonal/persistence.hpp"
#include "hwpersonal/runtime_dispatch.hpp"
#include "hwpersonal/runtime_traits_dispatch.hpp"
#include "hwpersonal/traits_dispatch.hpp"

namespace {

void duplicate_static_feature(const hwpersonal::FactLayer&, hwpersonal::JsonValue& out) {
  out["duplicate_test"] = 1;
}

void duplicate_runtime_feature(const hwpersonal::FactLayer&, hwpersonal::JsonValue& out) {
  out["duplicate_test"] = 2;
}

}  // namespace

int main() {
  hwpersonal::CollectionConfig static_config;
  if (!static_config.load("config/collectors.json")) {
    return 1;
  }
  hwpersonal::CollectionConfig metrics_config;
  if (!metrics_config.load("config/metrics.json")) {
    return 2;
  }

  hwpersonal::FactDispatchBus static_bus(static_config);
  const auto static_result = static_bus.dispatch();
  if (!static_result.errors.empty() || !static_result.validation_errors.empty()) {
    return 3;
  }
  hwpersonal::RuntimeFactDispatchBus runtime_bus(metrics_config);
  hwpersonal::RuntimeDispatchOptions options;
  options.mode = "request";
  options.sample_window_ms = 10;
  const auto runtime_result = runtime_bus.dispatch(options);
  if (!runtime_result.errors.empty() || !runtime_result.validation_errors.empty()) {
    return 4;
  }

  hwpersonal::CompleteTraitsDispatchBus complete_bus;
  const auto result =
      complete_bus.dispatch(static_result.facts, runtime_result.snapshot);
  if (!result.errors.empty() || result.traits.data.empty()) {
    return 5;
  }
  if (result.scheduled_static_features.size() !=
          hwpersonal::registered_traits_features().size() ||
      result.scheduled_runtime_features.size() !=
          hwpersonal::registered_runtime_traits_features().size()) {
    return 6;
  }
  const char* required_static[] = {
      "cpu_arch", "cpu_cores", "cache_l3", "cpu_mapping", "numa",
      "cpu_capability", "disk_devices",
  };
  for (const char* key : required_static) {
    if (!result.traits.data.contains(key)) {
      return 7;
    }
  }
  auto has_ok_runtime_metric = [&](const std::string& collector) {
    const std::string prefix = collector + ".";
    for (const auto& fact : runtime_result.snapshot.facts.facts) {
      if (fact.path.compare(0, prefix.size(), prefix) == 0 &&
          fact.path != prefix + "sample_window_ms" &&
          fact.status == hwpersonal::FactStatus::Ok) {
        return true;
      }
    }
    return false;
  };
  const char* required_runtime[] = {
      "cpu_virtualization_runtime", "cpu_utilization_runtime",
      "cpu_frequency_runtime",
      "cpu_capability_runtime", "cpu_performance_runtime",
      "numa_runtime", "disk_io_runtime", "disk_space_runtime",
      "memory_capacity_runtime", "memory_pressure_runtime",
      "memory_vm_runtime", "memory_performance_runtime",
  };
  for (const char* key : required_runtime) {
    const std::string name(key);
    if (name == "memory_pressure_runtime" && !has_ok_runtime_metric(name)) {
      continue;
    }
    if (!result.traits.data.contains(key)) {
      return 8;
    }
  }
  if (!result.traits.data.contains("combined_cpu") ||
      !result.traits.data["combined_cpu"].contains("static_logical_cpus") ||
      !result.traits.data["combined_cpu"].contains("runtime_observed_cpus") ||
      !result.traits.data["combined_cpu"].contains("runtime_allowed_cpus")) {
    return 19;
  }
  if (result.traits.static_facts.facts.size() != static_result.facts.facts.size() ||
      result.traits.runtime_snapshot.facts.facts.size() !=
          runtime_result.snapshot.facts.facts.size() ||
      result.traits.observed_at != runtime_result.snapshot.observed_at) {
    return 9;
  }

  nlohmann::json parsed;
  try {
    parsed = nlohmann::json::parse(result.json);
  } catch (const nlohmann::json::exception&) {
    return 10;
  }
  if (!parsed.contains("version") || !parsed.contains("observed_at") ||
      !parsed.contains("facts") || !parsed.contains("runtime") ||
      !parsed.contains("traits")) {
    return 11;
  }
  if (parsed["traits"] != result.traits.data ||
      parsed["facts"] != nlohmann::json::parse(static_result.json)["facts"]) {
    return 12;
  }
  if (!parsed["runtime"].contains("mode") ||
      !parsed["runtime"].contains("sample_window_ms") ||
      !parsed["runtime"].contains("observed_at") ||
      !parsed["runtime"].contains("facts") ||
      parsed["runtime"]["facts"] !=
          nlohmann::json::parse(runtime_result.snapshot.json)["facts"]) {
    return 13;
  }

  const std::string path = temp_test_path("hwpersonal_complete_traits_test.json");
  std::string error;
  if (!hwpersonal::save_complete_traits_layer_file(result.traits, path, &error)) {
    return 14;
  }
  std::ifstream in(path);
  if (!in) {
    return 15;
  }
  nlohmann::json saved;
  try {
    in >> saved;
  } catch (const nlohmann::json::exception&) {
    return 16;
  }
  if (!saved.contains("traits") || saved["traits"] != result.traits.data) {
    return 17;
  }
  const auto loaded_complete =
      hwpersonal::load_complete_traits_layer_file(path, &error);
  if (!loaded_complete || loaded_complete->data != result.traits.data ||
      loaded_complete->static_facts.facts.size() !=
          result.traits.static_facts.facts.size() ||
      loaded_complete->runtime_snapshot.facts.facts.size() !=
          result.traits.runtime_snapshot.facts.facts.size()) {
    return 20;
  }

  const std::string static_path = temp_test_path("hwpersonal_complete_static_facts_test.json");
  const std::string runtime_path = temp_test_path("hwpersonal_complete_runtime_test.json");
  if (!hwpersonal::save_fact_layer_file(static_result.facts, static_path, &error) ||
      !hwpersonal::save_runtime_snapshot_file(runtime_result.snapshot, runtime_path,
                                              &error)) {
    return 21;
  }
  const auto from_files = complete_bus.dispatch_from_files(static_path, runtime_path);
  if (!from_files.errors.empty() || from_files.traits.data != result.traits.data) {
    return 22;
  }
  std::remove(path.c_str());
  std::remove(static_path.c_str());
  std::remove(runtime_path.c_str());

  hwpersonal::TraitsDispatchBus custom_static(
      {{"duplicate_static", duplicate_static_feature}});
  hwpersonal::RuntimeTraitsDispatchBus custom_runtime(
      {{"duplicate_runtime", duplicate_runtime_feature}});
  hwpersonal::CompleteTraitsDispatchBus duplicate_bus(std::move(custom_static),
                                                      std::move(custom_runtime));
  const auto duplicate_result =
      duplicate_bus.dispatch(static_result.facts, runtime_result.snapshot);
  if (duplicate_result.errors.empty()) {
    return 18;
  }
  return 0;
}
