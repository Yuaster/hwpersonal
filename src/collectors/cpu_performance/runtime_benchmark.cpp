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
#include <map>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

#include "hwpersonal/platform/linux/affinity.hpp"
#include "hwpersonal/platform/linux/numa.hpp"
#include "hwpersonal/platform/linux/sysfs.hpp"
#include "hwpersonal/utils/json_helpers.hpp"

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

template <typename Workload>
std::optional<double> measure_parallel_ops_per_second(
    const std::vector<int>& cpus,
    double ops_per_iteration,
    Workload workload) {
  if (cpus.empty()) return std::nullopt;
  const int count = static_cast<int>(cpus.size());
  std::atomic<int> ready{0};
  std::atomic<bool> start{false};
  std::atomic<bool> failed{false};
  std::vector<uint64_t> iterations(static_cast<size_t>(count), 0);

  auto worker = [&](int index) {
    if (!pin_current_thread(cpus[static_cast<size_t>(index)])) {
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
    iterations[static_cast<size_t>(index)] = workload();
  };

  std::vector<std::thread> threads;
  threads.reserve(static_cast<size_t>(count));
  try {
    for (int i = 0; i < count; ++i) {
      threads.emplace_back(worker, i);
    }
  } catch (...) {
    failed.store(true, std::memory_order_release);
    start.store(true, std::memory_order_release);
    for (auto& thread : threads) {
      if (thread.joinable()) thread.join();
    }
    return std::nullopt;
  }

  while (ready.load(std::memory_order_acquire) < count &&
         !failed.load(std::memory_order_acquire)) {
    std::this_thread::yield();
  }
  if (failed.load(std::memory_order_acquire)) {
    start.store(true, std::memory_order_release);
    for (auto& thread : threads) thread.join();
    return std::nullopt;
  }
  const auto wall_start = Clock::now();
  start.store(true, std::memory_order_release);
  for (auto& thread : threads) thread.join();
  if (failed.load(std::memory_order_acquire)) return std::nullopt;
  const double elapsed_s =
      std::chrono::duration<double>(Clock::now() - wall_start).count();
  if (elapsed_s <= 0.0) return std::nullopt;
  uint64_t total_iterations = 0;
  for (uint64_t value : iterations) total_iterations += value;
  if (total_iterations == 0) return std::nullopt;
  return static_cast<double>(total_iterations) * ops_per_iteration / elapsed_s / 1e9;
}

std::optional<double> measure_gflops_fp64(const std::vector<int>& cpus,
                                          double target_ms) {
  return measure_parallel_ops_per_second(
      cpus, 8.0 * 2.0, [target_ms]() -> uint64_t {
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
        (void)sink;
        return iterations;
      });
}

std::optional<double> measure_gflops_fp32(const std::vector<int>& cpus,
                                          double target_ms) {
  return measure_parallel_ops_per_second(
      cpus, 16.0 * 2.0, [target_ms]() -> uint64_t {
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
        (void)sink;
        return iterations;
      });
}

std::optional<double> measure_gops_int64(const std::vector<int>& cpus,
                                         double target_ms) {
  return measure_parallel_ops_per_second(
      cpus, 8.0 * 2.0, [target_ms]() -> uint64_t {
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
        (void)sink;
        return iterations;
      });
}

struct PhysicalCoreGroup {
  int package = -1;
  int die = -1;
  int core = -1;
  std::vector<int> cpus;
};

struct MultithreadTopology {
  std::vector<int> ordered_cpus;
  std::vector<int> physical_core_cpus;
  std::vector<std::vector<int>> cores;
  std::map<int, int> cpu_to_core_index;
  std::map<int, int> cpu_to_package;
  std::map<int, int> cpu_to_numa_node;
  std::vector<int> packages;
  std::vector<int> numa_nodes;
  int max_threads_per_core = 0;
};

MultithreadTopology build_multithread_topology(const std::vector<int>& allowed,
                                              const std::string& placement) {
  MultithreadTopology topo;
  if (allowed.empty()) return topo;

  const auto entries = platform::linux::read_cpu_topology();
  std::map<int, const platform::linux::CpuTopologyEntry*> by_cpu;
  for (const auto& entry : entries) {
    by_cpu[entry.cpu] = &entry;
  }
  const std::set<int> allowed_set(allowed.begin(), allowed.end());
  using GroupKey = std::tuple<int, int, int, int>;
  std::map<GroupKey, PhysicalCoreGroup> grouped;
  for (int cpu : allowed) {
    const auto it = by_cpu.find(cpu);
    if (it != by_cpu.end()) {
      const auto& entry = *it->second;
      const GroupKey key{entry.package >= 0 ? entry.package : std::numeric_limits<int>::max(),
                         entry.die >= 0 ? entry.die : std::numeric_limits<int>::max(),
                         entry.core >= 0 ? entry.core : std::numeric_limits<int>::max(),
                         entry.core >= 0 ? -1 : entry.cpu};
      auto& group = grouped[key];
      group.package = entry.package;
      group.die = entry.die;
      group.core = entry.core;
      group.cpus.push_back(cpu);
    } else {
      const GroupKey key{std::numeric_limits<int>::max(),
                         std::numeric_limits<int>::max(),
                         std::numeric_limits<int>::max(), cpu};
      auto& group = grouped[key];
      group.cpus.push_back(cpu);
    }
  }

  for (auto& [key, group] : grouped) {
    (void)key;
    std::sort(group.cpus.begin(), group.cpus.end());
    group.cpus.erase(std::unique(group.cpus.begin(), group.cpus.end()), group.cpus.end());
    const int core_index = static_cast<int>(topo.cores.size());
    topo.max_threads_per_core =
        std::max(topo.max_threads_per_core, static_cast<int>(group.cpus.size()));
    topo.physical_core_cpus.push_back(group.cpus.front());
    for (int cpu : group.cpus) {
      topo.cpu_to_core_index[cpu] = core_index;
      if (group.package >= 0) topo.cpu_to_package[cpu] = group.package;
    }
    topo.cores.push_back(group.cpus);
  }

  if (placement == "allowed_order") {
    topo.ordered_cpus = allowed;
  } else {
    for (size_t rank = 0;; ++rank) {
      bool added = false;
      for (const auto& group : grouped) {
        const auto& cpus = group.second.cpus;
        if (rank < cpus.size()) {
          topo.ordered_cpus.push_back(cpus[rank]);
          added = true;
        }
      }
      if (!added) break;
    }
  }

  std::set<int> package_set;
  for (const auto& [cpu, package] : topo.cpu_to_package) {
    (void)cpu;
    package_set.insert(package);
  }
  topo.packages.assign(package_set.begin(), package_set.end());

  const auto nodes = platform::linux::read_numa_nodes();
  std::set<int> numa_set;
  for (const auto& node : nodes) {
    for (int cpu : node.cpus) {
      if (allowed_set.find(cpu) == allowed_set.end()) continue;
      topo.cpu_to_numa_node[cpu] = node.node;
      numa_set.insert(node.node);
    }
  }
  topo.numa_nodes.assign(numa_set.begin(), numa_set.end());
  return topo;
}

JsonValue placement_row(const MultithreadTopology& topo,
                        const std::vector<int>& selected) {
  std::set<int> core_indices;
  std::set<int> packages;
  std::set<int> nodes;
  for (int cpu : selected) {
    if (const auto it = topo.cpu_to_core_index.find(cpu);
        it != topo.cpu_to_core_index.end()) {
      core_indices.insert(it->second);
    }
    if (const auto it = topo.cpu_to_package.find(cpu); it != topo.cpu_to_package.end()) {
      packages.insert(it->second);
    }
    if (const auto it = topo.cpu_to_numa_node.find(cpu);
        it != topo.cpu_to_numa_node.end()) {
      nodes.insert(it->second);
    }
  }
  JsonValue row = JsonValue::object();
  row["cpus"] = int_vector_to_json(selected);
  row["physical_cores_used"] = static_cast<int>(core_indices.size());
  row["smt_siblings_used"] = core_indices.size() < selected.size();
  row["packages"] = int_vector_to_json(std::vector<int>(packages.begin(), packages.end()));
  row["numa_nodes"] = int_vector_to_json(std::vector<int>(nodes.begin(), nodes.end()));
  return row;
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
  const bool need_mt_fp64 = config.enabled(collector, "multithread_gflops_fp64");
  const bool need_mt_fp32 = config.enabled(collector, "multithread_gflops_fp32");
  const bool need_mt_int64 = config.enabled(collector, "multithread_gops_int64");
  const bool need_mt_summary = config.enabled(collector, "multithread_scaling_summary");
  const bool need_mt_context =
      config.enabled(collector, "multithread_measurement_context");
  const bool need_mt_placement =
      config.enabled(collector, "multithread_placement");
  const bool need_mt_smt = config.enabled(collector, "multithread_smt_scaling");
  const bool need_multithread = need_mt_fp64 || need_mt_fp32 || need_mt_int64 ||
                                need_mt_summary || need_mt_context ||
                                need_mt_placement || need_mt_smt;
  const bool need_cache_latency = config.enabled(collector, "cache_latency_ns");
  const bool need_cache_read = config.enabled(collector, "cache_read_bandwidth_gbps");
  const bool need_cache_write = config.enabled(collector, "cache_write_bandwidth_gbps");
  const bool need_core_to_core = config.enabled(collector, "core_to_core_latency_ns") ||
                                 config.enabled(collector, "core_to_core_latency_summary");

  if (need_fp64) {
    const auto value = worker_cpu ? measure_gflops_fp64({*worker_cpu}, 6.0)
                                  : std::nullopt;
    add_optional_number_fact(facts, collector, "sustained_gflops_fp64", value, "gflops",
                             "microbenchmark:fp64-mul-add");
  }
  if (need_fp32) {
    const auto value = worker_cpu ? measure_gflops_fp32({*worker_cpu}, 6.0)
                                  : std::nullopt;
    add_optional_number_fact(facts, collector, "sustained_gflops_fp32", value, "gflops",
                             "microbenchmark:fp32-mul-add");
  }
  if (need_int64) {
    const auto value = worker_cpu ? measure_gops_int64({*worker_cpu}, 6.0)
                                  : std::nullopt;
    add_optional_number_fact(facts, collector, "sustained_gops_int64", value, "gops",
                             "microbenchmark:int64-mul-add");
  }

  if (need_multithread) {
    std::vector<int> requested_counts = context.multithread_thread_counts;
    std::sort(requested_counts.begin(), requested_counts.end());
    requested_counts.erase(
        std::unique(requested_counts.begin(), requested_counts.end()),
        requested_counts.end());
    const std::string placement_policy =
        context.multithread_placement.empty() ? "core_first"
                                              : context.multithread_placement;
    const auto topo = build_multithread_topology(allowed, placement_policy);
    std::vector<int> tested_counts;
    for (int count : requested_counts) {
      if (count < 1 || static_cast<size_t>(count) > topo.ordered_cpus.size()) continue;
      tested_counts.push_back(count);
    }

    if (need_mt_context) {
      const char* source =
          "runtime,config/performance.json,sysfs:/sys/devices/system/cpu/cpu*/topology";
      if (allowed.empty()) {
        add_fact(facts, collector, "multithread_measurement_context", nullptr, "table",
                 FactStatus::NotAvailable, source);
      } else {
        JsonValue context_fact = JsonValue::object();
        context_fact["duration_ms"] = context.multithread_duration_ms;
        context_fact["placement"] = placement_policy;
        context_fact["requested_thread_counts"] = int_vector_to_json(requested_counts);
        context_fact["tested_thread_counts"] = int_vector_to_json(tested_counts);
        context_fact["allowed_logical_cpus"] = static_cast<int>(allowed.size());
        context_fact["allowed_physical_cores"] =
            static_cast<int>(topo.physical_core_cpus.size());
        context_fact["max_threads_per_core"] = topo.max_threads_per_core;
        context_fact["smt_available"] =
            allowed.size() > topo.physical_core_cpus.size();
        context_fact["allowed_package_count"] =
            static_cast<int>(topo.packages.size());
        context_fact["allowed_numa_node_count"] =
            static_cast<int>(topo.numa_nodes.size());
        add_fact(facts, collector, "multithread_measurement_context",
                 std::move(context_fact), "table", FactStatus::Ok, source);
      }
    }

    if (need_mt_placement) {
      const char* source =
          "sched_getaffinity(0),sysfs:/sys/devices/system/cpu/cpu*/topology,"
          "sysfs:/sys/devices/system/node/node*/cpulist";
      JsonValue placements = JsonValue::object();
      for (int count : tested_counts) {
        const std::vector<int> selected(topo.ordered_cpus.begin(),
                                        topo.ordered_cpus.begin() + count);
        placements[std::to_string(count)] = placement_row(topo, selected);
      }
      if (!placements.empty()) {
        add_fact(facts, collector, "multithread_placement", std::move(placements),
                 "table", FactStatus::Ok, source);
      } else {
        add_fact(facts, collector, "multithread_placement", nullptr, "table",
                 FactStatus::NotAvailable, source);
      }
    }

    JsonValue fp64_table = JsonValue::object();
    JsonValue fp32_table = JsonValue::object();
    JsonValue int64_table = JsonValue::object();
    for (int count : tested_counts) {
      const std::vector<int> cpus(topo.ordered_cpus.begin(),
                                  topo.ordered_cpus.begin() + count);
      const std::string key = std::to_string(count);
      if (need_mt_fp64 || need_mt_summary) {
        if (const auto value = measure_gflops_fp64(cpus, context.multithread_duration_ms)) {
          fp64_table[key] = *value;
        }
      }
      if (need_mt_fp32 || need_mt_summary) {
        if (const auto value = measure_gflops_fp32(cpus, context.multithread_duration_ms)) {
          fp32_table[key] = *value;
        }
      }
      if (need_mt_int64 || need_mt_summary) {
        if (const auto value = measure_gops_int64(cpus, context.multithread_duration_ms)) {
          int64_table[key] = *value;
        }
      }
    }
    auto add_table_fact = [&](const char* metric, const JsonValue& table,
                              const char* unit, const char* source) {
      if (!config.enabled(collector, metric)) return;
      if (!table.empty()) {
        add_fact(facts, collector, metric, table, unit, FactStatus::Ok, source);
      } else {
        add_fact(facts, collector, metric, nullptr, unit, FactStatus::NotAvailable,
                 source);
      }
    };
    add_table_fact("multithread_gflops_fp64", fp64_table, "gflops",
                   "microbenchmark:multithread-fp64-mul-add");
    add_table_fact("multithread_gflops_fp32", fp32_table, "gflops",
                   "microbenchmark:multithread-fp32-mul-add");
    add_table_fact("multithread_gops_int64", int64_table, "gops",
                   "microbenchmark:multithread-int64-mul-add");

    if (need_mt_summary) {
      JsonValue summary = JsonValue::object();
      auto add_summary = [&](const char* name, const JsonValue& table,
                             const char* peak_key) {
        if (!table.is_object() || table.empty()) return;
        double base = 0.0;
        double peak = 0.0;
        int peak_threads = 0;
        std::vector<int> numeric_counts;
        if (const auto it = table.find("1"); it != table.end() && it->is_number()) {
          base = it->get<double>();
        }
        for (auto it = table.begin(); it != table.end(); ++it) {
          if (!it.value().is_number()) continue;
          try {
            const int count = std::stoi(it.key());
            numeric_counts.push_back(count);
            const double value = it.value().get<double>();
            if (value > peak) {
              peak = value;
              peak_threads = count;
            }
          } catch (...) {
            continue;
          }
        }
        if (peak <= 0.0 || peak_threads <= 0) return;
        std::sort(numeric_counts.begin(), numeric_counts.end());
        JsonValue thread_counts = JsonValue::array();
        for (int count : numeric_counts) thread_counts.push_back(count);
        JsonValue entry = JsonValue::object();
        entry["thread_counts"] = std::move(thread_counts);
        entry["peak_threads"] = peak_threads;
        entry[peak_key] = peak;
        if (base > 0.0) {
          entry["speedup_vs_1_thread"] = peak / base;
          entry["parallel_efficiency"] = (peak / base) / static_cast<double>(peak_threads);
        }
        summary[name] = std::move(entry);
      };
      add_summary("fp64", fp64_table, "peak_gflops");
      add_summary("fp32", fp32_table, "peak_gflops");
      add_summary("int64", int64_table, "peak_gops");
      if (!summary.empty()) {
        add_fact(facts, collector, "multithread_scaling_summary", std::move(summary),
                 "table", FactStatus::Ok, "microbenchmark:multithread-scaling");
      } else {
        add_fact(facts, collector, "multithread_scaling_summary", nullptr, "table",
                 FactStatus::NotAvailable, "microbenchmark:multithread-scaling");
      }
    }

    if (need_mt_smt) {
      const char* source = "microbenchmark:multithread-smt-scaling";
      const bool smt_applicable =
          !topo.physical_core_cpus.empty() &&
          topo.ordered_cpus.size() > topo.physical_core_cpus.size();
      if (!smt_applicable) {
        add_fact(facts, collector, "multithread_smt_scaling", nullptr, "table",
                 FactStatus::NotAvailable, source);
      } else {
        JsonValue smt = JsonValue::object();
        auto add_smt_precision = [&](const char* name, const char* suffix,
                                     auto measure) {
          const auto physical_only =
              measure(topo.physical_core_cpus, context.multithread_duration_ms);
          const auto all_logical =
              measure(topo.ordered_cpus, context.multithread_duration_ms);
          if (!physical_only || !all_logical || *physical_only <= 0.0) return;
          JsonValue entry = JsonValue::object();
          entry["physical_only_threads"] =
              static_cast<int>(topo.physical_core_cpus.size());
          entry[std::string("physical_only_") + suffix] = *physical_only;
          entry["all_logical_threads"] =
              static_cast<int>(topo.ordered_cpus.size());
          entry[std::string("all_logical_") + suffix] = *all_logical;
          const double gain = *all_logical / *physical_only;
          entry["smt_gain_ratio"] = gain;
          entry["smt_efficiency"] =
              gain / (static_cast<double>(topo.ordered_cpus.size()) /
                      static_cast<double>(topo.physical_core_cpus.size()));
          smt[name] = std::move(entry);
        };
        add_smt_precision("fp64", "gflops",
                          [](const std::vector<int>& cpus, double duration_ms) {
                            return measure_gflops_fp64(cpus, duration_ms);
                          });
        add_smt_precision("fp32", "gflops",
                          [](const std::vector<int>& cpus, double duration_ms) {
                            return measure_gflops_fp32(cpus, duration_ms);
                          });
        add_smt_precision("int64", "gops",
                          [](const std::vector<int>& cpus, double duration_ms) {
                            return measure_gops_int64(cpus, duration_ms);
                          });
        if (!smt.empty()) {
          add_fact(facts, collector, "multithread_smt_scaling", std::move(smt),
                   "table", FactStatus::Ok, source);
        } else {
          add_fact(facts, collector, "multithread_smt_scaling", nullptr, "table",
                   FactStatus::NotAvailable, source);
        }
      }
    }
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
