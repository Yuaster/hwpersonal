#include "hwpersonal/config.hpp"

#include <fstream>
#include <utility>

#include <nlohmann/json.hpp>

namespace hwpersonal {

bool CollectionConfig::fail(std::string message) {
  last_error_ = std::move(message);
  return false;
}

bool CollectionConfig::load(const std::string& path) {
  last_error_.clear();
  std::ifstream in(path);
  if (!in) {
    return fail("cannot open config file: " + path);
  }

  nlohmann::json root;
  try {
    in >> root;
  } catch (const nlohmann::json::exception& ex) {
    return fail(std::string("invalid JSON in ") + path + ": " + ex.what());
  }
  if (!root.is_object()) {
    return fail("config root must be a JSON object");
  }

  for (auto it = root.begin(); it != root.end(); ++it) {
    if (it.key() != "version" && it.key() != "default_enabled" && it.key() != "collectors") {
      return fail("unknown top-level config key: " + it.key());
    }
  }

  if (const auto it = root.find("version"); it != root.end()) {
    if (!it->is_string()) {
      return fail("config 'version' must be a string");
    }
  }

  bool default_enabled = true;
  if (const auto it = root.find("default_enabled"); it != root.end()) {
    if (!it->is_boolean()) {
      return fail("config 'default_enabled' must be a boolean");
    }
    default_enabled = it->get<bool>();
  }

  std::map<std::string, std::map<std::string, bool>> collectors;
  if (const auto it = root.find("collectors"); it != root.end()) {
    if (!it->is_object()) {
      return fail("config 'collectors' must be an object");
    }
    for (auto collector_it = it->begin(); collector_it != it->end(); ++collector_it) {
      if (!collector_it.value().is_object()) {
        return fail("collector '" + collector_it.key() + "' must be an object");
      }
      std::map<std::string, bool> metrics;
      for (auto metric_it = collector_it.value().begin();
           metric_it != collector_it.value().end(); ++metric_it) {
        if (!metric_it.value().is_boolean()) {
          return fail("collector '" + collector_it.key() + "' metric '" +
                      metric_it.key() + "' must be a boolean");
        }
        metrics[metric_it.key()] = metric_it.value().get<bool>();
      }
      collectors[collector_it.key()] = std::move(metrics);
    }
  }

  default_enabled_ = default_enabled;
  collectors_ = std::move(collectors);
  return true;
}

bool CollectionConfig::enabled(const std::string& collector, const std::string& metric) const {
  const auto collector_it = collectors_.find(collector);
  if (collector_it == collectors_.end()) {
    return default_enabled_;
  }
  const auto metric_it = collector_it->second.find(metric);
  if (metric_it == collector_it->second.end()) {
    return default_enabled_;
  }
  return metric_it->second;
}

bool CollectionConfig::collector_enabled(const std::string& collector) const {
  const auto collector_it = collectors_.find(collector);
  if (collector_it == collectors_.end()) {
    return default_enabled_;
  }
  if (collector_it->second.empty()) {
    return default_enabled_;
  }
  for (const auto& [metric, enabled] : collector_it->second) {
    (void)metric;
    if (enabled) {
      return true;
    }
  }
  return false;
}

bool PerformanceConfig::fail(std::string message) {
  last_error_ = std::move(message);
  return false;
}

bool PerformanceConfig::load(const std::string& path) {
  last_error_.clear();
  std::ifstream in(path);
  if (!in) {
    return fail("cannot open performance config file: " + path);
  }

  nlohmann::json root;
  try {
    in >> root;
  } catch (const nlohmann::json::exception& ex) {
    return fail(std::string("invalid JSON in ") + path + ": " + ex.what());
  }
  if (!root.is_object()) {
    return fail("performance config root must be a JSON object");
  }
  for (auto it = root.begin(); it != root.end(); ++it) {
    if (it.key() != "version" && it.key() != "core_to_core_latency") {
      return fail("unknown top-level performance config key: " + it.key());
    }
  }
  if (const auto it = root.find("version"); it != root.end() && !it->is_string()) {
    return fail("performance config 'version' must be a string");
  }

  int max_cpus = 16;
  if (const auto it = root.find("core_to_core_latency"); it != root.end()) {
    if (!it->is_object()) {
      return fail("performance config 'core_to_core_latency' must be an object");
    }
    for (auto field = it->begin(); field != it->end(); ++field) {
      if (field.key() != "max_cpus") {
        return fail("unknown core_to_core_latency config key: " + field.key());
      }
    }
    if (const auto max_it = it->find("max_cpus"); max_it != it->end()) {
      if (!max_it->is_number_integer()) {
        return fail("core_to_core_latency.max_cpus must be an integer");
      }
      max_cpus = max_it->get<int>();
      if (max_cpus < 2) {
        return fail("core_to_core_latency.max_cpus must be >= 2");
      }
    }
  }

  core_to_core_max_cpus_ = max_cpus;
  return true;
}

}  // namespace hwpersonal
