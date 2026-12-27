/*
 * CPU performance microbenchmark collector. Measures portable sustained
 * compute throughput, cache read/write bandwidth and pointer-chase latency,
 * and cache-line ping-pong core-to-core latency. The core-to-core method is
 * inspired by the cache-line ping-pong approach used by
 * KCORES/core-to-core-latency-plus (no upstream source code is copied here).
 */

#include "hwpersonal/runtime_collectors.hpp"

#include <sched.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "hwpersonal/platform/linux/affinity.hpp"
#include "hwpersonal/platform/linux/sysfs.hpp"

namespace hwpersonal {
namespace {

using Clock = std::chrono::steady_clock;

bool pin_current_thread(int cpu) {
#if defined(__linux__)
  if (cpu < 0) return false;
  const int ncpus = cpu + 1;
  const size_t setsize = CPU_ALLOC_SIZE(ncpus);
  cpu_set_t* set = CPU_ALLOC(ncpus);
  if (set == nullptr) return false;
  CPU_ZERO_S(setsize, set);
  CPU_SET_S(cpu, setsize, set);
  const int rc = sched_setaffinity(0, setsize, set);
  CPU_FREE(set);
  return rc == 0;
#else
  (void)cpu;
  return false;
#endif
}

template <typename Fn>
bool run_on_cpu(int cpu, Fn&& fn) {
  bool pinned = false;
  try {
    std::thread worker([&]() {
      pinned = pin_current_thread(cpu);
      if (pinned) fn();
    });
    worker.join();
  } catch (...) {
    return false;
  }
  return pinned;
}

std::optional<double> measure_gflops_fp64(int cpu, double target_ms) {
  std::optional<double> result;
  const bool ok = run_on_cpu(cpu, [&]() {
    const auto start = Clock::now();
    const auto end = start + std::chrono::duration_cast<Clock::duration>(
                                  std::chrono::duration<double, std::milli>(target_ms));
    alignas(32) double values[8] = {1.0, 1.1, 1.2, 1.3, 1.4, 1.5, 1.6, 1.7};
    volatile double sink = 0.0;
    uint64_t iterations = 0;
    while (Clock::now() < end) {
      for (int rep = 0; rep < 128; ++rep) {
        for (int i = 0; i < 8; ++i) {
          values[i] = values[i] * 1.0000000001 + 0.0000001;
        }
      }
      iterations += 128;
      double sum = 0.0;
      for (int i = 0; i < 8; ++i) sum += values[i];
      sink = sum;
    }
    const double elapsed_s =
        std::chrono::duration<double>(Clock::now() - start).count();
    (void)sink;
    if (elapsed_s <= 0.0 || iterations == 0) return;
    const double ops = static_cast<double>(iterations) * 8.0 * 2.0;
    result = ops / elapsed_s / 1e9;
  });
  if (!ok) return std::nullopt;
  return result;
}

std::optional<double> measure_gflops_fp32(int cpu, double target_ms) {
  std::optional<double> result;
  const bool ok = run_on_cpu(cpu, [&]() {
    const auto start = Clock::now();
    const auto end = start + std::chrono::duration_cast<Clock::duration>(
                                  std::chrono::duration<double, std::milli>(target_ms));
    alignas(32) float values[16] = {1.0f, 1.1f, 1.2f, 1.3f, 1.4f, 1.5f, 1.6f, 1.7f,
                                    1.8f, 1.9f, 2.0f, 2.1f, 2.2f, 2.3f, 2.4f, 2.5f};
    volatile float sink = 0.0f;
    uint64_t iterations = 0;
    while (Clock::now() < end) {
      for (int rep = 0; rep < 128; ++rep) {
        for (int i = 0; i < 16; ++i) {
          values[i] = values[i] * 1.0000001f + 0.0000001f;
        }
      }
      iterations += 128;
      float sum = 0.0f;
      for (int i = 0; i < 16; ++i) sum += values[i];
      sink = sum;
    }
    const double elapsed_s =
        std::chrono::duration<double>(Clock::now() - start).count();
    (void)sink;
    if (elapsed_s <= 0.0 || iterations == 0) return;
    const double ops = static_cast<double>(iterations) * 16.0 * 2.0;
    result = ops / elapsed_s / 1e9;
  });
  if (!ok) return std::nullopt;
  return result;
}

std::optional<double> measure_gops_int64(int cpu, double target_ms) {
  std::optional<double> result;
  const bool ok = run_on_cpu(cpu, [&]() {
    const auto start = Clock::now();
    const auto end = start + std::chrono::duration_cast<Clock::duration>(
                                  std::chrono::duration<double, std::milli>(target_ms));
    alignas(32) uint64_t values[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    volatile uint64_t sink = 0;
    uint64_t iterations = 0;
    while (Clock::now() < end) {
      for (int rep = 0; rep < 128; ++rep) {
        for (int i = 0; i < 8; ++i) {
          values[i] = values[i] * 6364136223846793005ULL + 1442695040888963407ULL;
        }
      }
      iterations += 128;
      uint64_t sum = 0;
      for (int i = 0; i < 8; ++i) sum += values[i];
      sink = sum;
    }
    const double elapsed_s =
        std::chrono::duration<double>(Clock::now() - start).count();
    (void)sink;
    if (elapsed_s <= 0.0 || iterations == 0) return;
    const double ops = static_cast<double>(iterations) * 8.0 * 2.0;
    result = ops / elapsed_s / 1e9;
  });
  if (!ok) return std::nullopt;
  return result;
}

struct CacheTarget {
  std::string name;
  size_t bytes = 0;
};

std::vector<CacheTarget> cache_targets() {
  std::vector<CacheTarget> targets;
  const auto caches = platform::linux::read_cache_instances();
  for (int level = 1; level <= 3; ++level) {
    const platform::linux::CacheInstance* chosen = nullptr;
    for (const auto& cache : caches) {
      if (cache.level != level || cache.size_bytes <= 0) continue;
      if (level == 1 && cache.type == "Data") {
        chosen = &cache;
        break;
      }
      if (chosen == nullptr) chosen = &cache;
    }
    if (chosen == nullptr) continue;
    const size_t bytes = static_cast<size_t>(
        std::min<long long>(chosen->size_bytes, 64LL * 1024LL * 1024LL));
    if (bytes < 4096) continue;
    CacheTarget target;
    target.name = "l" + std::to_string(level);
    target.bytes = bytes;
    targets.push_back(std::move(target));
  }
  return targets;
}

std::optional<double> measure_cache_latency_ns(int cpu, size_t bytes) {
  size_t elements = 1;
  while (elements * 2 <= bytes / sizeof(uint32_t)) elements *= 2;
  if (elements < 256) return std::nullopt;
  std::vector<uint32_t> next(elements);
  const uint32_t mask = static_cast<uint32_t>(elements - 1);
  for (size_t i = 0; i < elements; ++i) {
    next[i] = static_cast<uint32_t>((i * 2654435761ULL + 12345ULL) & mask);
  }
  std::optional<double> result;
  const bool ok = run_on_cpu(cpu, [&]() {
    const auto start = Clock::now();
    const auto end = start + std::chrono::milliseconds(4);
    uint32_t index = 0;
    volatile uint32_t sink = 0;
    uint64_t hops = 0;
    while (Clock::now() < end) {
      for (int rep = 0; rep < 256; ++rep) {
        index = next[index];
      }
      hops += 256;
      sink = index;
    }
    const double elapsed_ns =
        std::chrono::duration<double, std::nano>(Clock::now() - start).count();
    (void)sink;
    if (hops == 0 || elapsed_ns <= 0.0) return;
    result = elapsed_ns / static_cast<double>(hops);
  });
  if (!ok) return std::nullopt;
  return result;
}

std::optional<double> measure_cache_read_gbps(int cpu, size_t bytes) {
  const size_t elements = std::max<size_t>(1, bytes / sizeof(uint64_t));
  std::vector<uint64_t> data(elements);
  for (size_t i = 0; i < elements; ++i) data[i] = i;
  std::optional<double> result;
  const bool ok = run_on_cpu(cpu, [&]() {
    const auto start = Clock::now();
    const auto end = start + std::chrono::milliseconds(4);
    uint64_t passes = 0;
    uint64_t sum = 0;
    while (Clock::now() < end) {
      for (size_t i = 0; i < elements; ++i) sum += data[i];
      ++passes;
    }
    const double elapsed_s =
        std::chrono::duration<double>(Clock::now() - start).count();
    volatile uint64_t sink = sum;
    (void)sink;
    if (passes == 0 || elapsed_s <= 0.0) return;
    const double read_bytes = static_cast<double>(passes) *
                              static_cast<double>(elements * sizeof(uint64_t));
    result = read_bytes / elapsed_s / 1e9;
  });
  if (!ok) return std::nullopt;
  return result;
}

std::optional<double> measure_cache_write_gbps(int cpu, size_t bytes) {
  const size_t elements = std::max<size_t>(1, bytes / sizeof(uint64_t));
  std::vector<uint64_t> data(elements, 0);
  std::optional<double> result;
  const bool ok = run_on_cpu(cpu, [&]() {
    volatile uint64_t* target = data.data();
    const auto start = Clock::now();
    const auto end = start + std::chrono::milliseconds(4);
    uint64_t passes = 0;
    while (Clock::now() < end) {
      for (size_t i = 0; i < elements; ++i) target[i] = i;
      ++passes;
    }
    const double elapsed_s =
        std::chrono::duration<double>(Clock::now() - start).count();
    if (passes == 0 || elapsed_s <= 0.0) return;
    const double written_bytes = static_cast<double>(passes) *
                                 static_cast<double>(elements * sizeof(uint64_t));
    result = written_bytes / elapsed_s / 1e9;
  });
  if (!ok) return std::nullopt;
  return result;
}

std::optional<double> measure_core_to_core_ns(int cpu_a, int cpu_b) {
  constexpr int kIterations = 2000;
  struct alignas(64) AlignedAtomic {
    std::atomic<uint64_t> value{0};
  };
  AlignedAtomic ping;
  AlignedAtomic pong;
  std::atomic<int> ready{0};
  std::atomic<bool> start{false};
  std::atomic<bool> failed{false};
  std::atomic<uint64_t> elapsed_ns{0};

  auto first = [&]() {
    if (!pin_current_thread(cpu_a)) {
      failed.store(true, std::memory_order_release);
      ready.fetch_add(1, std::memory_order_acq_rel);
      return;
    }
    ready.fetch_add(1, std::memory_order_acq_rel);
    while (!start.load(std::memory_order_acquire) &&
           !failed.load(std::memory_order_acquire)) {
      std::this_thread::yield();
    }
    if (failed.load(std::memory_order_acquire)) return;
    const auto begin = Clock::now();
    ping.value.store(1, std::memory_order_release);
    for (int i = 0; i < kIterations; ++i) {
      while (pong.value.load(std::memory_order_acquire) !=
             static_cast<uint64_t>(i + 1)) {
        if (failed.load(std::memory_order_acquire)) return;
        std::this_thread::yield();
      }
      if (i + 1 < kIterations) {
        ping.value.store(static_cast<uint64_t>(i + 2), std::memory_order_release);
      }
    }
    elapsed_ns.store(
        static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - begin)
                .count()),
        std::memory_order_release);
  };

