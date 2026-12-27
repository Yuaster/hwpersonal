#pragma once

#include <optional>
#include <string>
#include <vector>

#include "hwpersonal/fact.hpp"
#include "hwpersonal/runtime_dispatch.hpp"
#include "hwpersonal/runtime_traits_dispatch.hpp"
#include "hwpersonal/traits_dispatch.hpp"

namespace hwpersonal {

struct CompleteTraitsLayer {
  std::string version = "0.1";
  std::string observed_at;
  // Both source fact layers are kept so the complete feature layer never loses
  // the facts behind its static or dynamic traits.
  FactLayer static_facts;
  RuntimeFactSnapshot runtime_snapshot;
  // Flat merged traits object: static feature keys followed by runtime feature
  // keys (runtime feature names use the *_runtime collector namespace).
  JsonValue data = JsonValue::object();

  bool empty() const { return data.empty(); }
};

struct CompleteTraitsDispatchResult {
  CompleteTraitsLayer traits;
  std::string json;
  std::vector<std::string> scheduled_static_features;
  std::vector<std::string> scheduled_runtime_features;
  std::vector<std::string> errors;
};

std::string complete_traits_to_json(const CompleteTraitsLayer& traits);

// Complete feature-layer dispatch bus: runs the static traits bus and the
// dynamic CPU traits bus, then merges their feature objects into one complete
// traits layer while retaining both source fact layers.
class CompleteTraitsDispatchBus {
 public:
  explicit CompleteTraitsDispatchBus(
      TraitsDispatchBus static_bus = TraitsDispatchBus(),
      RuntimeTraitsDispatchBus runtime_bus = RuntimeTraitsDispatchBus());

  CompleteTraitsDispatchResult dispatch(const FactLayer& static_facts,
                                        const RuntimeFactSnapshot& runtime_snapshot) const;

  // Restores persisted static facts and runtime snapshot (or runtime-traits
  // JSON) and dispatches the complete feature layer.
  CompleteTraitsDispatchResult dispatch_from_files(
      const std::string& static_facts_path,
      const std::string& runtime_snapshot_path) const;

 private:
  TraitsDispatchBus static_bus_;
  RuntimeTraitsDispatchBus runtime_bus_;
};

bool save_complete_traits_layer_file(const CompleteTraitsLayer& traits,
                                     const std::string& path,
                                     std::string* error = nullptr);
std::optional<CompleteTraitsLayer> load_complete_traits_layer_file(
    const std::string& path, std::string* error = nullptr);

}  // namespace hwpersonal
