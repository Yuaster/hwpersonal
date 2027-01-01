#pragma once

#include <optional>
#include <string>
#include <vector>

#include "hwpersonal/config.hpp"
#include "hwpersonal/fact.hpp"
#include "hwpersonal/registry.hpp"
#include "hwpersonal/runtime_collectors.hpp"

namespace hwpersonal {

struct RuntimeDispatchOptions {
  std::string mode = "request";
  long long sample_window_ms = 100;
  int core_to_core_max_cpus = 16;
  std::vector<int> multithread_thread_counts = {1, 2, 4, 8, 16};
  int multithread_duration_ms = 10;
  std::string multithread_placement = "core_first";
  std::string disk_benchmark_directory = "/var/tmp";
  long long disk_benchmark_file_size_bytes = 16LL * 1024LL * 1024LL;
  int disk_benchmark_duration_ms = 200;
  bool disk_benchmark_allow_write = false;
  long long memory_benchmark_working_set_bytes = 64LL * 1024LL * 1024LL;
  int memory_benchmark_duration_ms = 200;
  std::vector<int> memory_benchmark_thread_counts = {1, 2, 4, 8, 16};
};

// Independent wrapper for a dynamic CPU fact snapshot. Unlike the static
// FactLayer JSON, it carries runtime collection metadata (mode and sampling
// window) around the facts projection.
struct RuntimeFactSnapshot {
  std::string version = "0.1";
  std::string observed_at;
  std::string mode = "request";
  long long sample_window_ms = 100;
  FactLayer facts;
  std::string json;
};

struct RuntimeDispatchResult {
  RuntimeFactSnapshot snapshot;
  std::vector<std::string> scheduled_collectors;
  std::vector<std::string> skipped_collectors;
  std::vector<std::string> errors;
  std::vector<std::string> validation_errors;
};

std::string runtime_snapshot_to_json(const RuntimeFactSnapshot& snapshot);

bool save_runtime_snapshot_file(const RuntimeFactSnapshot& snapshot,
                                const std::string& path,
                                std::string* error = nullptr);
std::optional<RuntimeFactSnapshot> load_runtime_snapshot_file(
    const std::string& path, std::string* error = nullptr);

// Independent fact-layer dispatch bus for CPU runtime metrics (current
// frequency/governor, cgroup quota/PSI, utilization/steal, isolation, and
// cgroup-visible CPU resources). It is intentionally separate from the static
// FactDispatchBus and produces its own FactLayer/JSON snapshot.
class RuntimeFactDispatchBus {
 public:
  explicit RuntimeFactDispatchBus(
      CollectionConfig config,
      std::vector<RuntimeCollectorPtr> collectors = registered_runtime_collectors());

  const CollectionConfig& config() const { return config_; }
  bool is_collector_enabled(const std::string& collector) const;

  // selected_collectors empty means dispatch all registered runtime collectors.
  RuntimeDispatchResult dispatch(const RuntimeDispatchOptions& options = {},
                                 const std::vector<std::string>& selected_collectors = {}) const;

 private:
  CollectionConfig config_;
  std::vector<RuntimeCollectorPtr> collectors_;
};

}  // namespace hwpersonal
