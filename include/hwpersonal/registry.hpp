#pragma once

#include <memory>
#include <string>
#include <vector>

#include "hwpersonal/traits.hpp"

namespace hwpersonal {

class Collector;
class RuntimeCollector;
class CollectionConfig;

using CollectorPtr = std::shared_ptr<Collector>;
using RuntimeCollectorPtr = std::shared_ptr<RuntimeCollector>;
using RuntimeTraitsFeatureEntry = TraitsFeatureEntry;

// Central registration tables for all runtime-selected components.
const std::vector<CollectorPtr>& registered_collectors();
const std::vector<RuntimeCollectorPtr>& registered_runtime_collectors();
const std::vector<TraitsFeatureEntry>& registered_traits_features();
const std::vector<RuntimeTraitsFeatureEntry>& registered_runtime_traits_features();

struct CollectorMetricSpec {
  std::string collector;
  std::vector<std::string> metrics;
};

// Central metric-name metadata for static and runtime collectors. Used to
// validate configuration keys and prevent unknown metrics from silently
// falling back to default_enabled.
const std::vector<CollectorMetricSpec>& registered_static_metric_specs();
const std::vector<CollectorMetricSpec>& registered_runtime_metric_specs();

// Checks registry names and metric metadata for empty/duplicate entries.
bool validate_registered_names(std::string* error);

// Checks that every collector and metric key in config exists in the selected
// registry metadata (static or runtime). Unknown names are rejected instead of
// silently falling back to default_enabled.
bool validate_collection_config(const CollectionConfig& config,
                                bool runtime,
                                std::string* error);

}  // namespace hwpersonal