  auto second = [&]() {
    if (!pin_current_thread(cpu_b)) {
      failed.store(true, std::memory_order_release);
      ready.fetch_add(1, std::memory_order_acq_rel);
      return;
    }
    ready.fetch_add(1, std::memory_order_acq_rel);
    while (!start.load(std::memory_order_acquire) &&
           !failed.load(std::memory_order_acquire)) {
      std::this_thread::yield();
    }
    if (failed.load(std::memory_order_acquire)) return;
    for (int i = 0; i < kIterations; ++i) {
      while (ping.value.load(std::memory_order_acquire) !=
             static_cast<uint64_t>(i + 1)) {
        if (failed.load(std::memory_order_acquire)) return;
        std::this_thread::yield();
      }
      pong.value.store(static_cast<uint64_t>(i + 1), std::memory_order_release);
    }
  };

  try {
    std::thread t1(first);
    std::thread t2(second);
    while (ready.load(std::memory_order_acquire) < 2 &&
           !failed.load(std::memory_order_acquire)) {
      std::this_thread::yield();
    }
    start.store(true, std::memory_order_release);
    t1.join();
    t2.join();
  } catch (...) {
    return std::nullopt;
  }
  if (failed.load(std::memory_order_acquire)) return std::nullopt;
  const uint64_t ns = elapsed_ns.load(std::memory_order_acquire);
  if (ns == 0) return std::nullopt;
  // Each iteration is one round trip (A->B->A); report one-way latency.
  return static_cast<double>(ns) / (2.0 * static_cast<double>(kIterations));
}

void add_optional_number_fact(FactList& facts,
                              const std::string& collector,
                              const char* metric,
                              const std::optional<double>& value,
                              const char* unit,
                              const char* source) {
  if (value && std::isfinite(*value)) {
    add_fact(facts, collector, metric, *value, unit, FactStatus::Ok, source);
  } else {
    add_fact(facts, collector, metric, nullptr, unit, FactStatus::NotAvailable,
             source);
  }
}

}  // namespace

