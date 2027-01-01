#include <cstdio>
#include "test_paths.hpp"
#include <fstream>
#include <string>

#include <nlohmann/json.hpp>

#include "hwpersonal/config.hpp"
#include "hwpersonal/runtime_dispatch.hpp"
#include "hwpersonal/runtime_traits_dispatch.hpp"

int main() {
  hwpersonal::CollectionConfig config;
  if (!config.load("config/metrics.json")) {
    return 1;
  }
  hwpersonal::RuntimeFactDispatchBus fact_bus(config);
  hwpersonal::RuntimeDispatchOptions options;
  options.mode = "request";
  options.sample_window_ms = 10;
  const auto fact_result = fact_bus.dispatch(options);
  if (!fact_result.errors.empty() || !fact_result.validation_errors.empty()) {
    return 2;
  }

  hwpersonal::RuntimeTraitsDispatchBus traits_bus;
  const auto result = traits_bus.dispatch(fact_result.snapshot);
  if (!result.errors.empty() ||
      result.scheduled_features.size() !=
          hwpersonal::registered_runtime_traits_features().size() ||
      result.traits.data.empty()) {
    return 3;
  }
  auto has_ok_metric = [&](const std::string& collector) {
    const std::string prefix = collector + ".";
    for (const auto& fact : fact_result.snapshot.facts.facts) {
      if (fact.path.compare(0, prefix.size(), prefix) == 0 &&
          fact.path != prefix + "sample_window_ms" &&
          fact.status == hwpersonal::FactStatus::Ok) {
        return true;
      }
    }
    return false;
  };
  const char* required_traits[] = {
      "cpu_virtualization_runtime",
      "cpu_quota_runtime",
      "cpu_isolation_runtime",
      "cpu_utilization_runtime",
      "cpu_frequency_runtime",
      "cpu_capability_runtime",
      "cpu_performance_runtime",
      "numa_runtime",
      "disk_io_runtime",
      "disk_space_runtime",
      "memory_capacity_runtime",
      "memory_pressure_runtime",
      "memory_vm_runtime",
      "memory_performance_runtime",
  };
  for (const char* key : required_traits) {
    // PSI-backed memory pressure may be unavailable on a host (for example
    // AArch64 kernels booted without PSI); only that optional trait is
    // allowed to be absent when the collector produced no usable facts.
    const std::string name(key);
    if (name == "memory_pressure_runtime" && !has_ok_metric(name)) {
      continue;
    }
    if (!result.traits.data.contains(key)) {
      return 4;
    }
  }
  if (result.traits.mode != "request" || result.traits.sample_window_ms != 10 ||
      result.traits.observed_at.empty() ||
      result.traits.source_facts.facts.size() !=
          fact_result.snapshot.facts.facts.size()) {
    return 5;
  }

  nlohmann::json parsed;
  try {
    parsed = nlohmann::json::parse(result.json);
  } catch (const nlohmann::json::exception&) {
    return 6;
  }
  if (!parsed.contains("version") || !parsed.contains("mode") ||
      !parsed.contains("sample_window_ms") || !parsed.contains("observed_at") ||
      !parsed.contains("facts") || !parsed.contains("traits")) {
    return 7;
  }
  if (parsed["mode"] != "request" || parsed["sample_window_ms"] != 10 ||
      parsed["traits"] != result.traits.data ||
      parsed["facts"] != nlohmann::json::parse(fact_result.snapshot.json)["facts"]) {
    return 8;
  }

  const auto direct = traits_bus.dispatch(fact_result.snapshot.facts, "request", 10,
                                          fact_result.snapshot.observed_at);
  if (!direct.errors.empty() || direct.traits.data != result.traits.data) {
    return 9;
  }

  const std::string path = temp_test_path("hwpersonal_runtime_traits_test.json");
  std::string error;
  if (!hwpersonal::save_runtime_traits_layer_file(result.traits, path, &error)) {
    return 10;
  }
  std::ifstream in(path);
  if (!in) {
    return 11;
  }
  nlohmann::json saved;
  try {
    in >> saved;
  } catch (const nlohmann::json::exception&) {
    return 12;
  }
  if (!saved.contains("traits") || saved["traits"] != result.traits.data) {
    return 13;
  }

  const auto loaded_traits =
      hwpersonal::load_runtime_traits_layer_file(path, &error);
  if (!loaded_traits || loaded_traits->data != result.traits.data ||
      loaded_traits->mode != result.traits.mode ||
      loaded_traits->sample_window_ms != result.traits.sample_window_ms ||
      loaded_traits->source_facts.facts.size() !=
          result.traits.source_facts.facts.size()) {
    return 14;
  }

  const std::string snapshot_path = temp_test_path("hwpersonal_runtime_snapshot_test.json");
  if (!hwpersonal::save_runtime_snapshot_file(fact_result.snapshot, snapshot_path,
                                              &error)) {
    return 15;
  }
  const auto loaded_snapshot =
      hwpersonal::load_runtime_snapshot_file(snapshot_path, &error);
  if (!loaded_snapshot || loaded_snapshot->mode != fact_result.snapshot.mode ||
      loaded_snapshot->sample_window_ms != fact_result.snapshot.sample_window_ms ||
      loaded_snapshot->facts.facts.size() !=
          fact_result.snapshot.facts.facts.size()) {
    return 16;
  }
  const auto from_file = traits_bus.dispatch_from_file(snapshot_path);
  if (!from_file.errors.empty() || from_file.traits.data != result.traits.data) {
    return 17;
  }
  const auto missing = traits_bus.dispatch_from_file(temp_test_path("hwpersonal_missing_runtime.json"));
  if (missing.errors.empty()) {
    return 18;
  }

  std::remove(path.c_str());
  std::remove(snapshot_path.c_str());
  return 0;
}
