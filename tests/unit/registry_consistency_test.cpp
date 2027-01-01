#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <string>

#include "hwpersonal/collectors.hpp"
#include "hwpersonal/config.hpp"
#include "hwpersonal/registry.hpp"
#include "hwpersonal/runtime_collectors.hpp"
#include "test_paths.hpp"

namespace {

bool write_file(const std::string& path, const std::string& content) {
  std::ofstream out(path);
  if (!out) return false;
  out << content;
  return out.good();
}

bool contains(const std::set<std::string>& names, const std::string& name) {
  return names.find(name) != names.end();
}

bool metric_specs_match_config(
    const std::vector<hwpersonal::CollectorMetricSpec>& specs,
    const std::map<std::string, std::map<std::string, bool>>& collectors) {
  std::map<std::string, std::set<std::string>> expected;
  for (const auto& spec : specs) {
    expected[spec.collector] =
        std::set<std::string>(spec.metrics.begin(), spec.metrics.end());
  }
  if (expected.size() != collectors.size()) return false;
  for (const auto& [collector, metrics] : collectors) {
    const auto it = expected.find(collector);
    if (it == expected.end()) return false;
    std::set<std::string> actual;
    for (const auto& [metric, enabled] : metrics) {
      (void)enabled;
      actual.insert(metric);
    }
    if (actual != it->second) return false;
  }
  return true;
}

}  // namespace

int main() {
  using hwpersonal::CollectionConfig;
  using hwpersonal::registered_collectors;
  using hwpersonal::registered_runtime_collectors;
  using hwpersonal::registered_runtime_metric_specs;
  using hwpersonal::registered_runtime_traits_features;
  using hwpersonal::registered_static_metric_specs;
  using hwpersonal::registered_traits_features;
  using hwpersonal::validate_collection_config;
  using hwpersonal::validate_registered_names;

  std::string error;
  if (!validate_registered_names(&error)) return 1;

  std::set<std::string> static_names;
  for (const auto& collector : registered_collectors()) {
    static_names.insert(collector->name());
  }
  std::set<std::string> runtime_names;
  for (const auto& collector : registered_runtime_collectors()) {
    runtime_names.insert(collector->name());
  }
  if (static_names.size() != registered_collectors().size() ||
      runtime_names.size() != registered_runtime_collectors().size()) {
    return 2;
  }
  if (registered_traits_features().empty() ||
      registered_runtime_traits_features().empty() ||
      registered_static_metric_specs().empty() ||
      registered_runtime_metric_specs().empty()) {
    return 3;
  }

  CollectionConfig static_config;
  if (!static_config.load("config/collectors.json") ||
      !validate_collection_config(static_config, false, &error)) {
    return 4;
  }
  CollectionConfig runtime_config;
  if (!runtime_config.load("config/metrics.json") ||
      !validate_collection_config(runtime_config, true, &error)) {
    return 5;
  }
  if (!metric_specs_match_config(registered_static_metric_specs(),
                                 static_config.collectors())) {
    return 6;
  }
  if (!metric_specs_match_config(registered_runtime_metric_specs(),
                                 runtime_config.collectors())) {
    return 7;
  }
  for (const auto& [name, metrics] : static_config.collectors()) {
    (void)metrics;
    if (!contains(static_names, name)) return 8;
  }
  for (const auto& [name, metrics] : runtime_config.collectors()) {
    (void)metrics;
    if (!contains(runtime_names, name)) return 9;
  }

  const std::string invalid_collector_path =
      temp_test_path("hwpersonal_registry_invalid_collector_config.json");
  if (!write_file(invalid_collector_path,
                  R"({"collectors":{"unknown_collector":{"metric":true}}})")) {
    return 10;
  }
  CollectionConfig invalid_collector_config;
  if (!invalid_collector_config.load(invalid_collector_path)) return 11;
  error.clear();
  if (validate_collection_config(invalid_collector_config, false, &error) ||
      error.find("unknown_collector") == std::string::npos) {
    return 12;
  }

  const std::string invalid_metric_path =
      temp_test_path("hwpersonal_registry_invalid_metric_config.json");
  if (!write_file(invalid_metric_path,
                  R"({"collectors":{"cpu_arch":{"bit_width":true,"unknown_metric":false}}})")) {
    return 13;
  }
  CollectionConfig invalid_metric_config;
  if (!invalid_metric_config.load(invalid_metric_path)) return 14;
  error.clear();
  if (validate_collection_config(invalid_metric_config, false, &error) ||
      error.find("cpu_arch.unknown_metric") == std::string::npos) {
    return 15;
  }

  const std::string invalid_runtime_metric_path =
      temp_test_path("hwpersonal_registry_invalid_runtime_metric_config.json");
  if (!write_file(invalid_runtime_metric_path,
                  R"({"collectors":{"disk_io_runtime":{"unknown_metric":true}}})")) {
    return 16;
  }
  CollectionConfig invalid_runtime_metric_config;
  if (!invalid_runtime_metric_config.load(invalid_runtime_metric_path)) return 17;
  error.clear();
  if (validate_collection_config(invalid_runtime_metric_config, true, &error) ||
      error.find("disk_io_runtime.unknown_metric") == std::string::npos) {
    return 18;
  }

  std::remove(invalid_collector_path.c_str());
  std::remove(invalid_metric_path.c_str());
  std::remove(invalid_runtime_metric_path.c_str());
  return 0;
}
