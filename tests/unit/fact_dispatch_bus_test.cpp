#include <cstdio>
#include "test_paths.hpp"
#include <fstream>
#include <string>

#include <nlohmann/json.hpp>

#include "hwpersonal/dispatch.hpp"

namespace {

bool write_file(const std::string& path, const std::string& content) {
  std::ofstream out(path);
  if (!out) {
    return false;
  }
  out << content;
  return out.good();
}

}  // namespace

int main() {
  const std::string config_path = temp_test_path("hwpersonal_dispatch_bus_test.json");
  const std::string config_text = R"({
    "version": "0.1",
    "default_enabled": true,
    "collectors": {
      "cpu_arch": {
        "isa_architecture": true,
        "bit_width": false,
        "endianness": true
      },
      "cpu_cores": {
        "physical_cores": false,
        "logical_cpus": false
      }
    }
  })";
  if (!write_file(config_path, config_text)) {
    return 1;
  }

  hwpersonal::CollectionConfig config;
  if (!config.load(config_path)) {
    return 2;
  }
  if (!config.collector_enabled("cpu_arch") || config.collector_enabled("cpu_cores")) {
    return 3;
  }
  if (config.enabled("cpu_arch", "bit_width")) {
    return 4;
  }

  hwpersonal::FactDispatchBus bus(config);
  const auto result = bus.dispatch();

  // Only cpu_arch has enabled metrics; cpu_cores is skipped.
  bool has_cpu_cores = false;
  for (const auto& name : result.scheduled_collectors) {
    if (name == "cpu_cores") {
      has_cpu_cores = true;
    }
  }
  if (has_cpu_cores) {
    return 5;
  }
  if (result.facts.find("cpu_arch.bit_width") != nullptr) {
    return 6;
  }
  if (result.facts.find("cpu_arch.isa_architecture") == nullptr ||
      result.facts.find("cpu_arch.endianness") == nullptr) {
    return 7;
  }

  // The JSON string and the internal FactLayer must represent the same facts.
  nlohmann::json parsed;
  try {
    parsed = nlohmann::json::parse(result.json);
  } catch (const nlohmann::json::exception&) {
    return 8;
  }
  if (!parsed.contains("facts") || !parsed["facts"].contains("cpu_arch") ||
      parsed["facts"]["cpu_arch"].size() != 2) {
    return 9;
  }
  if (parsed["observed_at"] != result.facts.observed_at) {
    return 10;
  }
  if (!result.validation_errors.empty()) {
    return 12;
  }

  const auto unknown = bus.dispatch({"does_not_exist"});
  if (unknown.errors.empty()) {
    return 11;
  }

  std::remove(config_path.c_str());
  return 0;
}
