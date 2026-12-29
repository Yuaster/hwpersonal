#include "hwpersonal/traits_parts.hpp"
#include "hwpersonal/utils/traits_helpers.hpp"

namespace hwpersonal::traits {

void append_cpu_performance_runtime(const FactLayer& facts, JsonValue& out) {
  JsonValue performance = JsonValue::object();
  traits_helpers::copy_trait_fields(
      facts, performance, "cpu_performance_runtime",
      {"sustained_gflops_fp64", "sustained_gflops_fp32", "sustained_gops_int64",
       "multithread_gflops_fp64", "multithread_gflops_fp32",
       "multithread_gops_int64", "multithread_scaling_summary",
       "multithread_measurement_context", "multithread_placement",
       "multithread_smt_scaling",
       "cache_latency_ns", "cache_read_bandwidth_gbps", "cache_write_bandwidth_gbps",
       "core_to_core_latency_ns", "core_to_core_latency_summary"});
  if (!performance.empty()) {
    out["cpu_performance_runtime"] = std::move(performance);
  }
}

}  // namespace hwpersonal::traits
