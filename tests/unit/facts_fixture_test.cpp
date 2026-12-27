#include <fstream>
#include <string>

#include <nlohmann/json.hpp>

#include "hwpersonal/config.hpp"
#include "hwpersonal/dispatch.hpp"

int main() {
  hwpersonal::CollectionConfig config;
  if (!config.load("config/collectors.json")) {
    return 1;
  }
  hwpersonal::FactDispatchBus bus(config);
  const auto result = bus.dispatch();
  if (!result.errors.empty() || !result.validation_errors.empty()) {
    return 2;
  }

  std::ifstream fixture("tests/fixtures/facts_required_metrics.json");
  if (!fixture) {
    return 3;
  }
  nlohmann::json required;
  try {
    fixture >> required;
  } catch (const nlohmann::json::exception&) {
    return 4;
  }

  nlohmann::json parsed;
  try {
    parsed = nlohmann::json::parse(result.json);
  } catch (const nlohmann::json::exception&) {
    return 5;
  }
  if (parsed["facts"].size() != result.facts.collector_names().size()) {
    return 6;
  }

  for (auto collector = required["collectors"].begin();
       collector != required["collectors"].end(); ++collector) {
    if (!parsed["facts"].contains(collector.key())) {
      return 7;
    }
    if ((collector.key() == "isa_x86" || collector.key() == "isa_arm") &&
        parsed["facts"][collector.key()].contains("unsupported")) {
      continue;
    }
    for (const auto& metric : collector.value()) {
      const std::string name = metric.get<std::string>();
      if (result.facts.find(collector.key() + "." + name) == nullptr) {
        return 8;
      }
      if (!parsed["facts"][collector.key()].contains(name)) {
        return 9;
      }
    }
  }
  return 0;
}
