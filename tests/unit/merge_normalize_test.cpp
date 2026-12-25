#include <string>

#include "hwpersonal/merge.hpp"
#include "hwpersonal/normalize.hpp"
#include "hwpersonal/validate.hpp"

namespace {

hwpersonal::Fact make_fact(const std::string& collector, const std::string& metric,
                           hwpersonal::JsonValue value, const std::string& source = "test") {
  hwpersonal::Fact fact;
  fact.path = collector + "." + metric;
  fact.value = std::move(value);
  fact.unit = "enum";
  fact.scope = "host";
  fact.source = source;
  return fact;
}

}  // namespace

int main() {
  using namespace hwpersonal;

  FactLayer layer;
  layer.facts.push_back(make_fact("cpu_arch", "bit_width", 64));
  layer.facts.push_back(make_fact("cpu_arch", "endianness", "little"));
  normalize_fact_layer(layer);
  if (layer.version != "0.1" || layer.observed_at.empty()) {
    return 1;
  }
  if (layer.facts.size() != 2 || layer.facts[0].path != "cpu_arch.bit_width" ||
      layer.facts[1].path != "cpu_arch.endianness") {
    return 2;
  }
  if (!validate_fact_layer(layer).empty()) {
    return 3;
  }

  FactLayer second;
  second.version = "0.2";
  second.observed_at = "2026-01-01T00:00:00Z";
  second.facts.push_back(make_fact("cpu_arch", "bit_width", 64, "other"));
  second.facts.push_back(make_fact("cpu_arch", "endianness", "big", "other"));
  const auto merged = merge_fact_layers({layer, second});
  if (merged.merged.facts.size() != 2 || merged.conflicts.size() != 1 ||
      merged.conflicts[0].path != "cpu_arch.endianness" ||
      merged.conflicts[0].candidates.size() != 2) {
    return 4;
  }

  FactLayer duplicate = layer;
  duplicate.facts.push_back(layer.facts.front());
  if (validate_fact_layer(duplicate).empty()) {
    return 5;
  }

  return 0;
}
