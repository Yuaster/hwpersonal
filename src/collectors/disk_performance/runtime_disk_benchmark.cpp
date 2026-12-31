/*
 * Optional file-based disk performance microbenchmark. The workload shape
 * (sequential/random read and write, optional direct IO, fixed duration)
 * is inspired by axboe/fio job design; no fio source code is copied here.
 * The collector is disabled by default in config/metrics.json.
 */

#include "hwpersonal/runtime_collectors.hpp"

#ifdef _WIN32
namespace hwpersonal {

DiskPerformanceRuntimeCollector::DiskPerformanceRuntimeCollector()
    : RuntimeCollectorBase("disk_performance_runtime") {}

FactList DiskPerformanceRuntimeCollector::run(
    const CollectionConfig& config,
    const RuntimeCollectionContext& context) const {
  (void)context;
  FactList facts;
  const std::string collector = "disk_performance_runtime";
  if (!config.enabled(collector, "disk_performance")) return facts;
  add_fact(facts, collector, "disk_performance", nullptr, "table",
           FactStatus::NotAvailable, "platform:file-benchmark");
  return facts;
}

}  // namespace hwpersonal
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <optional>
#include <random>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace hwpersonal {
namespace {

using Clock = std::chrono::steady_clock;

bool write_all_at(int fd, const char* buffer, size_t size, off_t offset) {
  size_t done = 0;
  while (done < size) {
    const ssize_t n =
        pwrite(fd, buffer + done, size - done, offset + static_cast<off_t>(done));
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) return false;
    done += static_cast<size_t>(n);
  }
  return true;
}

bool read_all_at(int fd, char* buffer, size_t size, off_t offset) {
  size_t done = 0;
  while (done < size) {
    const ssize_t n =
        pread(fd, buffer + done, size - done, offset + static_cast<off_t>(done));
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) return false;
    done += static_cast<size_t>(n);
  }
  return true;
}

struct AlignedBuffer {
  char* data = nullptr;
  explicit AlignedBuffer(size_t bytes) {
    void* pointer = nullptr;
    if (posix_memalign(&pointer, 4096, bytes) == 0) {
      data = static_cast<char*>(pointer);
    }
  }
  ~AlignedBuffer() { std::free(data); }
  AlignedBuffer(const AlignedBuffer&) = delete;
  AlignedBuffer& operator=(const AlignedBuffer&) = delete;
};

std::optional<JsonValue> run_io_benchmark(
    int fd,
    bool direct_io,
    const RuntimeCollectionContext& context,
    const std::string& directory,
    long long file_size) {
  constexpr size_t kSequentialChunk = 1024 * 1024;
  constexpr size_t kRandomBlock = 4096;
  AlignedBuffer sequential_buffer(kSequentialChunk);
  AlignedBuffer random_buffer(kRandomBlock);
  if (sequential_buffer.data == nullptr || random_buffer.data == nullptr) {
    return std::nullopt;
  }
  std::memset(sequential_buffer.data, 0, kSequentialChunk);
  std::memset(random_buffer.data, 1, kRandomBlock);

  const auto duration = std::chrono::milliseconds(context.disk_benchmark_duration_ms);
  const long long block_count = file_size / static_cast<long long>(kRandomBlock);
  if (block_count <= 0) return std::nullopt;
  std::mt19937_64 rng(123456789ULL);

  JsonValue result = JsonValue::object();
  result["directory"] = directory;
  result["file_size_bytes"] = file_size;
  result["duration_ms"] = context.disk_benchmark_duration_ms;
  result["direct_io"] = direct_io;
  result["write_tested"] = context.disk_benchmark_allow_write;

  // Sequential read
  {
    const auto start = Clock::now();
    long long bytes = 0;
    long long operations = 0;
    bool failed = false;
    while (operations == 0 ||
           Clock::now() - start < std::chrono::duration_cast<Clock::duration>(duration)) {
      for (long long offset = 0; offset < file_size;
           offset += static_cast<long long>(kSequentialChunk)) {
        const size_t chunk = static_cast<size_t>(
            std::min<long long>(static_cast<long long>(kSequentialChunk),
                                file_size - offset));
        if (!read_all_at(fd, sequential_buffer.data, chunk, static_cast<off_t>(offset))) {
          failed = true;
          break;
        }
        bytes += static_cast<long long>(chunk);
      }
      if (failed) break;
      ++operations;
      if (Clock::now() - start >= std::chrono::duration_cast<Clock::duration>(duration)) {
        break;
      }
    }
    const double elapsed_s = std::chrono::duration<double>(Clock::now() - start).count();
    if (failed || bytes <= 0 || elapsed_s <= 0.0) return std::nullopt;
    result["sequential_read_mbps"] = static_cast<double>(bytes) / elapsed_s / 1e6;
  }

  // Random 4K read
  {
    const auto start = Clock::now();
    long long operations = 0;
    bool failed = false;
    while (operations == 0 ||
           Clock::now() - start < std::chrono::duration_cast<Clock::duration>(duration)) {
      const long long block = static_cast<long long>(rng() % static_cast<uint64_t>(block_count));
      if (!read_all_at(fd, random_buffer.data, kRandomBlock,
                       static_cast<off_t>(block * static_cast<long long>(kRandomBlock)))) {
        failed = true;
        break;
      }
      ++operations;
      if (Clock::now() - start >= std::chrono::duration_cast<Clock::duration>(duration)) {
        break;
      }
    }
    const double elapsed_s = std::chrono::duration<double>(Clock::now() - start).count();
    if (failed || operations <= 0 || elapsed_s <= 0.0) return std::nullopt;
    result["random_read_iops"] = static_cast<double>(operations) / elapsed_s;
    result["random_read_avg_latency_ms"] =
        elapsed_s * 1000.0 / static_cast<double>(operations);
  }

  if (context.disk_benchmark_allow_write) {
    // Sequential write
    {
      const auto start = Clock::now();
      long long bytes = 0;
      long long operations = 0;
      bool failed = false;
      while (operations == 0 ||
             Clock::now() - start < std::chrono::duration_cast<Clock::duration>(duration)) {
        for (long long offset = 0; offset < file_size;
             offset += static_cast<long long>(kSequentialChunk)) {
          const size_t chunk = static_cast<size_t>(
              std::min<long long>(static_cast<long long>(kSequentialChunk),
                                  file_size - offset));
          if (!write_all_at(fd, sequential_buffer.data, chunk,
                            static_cast<off_t>(offset))) {
            failed = true;
            break;
          }
          bytes += static_cast<long long>(chunk);
        }
        if (failed) break;
        ++operations;
        if (Clock::now() - start >= std::chrono::duration_cast<Clock::duration>(duration)) {
          break;
        }
      }
      const double elapsed_s = std::chrono::duration<double>(Clock::now() - start).count();
      if (failed || bytes <= 0 || elapsed_s <= 0.0) return std::nullopt;
      result["sequential_write_mbps"] = static_cast<double>(bytes) / elapsed_s / 1e6;
    }
    // Random 4K write
    {
      const auto start = Clock::now();
      long long operations = 0;
      bool failed = false;
      while (operations == 0 ||
             Clock::now() - start < std::chrono::duration_cast<Clock::duration>(duration)) {
        const long long block = static_cast<long long>(rng() % static_cast<uint64_t>(block_count));
        if (!write_all_at(fd, random_buffer.data, kRandomBlock,
                          static_cast<off_t>(block * static_cast<long long>(kRandomBlock)))) {
          failed = true;
          break;
        }
        ++operations;
        if (Clock::now() - start >= std::chrono::duration_cast<Clock::duration>(duration)) {
          break;
        }
      }
      const double elapsed_s = std::chrono::duration<double>(Clock::now() - start).count();
      if (failed || operations <= 0 || elapsed_s <= 0.0) return std::nullopt;
      result["random_write_iops"] = static_cast<double>(operations) / elapsed_s;
      result["random_write_avg_latency_ms"] =
          elapsed_s * 1000.0 / static_cast<double>(operations);
    }
  }

  return result;
}

