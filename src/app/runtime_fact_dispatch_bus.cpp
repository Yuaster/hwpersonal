#include "hwpersonal/runtime_dispatch.hpp"

#include <algorithm>
#include <exception>
#include <memory>
#include <utility>

#include "hwpersonal/normalize.hpp"
#include "hwpersonal/persistence.hpp"
#include "hwpersonal/platform/linux/runtime.hpp"
#include "hwpersonal/utils/collector_helpers.hpp"
#include "hwpersonal/utils/file_io.hpp"
#include "hwpersonal/validate.hpp"

namespace hwpersonal {

RuntimeFactDispatchBus::RuntimeFactDispatchBus(
    CollectionConfig config,
    std::vector<RuntimeCollectorPtr> collectors)
    : config_(std::move(config)), collectors_(std::move(collectors)) {}

bool RuntimeFactDispatchBus::is_collector_enabled(const std::string& collector) const {
  return collector_helpers::is_registered(collectors_, collector) &&
         config_.collector_enabled(collector);
}

std::string runtime_snapshot_to_json(const RuntimeFactSnapshot& snapshot) {
  const std::string observed_at =
      snapshot.observed_at.empty() ? utc_timestamp_now() : snapshot.observed_at;
  JsonValue root = JsonValue::object();
  root["version"] = snapshot.version;
  root["mode"] = snapshot.mode;
  root["sample_window_ms"] = snapshot.sample_window_ms;
  root["observed_at"] = observed_at;
  root["facts"] =
      fact_layer_to_json_facts(snapshot.facts, observed_at);
  return root.dump(2) + "\n";
}

bool save_runtime_snapshot_file(const RuntimeFactSnapshot& snapshot,
                                const std::string& path,
                                std::string* error) {
  return utils::write_text_file(path, runtime_snapshot_to_json(snapshot),
                                "runtime snapshot file", error);
}

std::optional<RuntimeFactSnapshot> load_runtime_snapshot_file(
    const std::string& path, std::string* error) {
  const auto root = utils::read_json_file(path, "runtime snapshot file", error);
  if (!root) {
    return std::nullopt;
  }
  if (!root->is_object()) {
    if (error != nullptr) *error = "runtime snapshot root must be an object: " + path;
    return std::nullopt;
  }
  const auto version_it = root->find("version");
  const auto mode_it = root->find("mode");
  const auto window_it = root->find("sample_window_ms");
  const auto observed_it = root->find("observed_at");
  const auto facts_it = root->find("facts");
  if (version_it == root->end() || !version_it->is_string() ||
      mode_it == root->end() || !mode_it->is_string() ||
      window_it == root->end() || !window_it->is_number_integer() ||
      window_it->get<long long>() < 0 ||
      observed_it == root->end() || !observed_it->is_string() ||
      facts_it == root->end() || !facts_it->is_object()) {
    if (error != nullptr) {
      *error = "runtime snapshot requires version/mode/observed_at strings, "
               "non-negative sample_window_ms and object facts: " + path;
    }
    return std::nullopt;
  }
  auto facts = parse_facts_object(*facts_it, version_it->get<std::string>(),
                                  observed_it->get<std::string>(), error);
  if (!facts) {
    return std::nullopt;
  }
  RuntimeFactSnapshot snapshot;
  snapshot.version = version_it->get<std::string>();
  snapshot.mode = mode_it->get<std::string>();
  snapshot.sample_window_ms = window_it->get<long long>();
  snapshot.observed_at = observed_it->get<std::string>();
  snapshot.facts = std::move(*facts);
  snapshot.json = runtime_snapshot_to_json(snapshot);
  return snapshot;
}

RuntimeDispatchResult RuntimeFactDispatchBus::dispatch(
    const RuntimeDispatchOptions& options,
    const std::vector<std::string>& selected_collectors) const {
  RuntimeDispatchResult result;
  result.snapshot.version = "0.1";
  result.snapshot.observed_at = utc_timestamp_now();
  result.snapshot.mode = options.mode;
  result.snapshot.sample_window_ms = options.sample_window_ms;
  result.snapshot.facts.version = result.snapshot.version;
  result.snapshot.facts.observed_at = result.snapshot.observed_at;

  RuntimeCollectionContext context;
  context.mode = options.mode;
  context.sample_window_ms = options.sample_window_ms;
  context.core_to_core_max_cpus = options.core_to_core_max_cpus;
  context.multithread_thread_counts = options.multithread_thread_counts;
  context.multithread_duration_ms = options.multithread_duration_ms;
  context.multithread_placement = options.multithread_placement;
  context.disk_benchmark_directory = options.disk_benchmark_directory;
  context.disk_benchmark_file_size_bytes = options.disk_benchmark_file_size_bytes;
  context.disk_benchmark_duration_ms = options.disk_benchmark_duration_ms;
  context.disk_benchmark_allow_write = options.disk_benchmark_allow_write;
  context.memory_benchmark_working_set_bytes =
      options.memory_benchmark_working_set_bytes;
  context.memory_benchmark_duration_ms = options.memory_benchmark_duration_ms;
  context.memory_benchmark_thread_counts = options.memory_benchmark_thread_counts;
  context.sample_cache =
      std::make_shared<platform::linux::RuntimeSampleCache>(options.sample_window_ms);

  auto run_one = [&](const RuntimeCollectorPtr& entry) {
    if (entry == nullptr) {
      result.errors.push_back("null runtime collector object");
      return;
    }
    const std::string collector_name = entry->name();
    if (!config_.collector_enabled(collector_name)) {
      result.skipped_collectors.push_back(collector_name);
      return;
    }

    result.scheduled_collectors.push_back(collector_name);
    try {
      collector_helpers::append_filtered_facts(
          result.snapshot.facts, entry->run(config_, context), config_);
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
                                   [&](const RuntimeCollectorPtr& entry) {
                                     return entry != nullptr && entry->name() == selected;
                                   });
      if (it == collectors_.end()) {
        result.errors.push_back("unknown runtime collector: " + selected);
        continue;
      }
      run_one(*it);
    }
  }

  normalize_fact_layer(result.snapshot.facts);
  result.snapshot.observed_at = result.snapshot.facts.observed_at;
  result.validation_errors = validate_fact_layer(result.snapshot.facts);
  result.snapshot.json = runtime_snapshot_to_json(result.snapshot);
  return result;
}

}  // namespace hwpersonal
