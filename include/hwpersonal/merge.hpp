#pragma once

#include <string>
#include <vector>

#include "hwpersonal/fact.hpp"

namespace hwpersonal {

struct FactMergeConflict {
  std::string path;
  std::vector<Fact> candidates;
};

struct FactMergeResult {
  FactLayer merged;
  std::vector<FactMergeConflict> conflicts;
};

// Merges multiple fact layers. The first occurrence of a path wins when
// values/status differ; conflicting candidates are retained for callers to
// resolve according to source priority.
FactMergeResult merge_fact_layers(const std::vector<FactLayer>& layers);

}  // namespace hwpersonal