std::optional<JsonValue> run_benchmark(const RuntimeCollectionContext& context) {
  namespace fs = std::filesystem;
  const std::string directory = context.disk_benchmark_directory;
  std::error_code ec;
  if (directory.empty() || !fs::exists(directory, ec) || ec ||
      !fs::is_directory(directory, ec) || ec) {
    return std::nullopt;
  }
  const long long requested_size = context.disk_benchmark_file_size_bytes;
  if (requested_size < 4096 || context.disk_benchmark_duration_ms < 1) {
    return std::nullopt;
  }
  const long long file_size = ((requested_size + 4095LL) / 4096LL) * 4096LL;

  std::string pattern = directory;
  if (pattern.back() != '/') pattern.push_back('/');
  pattern += "hwpersonal-disk-bench-XXXXXX";
  std::vector<char> path_storage(pattern.begin(), pattern.end());
  path_storage.push_back('\0');
  const int create_fd = mkstemp(path_storage.data());
  if (create_fd < 0) return std::nullopt;
  const std::string file_path(path_storage.data());

  bool ok = ftruncate(create_fd, file_size) == 0;
  if (ok) {
    std::vector<char> zeros(1024 * 1024, 0);
    long long offset = 0;
    while (offset < file_size) {
      const size_t chunk = static_cast<size_t>(
          std::min<long long>(static_cast<long long>(zeros.size()), file_size - offset));
      if (!write_all_at(create_fd, zeros.data(), chunk, static_cast<off_t>(offset))) {
        ok = false;
        break;
      }
      offset += static_cast<long long>(chunk);
    }
  }
  close(create_fd);
  if (!ok) {
    unlink(file_path.c_str());
    return std::nullopt;
  }

  std::optional<JsonValue> result;
  int fd = open(file_path.c_str(), O_RDWR | O_DIRECT);
  bool direct_io = true;
  if (fd < 0) {
    fd = open(file_path.c_str(), O_RDWR);
    direct_io = false;
  }
  if (fd >= 0) {
    result = run_io_benchmark(fd, direct_io, context, directory, file_size);
    close(fd);
  }

  // Some filesystems allow open(O_DIRECT) but reject the actual aligned I/O
  // (for example when the filesystem block size is larger than 4 KiB). Retry
  // the whole workload through buffered I/O before reporting n/a.
  if (!result && direct_io && fd >= 0) {
    fd = open(file_path.c_str(), O_RDWR);
    if (fd >= 0) {
      result = run_io_benchmark(fd, false, context, directory, file_size);
      close(fd);
    }
  }

  unlink(file_path.c_str());
  return result;
}

}  // namespace

DiskPerformanceRuntimeCollector::DiskPerformanceRuntimeCollector()
    : RuntimeCollectorBase("disk_performance_runtime") {}

FactList DiskPerformanceRuntimeCollector::run(
    const CollectionConfig& config,
    const RuntimeCollectionContext& context) const {
  FactList facts;
  const std::string collector = "disk_performance_runtime";
  if (!config.enabled(collector, "disk_performance")) return facts;
  const char* source = "microbenchmark:file-io";
  if (const auto result = run_benchmark(context)) {
    add_fact(facts, collector, "disk_performance", *result, "table", FactStatus::Ok,
             source);
  } else {
    add_fact(facts, collector, "disk_performance", nullptr, "table",
             FactStatus::NotAvailable, source);
  }
  return facts;
}

}  // namespace hwpersonal
#endif
