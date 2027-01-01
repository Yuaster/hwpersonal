#pragma once

#include <optional>
#include <string>

#include "hwpersonal/fact.hpp"

namespace hwpersonal {

// Persistence helpers. FactLayer uses the same JSON format produced by the
// facts CLI (see schema/facts.schema.json). Traits, runtime snapshots, runtime
// traits, complete traits and topology persistence are declared in their
// respective layer headers and implemented under src/core/persistence/.
bool save_fact_layer_file(const FactLayer& layer,
                          const std::string& path,
                          std::string* error = nullptr);

std::optional<FactLayer> load_fact_layer_file(const std::string& path,
                                              std::string* error = nullptr);

// Parses a fact-layer JSON root or a standalone facts object (used by traits,
// runtime snapshot and complete traits persistence).
std::optional<FactLayer> parse_fact_layer_json(const JsonValue& root,
                                               std::string* error = nullptr);
std::optional<FactLayer> parse_facts_object(const JsonValue& facts,
                                            const std::string& version,
                                            const std::string& observed_at,
                                            std::string* error = nullptr);

}  // namespace hwpersonal
