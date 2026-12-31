#pragma once

#include <map>
#include <string>
#include <vector>

namespace hwpersonal {

class CollectionConfig {
 public:
  bool load(const std::string& path);
  bool enabled(const std::string& collector, const std::string& metric) const;
  bool collector_enabled(const std::string& collector) const;
  bool default_enabled() const { return default_enabled_; }
  const std::map<std::string, std::map<std::string, bool>>& collectors() const {
    return collectors_;
  }
  const std::string& last_error() const { return last_error_; }

 private:
  bool fail(std::string message);

  bool default_enabled_ = true;
  std::map<std::string, std::map<std::string, bool>> collectors_;
  std::string last_error_;
};

class PerformanceConfig {
 public:
  bool load(const std::string& path);
  int core_to_core_max_cpus() const { return core_to_core_max_cpus_; }
  const std::vector<int>& multithread_thread_counts() const {
    return multithread_thread_counts_;
  }
  int multithread_duration_ms() const { return multithread_duration_ms_; }
  const std::string& multithread_placement() const { return multithread_placement_; }
  const std::string& disk_benchmark_directory() const {
    return disk_benchmark_directory_;
  }
  long long disk_benchmark_file_size_bytes() const {
    return disk_benchmark_file_size_bytes_;
  }
  int disk_benchmark_duration_ms() const { return disk_benchmark_duration_ms_; }
  bool disk_benchmark_allow_write() const { return disk_benchmark_allow_write_; }
  long long memory_benchmark_working_set_bytes() const {
    return memory_benchmark_working_set_bytes_;
  }
  int memory_benchmark_duration_ms() const { return memory_benchmark_duration_ms_; }
  const std::vector<int>& memory_benchmark_thread_counts() const {
    return memory_benchmark_thread_counts_;
  }
  const std::string& last_error() const { return last_error_; }

 private:
  bool fail(std::string message);

  int core_to_core_max_cpus_ = 16;
  std::vector<int> multithread_thread_counts_ = {1, 2, 4, 8, 16};
  int multithread_duration_ms_ = 10;
  std::string multithread_placement_ = "core_first";
  std::string disk_benchmark_directory_ = "/var/tmp";
  long long disk_benchmark_file_size_bytes_ = 16LL * 1024LL * 1024LL;
  int disk_benchmark_duration_ms_ = 200;
  bool disk_benchmark_allow_write_ = false;
  long long memory_benchmark_working_set_bytes_ = 64LL * 1024LL * 1024LL;
  int memory_benchmark_duration_ms_ = 200;
  std::vector<int> memory_benchmark_thread_counts_ = {1, 2, 4, 8, 16};
  std::string last_error_;
};

}  // namespace hwpersonal
