#pragma once

#include <string>

#include "hwpersonal/fact.hpp"

namespace hwpersonal {

struct TraitsFeatureEntry {
  std::string name;
  void (*run)(const FactLayer&, JsonValue&);
};

struct TraitsLayer {
  std::string version = "0.1";
  std::string observed_at;
  // Full source fact object so the feature layer is never missing fact data.
  FactLayer source_facts;
  JsonValue data = JsonValue::object();

  bool empty() const { return data.empty(); }
};

inline const JsonValue* trait_fact_value(const FactLayer& facts, const std::string& path) {
  const Fact* fact = facts.find(path);
  return fact == nullptr ? nullptr : &fact->value;
}

TraitsLayer build_traits_layer(const FactLayer& facts);
std::string traits_to_json(const TraitsLayer& traits);

}  // namespace hwpersonal
