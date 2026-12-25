#pragma once

#include <optional>
#include <string>

#include "hwpersonal/fact.hpp"

namespace hwpersonal {

// Persists/restores a FactLayer using the same JSON format produced by the
// facts CLI (see schema/facts.schema.json).
bool save_fact_layer_file(const FactLayer& layer,
                          const std::string& path,
                          std::string* error = nullptr);

std::optional<FactLayer> load_fact_layer_file(const std::string& path,
                                              std::string* error = nullptr);

}  // namespace hwpersonal
