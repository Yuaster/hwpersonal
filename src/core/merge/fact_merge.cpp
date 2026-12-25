#include "hwpersonal/merge.hpp"

#include <map>

namespace hwpersonal {

FactMergeResult merge_fact_layers(const std::vector<FactLayer>& layers) {
  FactMergeResult result;
  std::map<std::string, size_t> index_by_path;

  for (const FactLayer& layer : layers) {
    if (result.merged.version.empty() && !layer.version.empty()) {
      result.merged.version = layer.version;
    }
    if (result.merged.observed_at.empty() && !layer.observed_at.empty()) {
      result.merged.observed_at = layer.observed_at;
    }

    for (const Fact& fact : layer.facts) {
      const auto it = index_by_path.find(fact.path);
      if (it == index_by_path.end()) {
        index_by_path[fact.path] = result.merged.facts.size();
        result.merged.facts.push_back(fact);
        continue;
      }
      const Fact& existing = result.merged.facts[it->second];
      const bool same_value = existing.value == fact.value;
      const bool same_status = existing.status == fact.status;
      if (same_value && same_status) {
        continue;
      }

      FactMergeConflict* conflict = nullptr;
      for (auto& item : result.conflicts) {
        if (item.path == fact.path) {
          conflict = &item;
          break;
        }
      }
      if (conflict == nullptr) {
        result.conflicts.push_back(FactMergeConflict{fact.path, {existing}});
        conflict = &result.conflicts.back();
      }
      conflict->candidates.push_back(fact);
    }
  }

  if (result.merged.version.empty()) {
    result.merged.version = "0.1";
  }
  if (result.merged.observed_at.empty()) {
    result.merged.observed_at = utc_timestamp_now();
  }
  return result;
}

}  // namespace hwpersonal
