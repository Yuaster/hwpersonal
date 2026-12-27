#pragma once

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "hwpersonal/config.hpp"
#include "hwpersonal/fact.hpp"

namespace hwpersonal::collector_helpers {

template <typename CollectorT>
bool is_registered(const std::vector<std::shared_ptr<CollectorT>>& collectors,
                   const std::string& name) {
  for (const auto& entry : collectors) {
    if (entry != nullptr && entry->name() == name) {
      return true;
    }
  }
  return false;
}

// Appends collected facts to a layer while applying per-metric config filters.
inline void append_filtered_facts(FactLayer& target,
                                  FactList collected,
                                  const CollectionConfig& config) {
  for (Fact& fact : collected) {
    const size_t dot = fact.path.find('.');
    if (dot == std::string::npos) {
      target.facts.push_back(std::move(fact));
      continue;
    }
    const std::string collector = fact.path.substr(0, dot);
    const std::string metric = fact.path.substr(dot + 1);
    if (config.enabled(collector, metric)) {
      target.facts.push_back(std::move(fact));
    }
  }
}

}  // namespace hwpersonal::collector_helpers
