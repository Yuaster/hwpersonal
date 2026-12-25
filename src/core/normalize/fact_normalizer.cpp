#include "hwpersonal/normalize.hpp"

#include <algorithm>

namespace hwpersonal {

void normalize_fact_layer(FactLayer& layer) {
  if (layer.version.empty()) {
    layer.version = "0.1";
  }
  if (layer.observed_at.empty()) {
    layer.observed_at = utc_timestamp_now();
  }
  std::stable_sort(layer.facts.begin(), layer.facts.end(),
                   [](const Fact& left, const Fact& right) {
                     return left.path < right.path;
                   });
}

}  // namespace hwpersonal
