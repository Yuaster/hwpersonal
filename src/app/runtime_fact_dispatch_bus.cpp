#include "hwpersonal/runtime_dispatch.hpp"

#include <algorithm>
#include <exception>
#include <memory>
#include <utility>

#include "hwpersonal/normalize.hpp"
#include "hwpersonal/platform/linux_capabilities.hpp"
#include "hwpersonal/utils/collector_helpers.hpp"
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

  platform::RuntimeSampleMask sample_sources = 0;
  if (selected_collectors.empty()) {
    for (const auto& entry : collectors_) {
      if (entry != nullptr && config_.collector_enabled(entry->name())) {
        sample_sources |= entry->sample_sources();
      }
    }
  } else {
    for (const std::string& selected : selected_collectors) {
      const auto it = std::find_if(collectors_.begin(), collectors_.end(),
                                   [&](const RuntimeCollectorPtr& entry) {
                                     return entry != nullptr && entry->name() == selected;
                                   });
      if (it != collectors_.end() && config_.collector_enabled((*it)->name())) {
        sample_sources |= (*it)->sample_sources();
      }
    }
  }
  context.sample_cache = std::make_shared<platform::RuntimeSampleCache>(
      options.sample_window_ms, sample_sources);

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
