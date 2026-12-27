#pragma once

#include <optional>
#include <string>
#include <vector>

#include "hwpersonal/fact.hpp"
#include "hwpersonal/traits.hpp"

namespace hwpersonal {

const std::vector<TraitsFeatureEntry>& registered_traits_features();

struct TraitsDispatchResult {
  TraitsLayer traits;
  std::string json;
  std::vector<std::string> scheduled_features;
  std::vector<std::string> errors;
};

// Feature-layer dispatch bus. Every feature is an independent function that
// consumes only the in-memory FactLayer produced by the fact-layer bus.
class TraitsDispatchBus {
 public:
  explicit TraitsDispatchBus(
      std::vector<TraitsFeatureEntry> features = registered_traits_features());

  TraitsDispatchResult dispatch(const FactLayer& facts) const;

  // Fallback path: restore a persisted facts JSON file as a FactLayer, then
  // dispatch feature functions against that restored object.
  TraitsDispatchResult dispatch_from_file(const std::string& facts_path) const;

 private:
  std::vector<TraitsFeatureEntry> features_;
};

bool save_traits_layer_file(const TraitsLayer& traits,
                            const std::string& path,
                            std::string* error = nullptr);

std::optional<TraitsLayer> load_traits_layer_file(const std::string& path,
                                                  std::string* error = nullptr);

}  // namespace hwpersonal
