#include <cstdio>
#include "test_paths.hpp"
#include <fstream>
#include <string>
#include <vector>

#include "hwpersonal/config.hpp"
#include "hwpersonal/platform/api.hpp"

namespace {

bool write_file(const std::string& path, const std::string& content) {
  std::ofstream out(path);
  if (!out) {
    return false;
  }
  out << content;
  return out.good();
}

}  // namespace

int main() {
  using hwpersonal::CollectionConfig;
  using hwpersonal::platform::parse_cpu_list;
  using hwpersonal::platform::parse_size_bytes;

  if (parse_cpu_list("0-3,8,10-11") != std::vector<int>({0, 1, 2, 3, 8, 10, 11})) {
    return 1;
  }
  if (parse_cpu_list(" 0 , 2-4 ") != std::vector<int>({0, 2, 3, 4})) {
    return 2;
  }
  if (parse_cpu_list("") != std::vector<int>{}) {
    return 3;
  }
  if (parse_size_bytes("48K") != 49152 || parse_size_bytes("512K") != 524288 ||
      parse_size_bytes("12M") != 12582912) {
    return 4;
  }

  const std::string cpumask_path = temp_test_path("hwpersonal_cpumask_test");
  if (!write_file(cpumask_path, "00000000,0000003f\n")) {
    return 5;
  }
  if (hwpersonal::platform::read_path_as_cpumask(cpumask_path) !=
      std::vector<int>({0, 1, 2, 3, 4, 5})) {
    return 6;
  }
  std::remove(cpumask_path.c_str());

  const std::string config_path = temp_test_path("hwpersonal_config_parse_test.json");
  if (!write_file(config_path, R"({
    "_comment": ["配置说明", "应被解析器忽略"],
    "version": "0.1",
    "default_enabled": true,
    "collectors": {
      "cpu_arch": { "bit_width": false, "endianness": true },
      "cpu_cores": { "physical_cores": false, "logical_cpus": false }
    }
  })")) {
    return 7;
  }

  CollectionConfig config;
  if (!config.load(config_path)) {
    return 8;
  }
  if (config.last_error().size() != 0) {
    return 9;
  }
  if (config.enabled("cpu_arch", "bit_width") || !config.enabled("cpu_arch", "endianness")) {
    return 10;
  }
  if (config.collector_enabled("cpu_cores")) {
    return 11;
  }
  if (!config.enabled("unknown_collector", "unknown_metric")) {
    return 12;
  }

  if (!write_file(config_path, R"({"collectors":{"cpu_arch":{"bit_width":"yes"}}})")) {
    return 13;
  }
  if (config.load(config_path) || config.last_error().empty()) {
    return 14;
  }

  if (!write_file(config_path, R"({"version":"0.1","collectors":{},"extra":true})")) {
    return 15;
  }
  if (config.load(config_path) || config.last_error().find("unknown top-level") ==
                                      std::string::npos) {
    return 16;
  }

  const std::string performance_path = temp_test_path("hwpersonal_performance_config_test.json");
  if (!write_file(performance_path,
                  R"({"_comment":"性能配置说明","version":"0.1","core_to_core_latency":{"max_cpus":8}})")) {
    return 17;
  }
  hwpersonal::PerformanceConfig performance;
  if (!performance.load(performance_path) ||
      performance.core_to_core_max_cpus() != 8) {
    return 18;
  }
  if (!write_file(performance_path,
                  R"({"core_to_core_latency":{"max_cpus":1}})")) {
    return 19;
  }
  if (performance.load(performance_path)) {
    return 20;
  }
  if (!write_file(performance_path, R"({"unknown_key":true})")) {
    return 21;
  }
  if (performance.load(performance_path)) {
    return 22;
  }
  if (!write_file(performance_path,
                  R"({"version":"0.1","core_to_core_latency":{"max_cpus":8},"multithread":{"thread_counts":[4,1,2,2],"duration_ms":25,"placement":"allowed_order"}})")) {
    return 23;
  }
  if (!performance.load(performance_path) ||
      performance.multithread_thread_counts() != std::vector<int>({1, 2, 4}) ||
      performance.multithread_duration_ms() != 25 ||
      performance.multithread_placement() != "allowed_order") {
    return 24;
  }
  if (!write_file(performance_path,
                  R"({"multithread":{"placement":"invalid"}})")) {
    return 27;
  }
  if (performance.load(performance_path)) {
    return 28;
  }
  if (!write_file(performance_path,
                  R"({"multithread":{"thread_counts":[0,2],"duration_ms":10}})")) {
    return 25;
  }
  if (performance.load(performance_path)) {
    return 26;
  }
  if (!write_file(performance_path,
                  R"({"disk_benchmark":{"directory":"/var/tmp","file_size_bytes":8192,"duration_ms":50,"allow_write":true}})")) {
    return 29;
  }
  if (!performance.load(performance_path) ||
      performance.disk_benchmark_directory() != "/var/tmp" ||
      performance.disk_benchmark_file_size_bytes() != 8192 ||
      performance.disk_benchmark_duration_ms() != 50 ||
      !performance.disk_benchmark_allow_write()) {
    return 30;
  }
  if (!write_file(performance_path,
                  R"({"disk_benchmark":{"file_size_bytes":1024}})")) {
    return 31;
  }
  if (performance.load(performance_path)) {
    return 32;
  }
  if (!write_file(performance_path,
                  R"({"memory_benchmark":{"working_set_bytes":1048576,"duration_ms":50,"thread_counts":[4,1,2,2]}})")) {
    return 33;
  }
  if (!performance.load(performance_path) ||
      performance.memory_benchmark_working_set_bytes() != 1048576 ||
      performance.memory_benchmark_duration_ms() != 50 ||
      performance.memory_benchmark_thread_counts() != std::vector<int>({1, 2, 4})) {
    return 34;
  }
  if (!write_file(performance_path,
                  R"({"memory_benchmark":{"working_set_bytes":1024}})")) {
    return 35;
  }
  if (performance.load(performance_path)) {
    return 36;
  }
  std::remove(performance_path.c_str());

  std::remove(config_path.c_str());
  return 0;
}
