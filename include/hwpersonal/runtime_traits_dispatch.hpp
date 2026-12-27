#pragma once

#include <optional>
#include <string>
#include <vector>

#include "hwpersonal/traits.hpp"

namespace hwpersonal {

struct RuntimeFactSnapshot;
using RuntimeTraitsFeatureEntry = TraitsFeatureEntry;

const std::vector<RuntimeTraitsFeatureEntry>& registered_runtime_traits_features();

struct RuntimeTraitsLayer {
  std::string version = "0.1";
  std::string observed_at;
  std::string mode = "request";
  long long sample_window_ms = 0;
  // Runtime fact layer used as the sole input for dynamic trait aggregation.
  FactLayer source_facts;
  JsonValue data = JsonValue::object();

  bool empty() const { return data.empty(); }
};

struct RuntimeTraitsDispatchResult {
  RuntimeTraitsLayer traits;
  std::string json;
  std::vector<std::string> scheduled_features;
  std::vector<std::string> errors;
};

std::string runtime_traits_to_json(const RuntimeTraitsLayer& traits);

// Dynamic CPU traits dispatch bus. Every feature is an independent function
// consuming only the RuntimeFactSnapshot/FactLayer produced by the runtime
// fact bus; it never reads hardware or static facts directly.
class RuntimeTraitsDispatchBus {
 public:
  explicit RuntimeTraitsDispatchBus(
      std::vector<RuntimeTraitsFeatureEntry> features = registered_runtime_traits_features());

  RuntimeTraitsDispatchResult dispatch(const RuntimeFactSnapshot& snapshot) const;

  // Restores a persisted runtime snapshot (or runtime-traits JSON) and dispatches.
  RuntimeTraitsDispatchResult dispatch_from_file(const std::string& runtime_snapshot_path) const;

  RuntimeTraitsDispatchResult dispatch(const FactLayer& runtime_facts,
                                       const std::string& mode = "request",
                                       long long sample_window_ms = 0,
                                       const std::string& observed_at = "") const;

 private:
  std::vector<RuntimeTraitsFeatureEntry> features_;
};

bool save_runtime_traits_layer_file(const RuntimeTraitsLayer& traits,
                                    const std::string& path,
                                    std::string* error = nullptr);
std::optional<RuntimeTraitsLayer> load_runtime_traits_layer_file(
    const std::string& path, std::string* error = nullptr);

}  // namespace hwpersonal
