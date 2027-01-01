#include "hwpersonal/platform/runtime.hpp"

#include <chrono>
#include <thread>

namespace hwpersonal::platform {

RuntimeSampleCache::RuntimeSampleCache(long long sample_window_ms,
                                       RuntimeSampleMask sample_sources)
    : sample_window_ms_(sample_window_ms), sample_sources_(sample_sources) {}

void RuntimeSampleCache::ensure_sampled() const {
  if (sampled_) {
    return;
  }
  sampled_ = true;
  if (sample_window_ms_ <= 0 || sample_sources_ == 0) {
    return;
  }

  const bool need_proc = (sample_sources_ & kSampleProcStat) != 0;
  const bool need_cgroup = (sample_sources_ & kSampleCgroupCpuStat) != 0;
  const bool need_diskstats = (sample_sources_ & kSampleDiskstats) != 0;
  const bool need_cgroup_io = (sample_sources_ & kSampleCgroupIoStat) != 0;

  const auto proc_first = need_proc ? read_proc_stat() : std::nullopt;
  const auto cgroup_first = need_cgroup ? read_cgroup_cpu_stat() : std::nullopt;
  const auto diskstats_first =
      need_diskstats ? read_diskstats() : std::map<std::string, DiskIoStats>{};
  const auto cgroup_io_first =
      need_cgroup_io ? read_cgroup_io_stat()
                     : std::optional<std::map<std::string, CgroupIoStat>>{};

  std::this_thread::sleep_for(std::chrono::milliseconds(sample_window_ms_));

  const auto proc_second = need_proc ? read_proc_stat() : std::nullopt;
  const auto cgroup_second = need_cgroup ? read_cgroup_cpu_stat() : std::nullopt;
  const auto diskstats_second =
      need_diskstats ? read_diskstats() : std::map<std::string, DiskIoStats>{};
  const auto cgroup_io_second =
      need_cgroup_io ? read_cgroup_io_stat()
                     : std::optional<std::map<std::string, CgroupIoStat>>{};

  if (proc_first && proc_second) {
    proc_stat_pair_.emplace(*proc_first, *proc_second);
  }
  if (cgroup_first && cgroup_second) {
    cgroup_stat_pair_.emplace(*cgroup_first, *cgroup_second);
  }
  if (need_diskstats && !diskstats_first.empty() && !diskstats_second.empty()) {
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
