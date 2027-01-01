#include "hwpersonal/config.hpp"

#include <algorithm>
#include <fstream>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace hwpersonal {
namespace {

bool valid_comment(const nlohmann::json& value, std::string* error) {
  if (value.is_string()) return true;
  if (value.is_array()) {
    for (const auto& item : value) {
      if (!item.is_string()) {
        if (error != nullptr) *error = "'_comment' array entries must be strings";
        return false;
      }
    }
    return true;
  }
  if (error != nullptr) *error = "'_comment' must be a string or an array of strings";
  return false;
}

}  // namespace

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
    if (it.key() == "_comment") {
      std::string error;
      if (!valid_comment(it.value(), &error)) return fail("config " + error);
      continue;
    }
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
    if (it.key() == "_comment") {
      std::string error;
      if (!valid_comment(it.value(), &error)) {
        return fail("performance config " + error);
      }
      continue;
    }
    if (it.key() != "version" && it.key() != "core_to_core_latency" &&
        it.key() != "multithread" && it.key() != "disk_benchmark" &&
        it.key() != "memory_benchmark") {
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

  std::vector<int> thread_counts = {1, 2, 4, 8, 16};
  int duration_ms = 10;
  std::string placement = "core_first";
  if (const auto it = root.find("multithread"); it != root.end()) {
    if (!it->is_object()) {
      return fail("performance config 'multithread' must be an object");
    }
    for (auto field = it->begin(); field != it->end(); ++field) {
      if (field.key() != "thread_counts" && field.key() != "duration_ms" &&
          field.key() != "placement") {
        return fail("unknown multithread config key: " + field.key());
      }
    }
    if (const auto counts_it = it->find("thread_counts"); counts_it != it->end()) {
      if (!counts_it->is_array() || counts_it->empty()) {
        return fail("multithread.thread_counts must be a non-empty array");
      }
      thread_counts.clear();
      for (const auto& count : *counts_it) {
        if (!count.is_number_integer() || count.get<int>() < 1) {
          return fail("multithread.thread_counts entries must be integers >= 1");
        }
        thread_counts.push_back(count.get<int>());
      }
      std::sort(thread_counts.begin(), thread_counts.end());
      thread_counts.erase(std::unique(thread_counts.begin(), thread_counts.end()),
                          thread_counts.end());
    }
    if (const auto duration_it = it->find("duration_ms"); duration_it != it->end()) {
      if (!duration_it->is_number_integer() || duration_it->get<int>() < 1) {
        return fail("multithread.duration_ms must be an integer >= 1");
      }
      duration_ms = duration_it->get<int>();
    }
    if (const auto placement_it = it->find("placement"); placement_it != it->end()) {
      if (!placement_it->is_string()) {
        return fail("multithread.placement must be a string");
      }
      placement = placement_it->get<std::string>();
      if (placement != "core_first" && placement != "allowed_order") {
        return fail("multithread.placement must be 'core_first' or 'allowed_order'");
      }
    }
  }

  std::string disk_directory = "/var/tmp";
  long long disk_file_size = 16LL * 1024LL * 1024LL;
  int disk_duration_ms = 200;
  bool disk_allow_write = false;
  if (const auto it = root.find("disk_benchmark"); it != root.end()) {
    if (!it->is_object()) {
      return fail("performance config 'disk_benchmark' must be an object");
    }
    for (auto field = it->begin(); field != it->end(); ++field) {
      if (field.key() != "directory" && field.key() != "file_size_bytes" &&
          field.key() != "duration_ms" && field.key() != "allow_write") {
        return fail("unknown disk_benchmark config key: " + field.key());
      }
    }
    if (const auto dir_it = it->find("directory"); dir_it != it->end()) {
      if (!dir_it->is_string() || dir_it->get<std::string>().empty()) {
        return fail("disk_benchmark.directory must be a non-empty string");
      }
      disk_directory = dir_it->get<std::string>();
    }
    if (const auto size_it = it->find("file_size_bytes"); size_it != it->end()) {
      if (!size_it->is_number_integer() || size_it->get<long long>() < 4096) {
        return fail("disk_benchmark.file_size_bytes must be an integer >= 4096");
      }
      disk_file_size = size_it->get<long long>();
    }
    if (const auto duration_it = it->find("duration_ms"); duration_it != it->end()) {
      if (!duration_it->is_number_integer() || duration_it->get<int>() < 1) {
        return fail("disk_benchmark.duration_ms must be an integer >= 1");
      }
      disk_duration_ms = duration_it->get<int>();
    }
    if (const auto write_it = it->find("allow_write"); write_it != it->end()) {
      if (!write_it->is_boolean()) {
        return fail("disk_benchmark.allow_write must be a boolean");
      }
      disk_allow_write = write_it->get<bool>();
    }
  }

  long long memory_working_set = 64LL * 1024LL * 1024LL;
  int memory_duration_ms = 200;
  std::vector<int> memory_thread_counts = {1, 2, 4, 8, 16};
  if (const auto it = root.find("memory_benchmark"); it != root.end()) {
    if (!it->is_object()) {
      return fail("performance config 'memory_benchmark' must be an object");
    }
    for (auto field = it->begin(); field != it->end(); ++field) {
      if (field.key() != "working_set_bytes" && field.key() != "duration_ms" &&
          field.key() != "thread_counts") {
        return fail("unknown memory_benchmark config key: " + field.key());
      }
    }
    if (const auto ws_it = it->find("working_set_bytes"); ws_it != it->end()) {
      if (!ws_it->is_number_integer() || ws_it->get<long long>() < 4096) {
        return fail("memory_benchmark.working_set_bytes must be an integer >= 4096");
      }
      memory_working_set = ws_it->get<long long>();
    }
    if (const auto duration_it = it->find("duration_ms"); duration_it != it->end()) {
      if (!duration_it->is_number_integer() || duration_it->get<int>() < 1) {
        return fail("memory_benchmark.duration_ms must be an integer >= 1");
      }
      memory_duration_ms = duration_it->get<int>();
    }
    if (const auto counts_it = it->find("thread_counts"); counts_it != it->end()) {
      if (!counts_it->is_array() || counts_it->empty()) {
        return fail("memory_benchmark.thread_counts must be a non-empty array");
      }
      memory_thread_counts.clear();
      for (const auto& count : *counts_it) {
        if (!count.is_number_integer() || count.get<int>() < 1) {
          return fail("memory_benchmark.thread_counts entries must be integers >= 1");
        }
        memory_thread_counts.push_back(count.get<int>());
      }
      std::sort(memory_thread_counts.begin(), memory_thread_counts.end());
      memory_thread_counts.erase(
          std::unique(memory_thread_counts.begin(), memory_thread_counts.end()),
          memory_thread_counts.end());
    }
  }

  core_to_core_max_cpus_ = max_cpus;
  multithread_thread_counts_ = std::move(thread_counts);
  multithread_duration_ms_ = duration_ms;
  multithread_placement_ = std::move(placement);
  disk_benchmark_directory_ = std::move(disk_directory);
  disk_benchmark_file_size_bytes_ = disk_file_size;
  disk_benchmark_duration_ms_ = disk_duration_ms;
  disk_benchmark_allow_write_ = disk_allow_write;
  memory_benchmark_working_set_bytes_ = memory_working_set;
  memory_benchmark_duration_ms_ = memory_duration_ms;
  memory_benchmark_thread_counts_ = std::move(memory_thread_counts);
  return true;
}

}  // namespace hwpersonal