CpuPerformanceRuntimeCollector::CpuPerformanceRuntimeCollector()
    : RuntimeCollectorBase("cpu_performance_runtime") {}

FactList CpuPerformanceRuntimeCollector::run(
    const CollectionConfig& config,
    const RuntimeCollectionContext& context) const {
  FactList facts;
  const std::string collector = "cpu_performance_runtime";
  const auto allowed = platform::linux::read_allowed_cpus();
  const std::optional<int> worker_cpu =
      allowed.empty() ? std::nullopt : std::optional<int>(allowed.front());

  const bool need_fp64 = config.enabled(collector, "sustained_gflops_fp64");
  const bool need_fp32 = config.enabled(collector, "sustained_gflops_fp32");
  const bool need_int64 = config.enabled(collector, "sustained_gops_int64");
  const bool need_cache_latency = config.enabled(collector, "cache_latency_ns");
  const bool need_cache_read = config.enabled(collector, "cache_read_bandwidth_gbps");
  const bool need_cache_write = config.enabled(collector, "cache_write_bandwidth_gbps");
  const bool need_core_to_core = config.enabled(collector, "core_to_core_latency_ns") ||
                                 config.enabled(collector, "core_to_core_latency_summary");

  if (need_fp64) {
    const auto value = worker_cpu ? measure_gflops_fp64(*worker_cpu, 6.0)
                                  : std::nullopt;
    add_optional_number_fact(facts, collector, "sustained_gflops_fp64", value, "gflops",
                             "microbenchmark:fp64-mul-add");
  }
  if (need_fp32) {
    const auto value = worker_cpu ? measure_gflops_fp32(*worker_cpu, 6.0)
                                  : std::nullopt;
    add_optional_number_fact(facts, collector, "sustained_gflops_fp32", value, "gflops",
                             "microbenchmark:fp32-mul-add");
  }
  if (need_int64) {
    const auto value = worker_cpu ? measure_gops_int64(*worker_cpu, 6.0)
                                  : std::nullopt;
    add_optional_number_fact(facts, collector, "sustained_gops_int64", value, "gops",
                             "microbenchmark:int64-mul-add");
  }

  if (need_cache_latency || need_cache_read || need_cache_write) {
    const auto targets = cache_targets();
    JsonValue latency = JsonValue::object();
    JsonValue read_gbps = JsonValue::object();
    JsonValue write_gbps = JsonValue::object();
    if (worker_cpu) {
      for (const auto& target : targets) {
        if (need_cache_latency) {
          if (const auto value = measure_cache_latency_ns(*worker_cpu, target.bytes)) {
            latency[target.name] = *value;
          }
        }
        if (need_cache_read) {
          if (const auto value = measure_cache_read_gbps(*worker_cpu, target.bytes)) {
            read_gbps[target.name] = *value;
          }
        }
        if (need_cache_write) {
          if (const auto value = measure_cache_write_gbps(*worker_cpu, target.bytes)) {
            write_gbps[target.name] = *value;
          }
        }
      }
    }
    if (need_cache_latency) {
      if (!latency.empty()) {
        add_fact(facts, collector, "cache_latency_ns", std::move(latency), "ns",
                 FactStatus::Ok, "microbenchmark:pointer-chase");
      } else {
        add_fact(facts, collector, "cache_latency_ns", nullptr, "ns",
                 FactStatus::NotAvailable, "microbenchmark:pointer-chase");
      }
    }
    if (need_cache_read) {
      if (!read_gbps.empty()) {
        add_fact(facts, collector, "cache_read_bandwidth_gbps", std::move(read_gbps),
                 "GBps", FactStatus::Ok, "microbenchmark:sequential-read");
      } else {
        add_fact(facts, collector, "cache_read_bandwidth_gbps", nullptr, "GBps",
                 FactStatus::NotAvailable, "microbenchmark:sequential-read");
      }
    }
    if (need_cache_write) {
      if (!write_gbps.empty()) {
        add_fact(facts, collector, "cache_write_bandwidth_gbps", std::move(write_gbps),
                 "GBps", FactStatus::Ok, "microbenchmark:sequential-write");
      } else {
        add_fact(facts, collector, "cache_write_bandwidth_gbps", nullptr, "GBps",
                 FactStatus::NotAvailable, "microbenchmark:sequential-write");
      }
    }
  }

  if (need_core_to_core) {
    std::vector<int> cpus = allowed;
    const size_t max_cpus = context.core_to_core_max_cpus > 0
                                ? static_cast<size_t>(context.core_to_core_max_cpus)
                                : allowed.size();
    if (cpus.size() > max_cpus) cpus.resize(max_cpus);
    JsonValue pairs = JsonValue::object();
    double minimum = std::numeric_limits<double>::max();
    double maximum = -std::numeric_limits<double>::max();
    double sum = 0.0;
    int pair_count = 0;
    for (size_t i = 0; i < cpus.size(); ++i) {
      for (size_t j = i + 1; j < cpus.size(); ++j) {
        if (const auto value = measure_core_to_core_ns(cpus[i], cpus[j])) {
          pairs["cpu" + std::to_string(cpus[i]) + ":cpu" + std::to_string(cpus[j])] =
              *value;
          minimum = std::min(minimum, *value);
          maximum = std::max(maximum, *value);
          sum += *value;
          ++pair_count;
        }
      }
    }
    if (config.enabled(collector, "core_to_core_latency_ns")) {
      if (!pairs.empty()) {
        add_fact(facts, collector, "core_to_core_latency_ns", std::move(pairs), "ns",
                 FactStatus::Ok, "microbenchmark:cache-line-ping-pong");
      } else {
        add_fact(facts, collector, "core_to_core_latency_ns", nullptr, "ns",
                 FactStatus::NotAvailable, "microbenchmark:cache-line-ping-pong");
      }
    }
    if (config.enabled(collector, "core_to_core_latency_summary")) {
      if (pair_count > 0) {
        JsonValue summary = JsonValue::object();
        summary["cpu_count"] = static_cast<int>(cpus.size());
        summary["pair_count"] = pair_count;
        summary["min_ns"] = minimum;
        summary["max_ns"] = maximum;
        summary["avg_ns"] = sum / static_cast<double>(pair_count);
        add_fact(facts, collector, "core_to_core_latency_summary",
                 std::move(summary), "table", FactStatus::Ok,
                 "microbenchmark:cache-line-ping-pong");
      } else {
        add_fact(facts, collector, "core_to_core_latency_summary", nullptr, "table",
                 FactStatus::NotAvailable, "microbenchmark:cache-line-ping-pong");
      }
    }
  }

  return facts;
}

}  // namespace hwpersonal
