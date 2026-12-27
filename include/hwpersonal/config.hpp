#pragma once

#include <map>
#include <string>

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
  const std::string& last_error() const { return last_error_; }

 private:
  bool fail(std::string message);

  int core_to_core_max_cpus_ = 16;
  std::string last_error_;
};

}  // namespace hwpersonal
