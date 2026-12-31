#include "hwpersonal/platform/runtime.hpp"

#include <chrono>
#include <thread>

namespace hwpersonal::platform {

RuntimeSampleCache::RuntimeSampleCache(long long sample_window_ms)
    : sample_window_ms_(sample_window_ms) {}

void RuntimeSampleCache::ensure_sampled() const {
  if (sampled_) {
    return;
  }
  sampled_ = true;
  if (sample_window_ms_ <= 0) {
    return;
  }
  const auto proc_first = read_proc_stat();
  const auto cgroup_first = read_cgroup_cpu_stat();
  const auto diskstats_first = read_diskstats();
  const auto cgroup_io_first = read_cgroup_io_stat();
  std::this_thread::sleep_for(std::chrono::milliseconds(sample_window_ms_));
  const auto proc_second = read_proc_stat();
  const auto cgroup_second = read_cgroup_cpu_stat();
  const auto diskstats_second = read_diskstats();
  const auto cgroup_io_second = read_cgroup_io_stat();
  if (proc_first && proc_second) {
    proc_stat_pair_.emplace(*proc_first, *proc_second);
  }
  if (cgroup_first && cgroup_second) {
    cgroup_stat_pair_.emplace(*cgroup_first, *cgroup_second);
  }
  if (!diskstats_first.empty() && !diskstats_second.empty()) {
    diskstats_pair_.emplace(diskstats_first, diskstats_second);
  }
  if (cgroup_io_first && cgroup_io_second) {
    cgroup_io_stat_pair_.emplace(*cgroup_io_first, *cgroup_io_second);
  }
}

const std::optional<std::pair<ProcStatSample, ProcStatSample>>&
RuntimeSampleCache::proc_stat_pair() const {
  ensure_sampled();
  return proc_stat_pair_;
}

const std::optional<std::pair<CgroupCpuStat, CgroupCpuStat>>&
RuntimeSampleCache::cgroup_cpu_stat_pair() const {
  ensure_sampled();
  return cgroup_stat_pair_;
}

const std::optional<
    std::pair<std::map<std::string, DiskIoStats>, std::map<std::string, DiskIoStats>>>&
RuntimeSampleCache::diskstats_pair() const {
  ensure_sampled();
  return diskstats_pair_;
}

const std::optional<std::pair<std::map<std::string, CgroupIoStat>,
                               std::map<std::string, CgroupIoStat>>>&
RuntimeSampleCache::cgroup_io_stat_pair() const {
  ensure_sampled();
  return cgroup_io_stat_pair_;
}

}  // namespace hwpersonal::platform
