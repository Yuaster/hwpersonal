#include "hwpersonal/dispatch.hpp"

#include <algorithm>
#include <exception>
#include <utility>

#include "hwpersonal/normalize.hpp"
#include "hwpersonal/validate.hpp"

namespace hwpersonal {

FactDispatchBus::FactDispatchBus(CollectionConfig config,
                                 std::vector<CollectorPtr> collectors)
    : config_(std::move(config)), collectors_(std::move(collectors)) {}

bool FactDispatchBus::is_collector_enabled(const std::string& collector) const {
  bool registered = false;
  for (const auto& entry : collectors_) {
    if (entry != nullptr && entry->name() == collector) {
      registered = true;
      break;
    }
  }
  if (!registered) {
    return false;
  }
  return config_.collector_enabled(collector);
}

DispatchResult FactDispatchBus::dispatch(
    const std::vector<std::string>& selected_collectors) const {
  DispatchResult result;
  result.facts.version = "0.1";
  result.facts.observed_at = utc_timestamp_now();

  auto run_one = [&](const CollectorPtr& entry) {
    if (entry == nullptr) {
      result.errors.push_back("null collector object");
      return;
    }
    const std::string collector_name = entry->name();
    if (!config_.collector_enabled(collector_name)) {
      result.skipped_collectors.push_back(collector_name);
      return;
    }

    result.scheduled_collectors.push_back(collector_name);
    try {
      FactList collected = entry->run(config_);
      for (Fact& fact : collected) {
        const size_t dot = fact.path.find('.');
        if (dot == std::string::npos) {
          result.facts.facts.push_back(std::move(fact));
          continue;
        }
        const std::string collector = fact.path.substr(0, dot);
        const std::string metric = fact.path.substr(dot + 1);
        if (config_.enabled(collector, metric)) {
          result.facts.facts.push_back(std::move(fact));
        }
      }
    } catch (const std::exception& ex) {
      result.errors.push_back(collector_name + ": " + ex.what());
    } catch (...) {
      result.errors.push_back(collector_name + ": unknown collection error");
    }
  };

  if (selected_collectors.empty()) {
    for (const auto& entry : collectors_) {
      run_one(entry);
    }
  } else {
    for (const std::string& selected : selected_collectors) {
      const auto it = std::find_if(collectors_.begin(), collectors_.end(),
                                   [&](const CollectorPtr& entry) {
                                     return entry != nullptr && entry->name() == selected;
                                   });
      if (it == collectors_.end()) {
        result.errors.push_back("unknown collector: " + selected);
        continue;
      }
      run_one(*it);
    }
  }

  normalize_fact_layer(result.facts);
  result.validation_errors = validate_fact_layer(result.facts);
  result.json = facts_to_json(result.facts);
  return result;
}

}  // namespace hwpersonal
