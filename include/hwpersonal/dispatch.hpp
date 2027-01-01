#pragma once

#include <string>
#include <vector>

#include "hwpersonal/collectors.hpp"
#include "hwpersonal/config.hpp"
#include "hwpersonal/fact.hpp"
#include "hwpersonal/registry.hpp"

namespace hwpersonal {

struct DispatchResult {
  // Structured fact-layer object for downstream traits aggregation.
  FactLayer facts;
  // JSON representation serialized from the same FactLayer object.
  std::string json;
  std::vector<std::string> scheduled_collectors;
  std::vector<std::string> skipped_collectors;
  std::vector<std::string> errors;
  std::vector<std::string> validation_errors;
};

// Schedules collectors according to the JSON config booleans and returns
// both the internal FactLayer and its JSON serialization.
class FactDispatchBus {
 public:
  explicit FactDispatchBus(CollectionConfig config,
                           std::vector<CollectorPtr> collectors = registered_collectors());

  const CollectionConfig& config() const { return config_; }
  bool is_collector_enabled(const std::string& collector) const;

  // selected_collectors empty means dispatch all registered collectors.
  DispatchResult dispatch(const std::vector<std::string>& selected_collectors = {}) const;

 private:
  CollectionConfig config_;
  std::vector<CollectorPtr> collectors_;
};

}  // namespace hwpersonal
