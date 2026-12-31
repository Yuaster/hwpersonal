/*
 * Optional memory bandwidth/latency microbenchmark. Kernel shapes
 * (read, copy, triad, pointer chase) follow the STREAM benchmark concept and
 * common NUMA bandwidth tests; no STREAM or LIKWID source code is copied.
 * Disabled by default in config/metrics.json.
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
#include "hwpersonal/platform/linux/memory.hpp"
#include "hwpersonal/platform/linux/numa.hpp"
#include "hwpersonal/platform/linux/pmu.hpp"
#include "hwpersonal/platform/linux/sysfs.hpp"

namespace hwpersonal {
namespace {

using Clock = std::chrono::steady_clock;

std::vector<int> order_cpus_core_first(const std::vector<int>& allowed) {
  if (allowed.empty()) return {};
  const auto entries = platform::linux::read_cpu_topology();
  std::map<int, const platform::linux::CpuTopologyEntry*> by_cpu;
  for (const auto& entry : entries) by_cpu[entry.cpu] = &entry;
  using Key = std::tuple<int, int, int, int>;
  std::map<Key, std::vector<int>> groups;
  for (int cpu : allowed) {
    const auto it = by_cpu.find(cpu);
    if (it != by_cpu.end()) {
      const auto& entry = *it->second;
      const Key key{entry.package >= 0 ? entry.package : std::numeric_limits<int>::max(),
                    entry.die >= 0 ? entry.die : std::numeric_limits<int>::max(),
                    entry.core >= 0 ? entry.core : std::numeric_limits<int>::max(),
                    entry.core >= 0 ? -1 : entry.cpu};
      groups[key].push_back(cpu);
    } else {
      const Key key{std::numeric_limits<int>::max(),
                    std::numeric_limits<int>::max(),
                    std::numeric_limits<int>::max(), cpu};
      groups[key].push_back(cpu);
    }
  }
  std::vector<int> ordered;
  for (auto& [key, cpus] : groups) {
    (void)key;
    std::sort(cpus.begin(), cpus.end());
    cpus.erase(std::unique(cpus.begin(), cpus.end()), cpus.end());
  }
  for (size_t rank = 0;; ++rank) {
    bool added = false;
    for (const auto& [key, cpus] : groups) {
      (void)key;
      if (rank < cpus.size()) {
        ordered.push_back(cpus[rank]);
        added = true;
      }
    }
    if (!added) break;
  }
  return ordered;
}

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

struct StreamStats {
  double mbps = 0.0;
  double stddev_mbps = 0.0;
  uint64_t passes = 0;
};

StreamStats run_single_stream_stats(const std::vector<uint64_t>& a,
                                    std::vector<uint64_t>& b,
                                    std::vector<uint64_t>& c,
                                    int kind,
                                    double duration_ms) {
  StreamStats stats;
  const auto start = Clock::now();
  const auto end = start + std::chrono::duration_cast<Clock::duration>(
                              std::chrono::duration<double, std::milli>(duration_ms));
  const size_t n = a.size();
  volatile uint64_t sink = 0;
  uint64_t passes = 0;
  double mean_pass = 0.0;
  double m2 = 0.0;
  uint64_t samples = 0;
  const double arrays = (kind == 0) ? 1.0 : (kind == 1 || kind == 2) ? 2.0 : 3.0;
  while (Clock::now() < end) {
    const auto pass_start = Clock::now();
    uint64_t sum = 0;
    if (kind == 0) {
      for (size_t i = 0; i < n; ++i) sum += a[i];
      sink = sum;
    } else if (kind == 1) {
      for (size_t i = 0; i < n; ++i) b[i] = i + static_cast<uint64_t>(passes);
      sink = b[n / 2];
    } else if (kind == 2) {
      for (size_t i = 0; i < n; ++i) c[i] = a[i];
      sink = c[n / 2];
    } else {
      for (size_t i = 0; i < n; ++i) c[i] = a[i] + b[i];
      sink = c[n / 2];
    }
    const double pass_s = std::chrono::duration<double>(Clock::now() - pass_start).count();
    if (pass_s > 0.0) {
      const double pass_mbps = static_cast<double>(n) * sizeof(uint64_t) * arrays /
                               pass_s / 1e6;
      ++samples;
      const double delta = pass_mbps - mean_pass;
      mean_pass += delta / static_cast<double>(samples);
      m2 += delta * (pass_mbps - mean_pass);
    }
    ++passes;
  }
  const double elapsed_s = std::chrono::duration<double>(Clock::now() - start).count();
  if (sink == 0xFFFFFFFFFFFFFFFFULL) return stats;
  if (elapsed_s <= 0.0 || passes == 0) return stats;
  const double bytes = static_cast<double>(passes) * static_cast<double>(n) *
                       sizeof(uint64_t) * arrays;
  stats.mbps = bytes / elapsed_s / 1e6;
  stats.passes = passes;
  if (samples > 1) {
    stats.stddev_mbps = std::sqrt(m2 / static_cast<double>(samples - 1));
  }
  return stats;
}

double run_single_stream(const std::vector<uint64_t>& a,
                         std::vector<uint64_t>& b,
                         std::vector<uint64_t>& c,
                         int kind,
                         double duration_ms) {
  return run_single_stream_stats(a, b, c, kind, duration_ms).mbps;
}

double measure_parallel_stream(const std::vector<uint64_t>& a,
                               std::vector<uint64_t>& b,
                               std::vector<uint64_t>& c,
                               int kind,
                               const std::vector<int>& cpus,
                               double duration_ms) {
  if (cpus.empty() || a.empty()) return 0.0;
  const int count = static_cast<int>(cpus.size());
  std::atomic<int> ready{0};
  std::atomic<bool> start{false};
  std::atomic<bool> failed{false};
  std::vector<uint64_t> sums(static_cast<size_t>(count), 0);
  std::vector<uint64_t> passes(static_cast<size_t>(count), 0);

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
    const size_t begin = a.size() * static_cast<size_t>(index) /
                         static_cast<size_t>(count);
    const size_t end = a.size() * static_cast<size_t>(index + 1) /
                       static_cast<size_t>(count);
    const auto wall_start = Clock::now();
    const auto deadline = wall_start + std::chrono::duration_cast<Clock::duration>(
                                           std::chrono::duration<double, std::milli>(duration_ms));
    volatile uint64_t sink = 0;
    uint64_t local_passes = 0;
    while (Clock::now() < deadline) {
      uint64_t sum = 0;
      if (kind == 0) {
        for (size_t i = begin; i < end; ++i) sum += a[i];
        sink = sum;
      } else if (kind == 1) {
        for (size_t i = begin; i < end; ++i) {
          b[i] = i + local_passes;
        }
        sink = b[begin];
      } else if (kind == 2) {
        for (size_t i = begin; i < end; ++i) c[i] = a[i];
        sink = c[begin];
      } else {
        for (size_t i = begin; i < end; ++i) c[i] = a[i] + b[i];
        sink = c[begin];
      }
      ++local_passes;
    }
    sums[static_cast<size_t>(index)] = sink;
    passes[static_cast<size_t>(index)] = local_passes;
  };

  std::vector<std::thread> threads;
  threads.reserve(static_cast<size_t>(count));
  try {
    for (int i = 0; i < count; ++i) threads.emplace_back(worker, i);
  } catch (...) {
    failed.store(true, std::memory_order_release);
    start.store(true, std::memory_order_release);
    for (auto& t : threads) {
      if (t.joinable()) t.join();
    }
    return 0.0;
  }
  while (ready.load(std::memory_order_acquire) < count &&
         !failed.load(std::memory_order_acquire)) {
    std::this_thread::yield();
  }
  if (failed.load(std::memory_order_acquire)) {
    start.store(true, std::memory_order_release);
    for (auto& t : threads) t.join();
    return 0.0;
  }
  const auto wall_start = Clock::now();
  start.store(true, std::memory_order_release);
  for (auto& t : threads) t.join();
  if (failed.load(std::memory_order_acquire)) return 0.0;
  const double elapsed_s = std::chrono::duration<double>(Clock::now() - wall_start).count();
  if (elapsed_s <= 0.0) return 0.0;
  double total_bytes = 0.0;
  for (int i = 0; i < count; ++i) {
    const size_t begin = a.size() * static_cast<size_t>(i) /
                         static_cast<size_t>(count);
    const size_t end = a.size() * static_cast<size_t>(i + 1) /
                       static_cast<size_t>(count);
    const double arrays = (kind == 0) ? 1.0 : (kind == 1 || kind == 2) ? 2.0 : 3.0;
    total_bytes += static_cast<double>(passes[static_cast<size_t>(i)]) *
                   static_cast<double>(end - begin) * sizeof(uint64_t) * arrays;
  }
  if (total_bytes <= 0.0) return 0.0;
  volatile uint64_t sink_guard = 0;
  for (uint64_t value : sums) sink_guard ^= value;
  if (sink_guard == 0xFFFFFFFFFFFFFFFFULL) return 0.0;
  return total_bytes / elapsed_s / 1e6;
}

size_t pointer_chase_element_count(size_t working_elements) {
  size_t elements = 1;
  while (elements * 2 <= working_elements && elements < (1U << 22)) elements *= 2;
  return elements;
}

struct LatencyStats {
  double latency_ns = 0.0;
  double stddev_ns = 0.0;
  uint64_t block_samples = 0;
};

LatencyStats measure_pointer_chase_stats_on_current_thread(size_t working_elements,
                                                           double duration_ms) {
  LatencyStats stats;
  const size_t elements = pointer_chase_element_count(working_elements);
  if (elements < 1024) return stats;
  std::vector<uint32_t> next(elements);
  const uint32_t mask = static_cast<uint32_t>(elements - 1);
  for (size_t i = 0; i < elements; ++i) {
    next[i] = static_cast<uint32_t>((i * 2654435761ULL + 12345ULL) & mask);
  }
  const auto start = Clock::now();
  const auto end = start + std::chrono::duration_cast<Clock::duration>(
                              std::chrono::duration<double, std::milli>(duration_ms));
  uint32_t index = 0;
  volatile uint32_t sink = 0;
  uint64_t hops = 0;
  double mean_block_ns = 0.0;
  double m2 = 0.0;
  while (Clock::now() < end) {
    const auto block_start = Clock::now();
    for (int rep = 0; rep < 256; ++rep) index = next[index];
    const double block_ns = std::chrono::duration<double, std::nano>(
                                Clock::now() - block_start).count() / 256.0;
    ++stats.block_samples;
    const double delta = block_ns - mean_block_ns;
    mean_block_ns += delta / static_cast<double>(stats.block_samples);
    m2 += delta * (block_ns - mean_block_ns);
    hops += 256;
    sink = index;
  }
  (void)sink;
  const double elapsed_ns =
      std::chrono::duration<double, std::nano>(Clock::now() - start).count();
  if (hops == 0 || elapsed_ns <= 0.0) return stats;
  stats.latency_ns = elapsed_ns / static_cast<double>(hops);
  if (stats.block_samples > 1) {
    stats.stddev_ns = std::sqrt(m2 / static_cast<double>(stats.block_samples - 1));
  }
  return stats;
}

double measure_pointer_chase_on_current_thread(size_t working_elements,
                                               double duration_ms) {
  return measure_pointer_chase_stats_on_current_thread(working_elements, duration_ms)
      .latency_ns;
}

std::optional<JsonValue> measure_numa_placement(size_t elements,
                                                double duration_ms,
                                                const std::vector<int>& ordered) {
  if (ordered.empty()) return std::nullopt;
  const auto nodes = platform::linux::read_numa_nodes();
  if (nodes.empty()) return std::nullopt;
  const std::set<int> ordered_set(ordered.begin(), ordered.end());
  struct CpuChoice {
    int cpu_node = -1;
    int cpu = -1;
  };
  std::vector<CpuChoice> cpu_nodes;
  for (const auto& node : nodes) {
    for (int candidate : node.cpus) {
      if (ordered_set.count(candidate) != 0) {
        cpu_nodes.push_back({node.node, candidate});
        break;
      }
    }
  }
  if (cpu_nodes.empty()) return std::nullopt;
  std::vector<int> memory_nodes;
  for (const auto& node : nodes) {
    if (node.node >= 0 && node.memory.total_bytes > 0) {
      memory_nodes.push_back(node.node);
    }
  }
  if (memory_nodes.empty()) return std::nullopt;

  auto measure_target = [&](int cpu_node, int cpu,
                            int memory_node) -> std::optional<JsonValue> {
    std::optional<JsonValue> row;
    std::thread worker([&]() {
      if (!platform::linux::bind_current_thread_memory_node(memory_node)) return;
      if (!pin_current_thread(cpu)) return;
      std::vector<uint64_t> a(elements), b(elements), c(elements);
      for (size_t i = 0; i < elements; ++i) {
        a[i] = i + 1;
        b[i] = i + 2;
      }
      JsonValue result = JsonValue::object();
      result["cpu_node"] = cpu_node;
      result["memory_node"] = memory_node;
      result["relationship"] = cpu_node == memory_node ? "local" : "remote";
      result["read_mbps"] = run_single_stream(a, b, c, 0, duration_ms);
      result["write_mbps"] = run_single_stream(a, b, c, 1, duration_ms);
      result["copy_mbps"] = run_single_stream(a, b, c, 2, duration_ms);
      result["triad_mbps"] = run_single_stream(a, b, c, 3, duration_ms);
      const double latency =
          measure_pointer_chase_on_current_thread(a.size(), duration_ms);
      if (latency > 0.0) result["pointer_chase_latency_ns"] = latency;
      row = std::move(result);
    });
    worker.join();
    return row;
  };

  JsonValue placement = JsonValue::object();
  JsonValue matrix = JsonValue::object();
  for (const auto& cpu_choice : cpu_nodes) {
    for (int memory_node : memory_nodes) {
      auto row = measure_target(cpu_choice.cpu_node, cpu_choice.cpu, memory_node);
      if (!row) continue;
      const std::string key = "cpu_node" + std::to_string(cpu_choice.cpu_node) +
                              "_mem_node" + std::to_string(memory_node);
      matrix[key] = std::move(*row);
    }
  }
  if (matrix.empty()) return std::nullopt;
  placement["matrix"] = std::move(matrix);
  return placement;
}

std::optional<JsonValue> measure_memory_pmu(size_t working_elements,
                                            double duration_ms,
                                            const std::vector<int>& ordered) {
  const size_t elements = pointer_chase_element_count(working_elements);
  if (elements < 1024) return std::nullopt;
  std::optional<JsonValue> result;
  std::thread worker([&]() {
    const bool pinned = !ordered.empty() && pin_current_thread(ordered.front());
    std::vector<uint32_t> next(elements);
    const uint32_t mask = static_cast<uint32_t>(elements - 1);
    for (size_t i = 0; i < elements; ++i) {
      next[i] = static_cast<uint32_t>((i * 2654435761ULL + 12345ULL) & mask);
    }
    const auto events = platform::linux::default_memory_pmu_events();
    const auto measurement = platform::linux::measure_perf_events(events, [&]() {
      const auto start = Clock::now();
      const auto end = start + std::chrono::duration_cast<Clock::duration>(
                                  std::chrono::duration<double, std::milli>(duration_ms));
      uint32_t index = 0;
      volatile uint32_t sink = 0;
      while (Clock::now() < end) {
        for (int rep = 0; rep < 256; ++rep) index = next[index];
        sink = index;
      }
      (void)sink;
    });
    if (!measurement) return;
    JsonValue row = JsonValue::object();
    row["workload"] = "pointer_chase";
    row["duration_ms"] = duration_ms;
    row["working_set_bytes"] =
        static_cast<long long>(elements * sizeof(uint32_t));
    row["access_pattern"] = "multiplicative_random_permutation";
    row["thread_count"] = 1;
    row["binding"] = pinned ? "first_allowed_cpu" : "unbound";
    JsonValue counters = JsonValue::object();
    for (const auto& [name, value] : measurement->counters) counters[name] = value;
    row["events"] = std::move(counters);
    if (!measurement->unavailable.empty()) {
      JsonValue unavailable = JsonValue::object();
      for (const auto& [name, reason] : measurement->unavailable) {
        unavailable[name] = reason;
      }
      row["unavailable_events"] = std::move(unavailable);
    }
    const auto count = [&](const char* name) -> double {
      const auto it = measurement->counters.find(name);
      return it == measurement->counters.end() ? 0.0
                                               : static_cast<double>(it->second);
    };
    const double cycles = count("cpu_cycles");
    const double instructions = count("instructions");
    const double bus_cycles = count("bus_cycles");
    const double cache_references = count("cache_references");
    const double cache_misses = count("cache_misses");
    const double llc_access = count("llc_load_access");
    const double llc_misses = count("llc_load_misses");
    const double l1d_access = count("l1d_load_access");
    const double l1d_misses = count("l1d_load_misses");
    const double dtlb_access = count("dtlb_load_access");
    const double dtlb_misses = count("dtlb_load_misses");
    const double itlb_misses = count("itlb_load_misses");
    const double branch_instructions = count("branch_instructions");
    const double branch_misses = count("branch_misses");
    if (cycles > 0.0) {
      if (instructions > 0.0) row["ipc"] = instructions / cycles;
      if (bus_cycles > 0.0) row["bus_cycles_per_cycle"] = bus_cycles / cycles;
    }
    if (cache_references > 0.0 && cache_misses <= cache_references) {
      row["cache_miss_ratio"] = cache_misses / cache_references;
    }
    if (llc_access > 0.0 && llc_misses <= llc_access) {
      row["llc_load_miss_ratio"] = llc_misses / llc_access;
    }
    if (instructions > 0.0) {
      if (llc_misses > 0.0) row["llc_miss_mpki"] = llc_misses * 1000.0 / instructions;
      if (dtlb_misses > 0.0) row["dtlb_miss_mpki"] = dtlb_misses * 1000.0 / instructions;
      if (itlb_misses > 0.0) row["itlb_miss_mpki"] = itlb_misses * 1000.0 / instructions;
      if (cache_misses > 0.0) {
        row["cache_miss_mpki"] = cache_misses * 1000.0 / instructions;
      }
    }
    if (l1d_access > 0.0 && l1d_misses <= l1d_access) {
      row["l1d_load_miss_ratio"] = l1d_misses / l1d_access;
    }
    if (dtlb_access > 0.0 && dtlb_misses <= dtlb_access) {
      row["dtlb_load_miss_ratio"] = dtlb_misses / dtlb_access;
    }
    if (branch_instructions > 0.0 && branch_misses <= branch_instructions) {
      row["branch_miss_ratio"] = branch_misses / branch_instructions;
    }
    result = std::move(row);
  });
  worker.join();
  return result;
}

}  // namespace

MemoryPerformanceRuntimeCollector::MemoryPerformanceRuntimeCollector()
    : RuntimeCollectorBase("memory_performance_runtime") {}

FactList MemoryPerformanceRuntimeCollector::run(
    const CollectionConfig& config,
    const RuntimeCollectionContext& context) const {
  FactList facts;
  const std::string collector = "memory_performance_runtime";
  const bool need_performance = config.enabled(collector, "memory_performance");
  const bool need_pmu = config.enabled(collector, "memory_pmu");
  if (!need_performance && !need_pmu) return facts;

  const char* source = "microbenchmark:memory-stream-pointer-chase";
  const long long requested_bytes = context.memory_benchmark_working_set_bytes;
  const size_t elements = static_cast<size_t>(
      std::max<long long>(1024, (requested_bytes / 3) / static_cast<long long>(sizeof(uint64_t))));
  const size_t actual_bytes = elements * sizeof(uint64_t) * 3;
  const double duration_ms = static_cast<double>(context.memory_benchmark_duration_ms);
  const auto allowed = platform::linux::read_allowed_cpus();
  const auto ordered = order_cpus_core_first(allowed);

  if (need_performance) {
    std::vector<uint64_t> a(elements), b(elements), c(elements);
    for (size_t i = 0; i < elements; ++i) {
      a[i] = i + 1;
      b[i] = i + 2;
    }
    JsonValue result = JsonValue::object();
    result["working_set_bytes"] = static_cast<long long>(actual_bytes);
    result["duration_ms"] = context.memory_benchmark_duration_ms;
    const size_t chase_elements = pointer_chase_element_count(elements);
    if (chase_elements >= 1024) {
      result["pointer_chase_working_set_bytes"] = static_cast<long long>(
          chase_elements * sizeof(uint32_t));
      result["pointer_chase_access_pattern"] = "multiplicative_random_permutation";
    }
    const auto add_stream_metric = [&](const char* mean_key,
                                       const StreamStats& stats) {
      result[mean_key] = stats.mbps;
      if (stats.passes > 1) {
        result[std::string(mean_key) + "_stddev"] = stats.stddev_mbps;
      }
    };
    add_stream_metric("read_mbps", run_single_stream_stats(a, b, c, 0, duration_ms));
    add_stream_metric("write_mbps", run_single_stream_stats(a, b, c, 1, duration_ms));
    add_stream_metric("copy_mbps", run_single_stream_stats(a, b, c, 2, duration_ms));
    add_stream_metric("triad_mbps", run_single_stream_stats(a, b, c, 3, duration_ms));

    if (!ordered.empty()) {
      JsonValue scaling = JsonValue::object();
      for (int count : context.memory_benchmark_thread_counts) {
        if (count < 1 || static_cast<size_t>(count) > ordered.size()) continue;
        const std::vector<int> cpus(ordered.begin(), ordered.begin() + count);
        JsonValue row = JsonValue::object();
        row["read_mbps"] = measure_parallel_stream(a, b, c, 0, cpus, duration_ms);
        row["write_mbps"] = measure_parallel_stream(a, b, c, 1, cpus, duration_ms);
        row["copy_mbps"] = measure_parallel_stream(a, b, c, 2, cpus, duration_ms);
        row["triad_mbps"] = measure_parallel_stream(a, b, c, 3, cpus, duration_ms);
        scaling[std::to_string(count)] = std::move(row);
      }
      if (!scaling.empty()) result["bandwidth_scaling"] = std::move(scaling);
      result["thread_placement"] = "core_first";
      LatencyStats latency;
      std::thread latency_worker([&]() {
        if (!pin_current_thread(ordered.front())) return;
        latency = measure_pointer_chase_stats_on_current_thread(elements, duration_ms);
      });
      latency_worker.join();
      if (latency.latency_ns > 0.0) {
        result["pointer_chase_latency_ns"] = latency.latency_ns;
        if (latency.block_samples > 1) {
          result["pointer_chase_latency_stddev_ns"] = latency.stddev_ns;
        }
      }
      if (auto numa = measure_numa_placement(elements, duration_ms, ordered)) {
        result["numa_placement"] = *numa;
      }
    }
    add_fact(facts, collector, "memory_performance", std::move(result), "table",
             FactStatus::Ok, source);
  }

  if (need_pmu) {
    const char* pmu_source = "perf_event_open:generic-memory-pmu";
    if (auto pmu = measure_memory_pmu(elements, duration_ms, ordered)) {
      add_fact(facts, collector, "memory_pmu", std::move(*pmu), "table",
               FactStatus::Ok, pmu_source);
    } else {
      add_fact(facts, collector, "memory_pmu", nullptr, "table",
               FactStatus::NotAvailable, pmu_source);
    }
  }
  return facts;
}

}  // namespace hwpersonal
