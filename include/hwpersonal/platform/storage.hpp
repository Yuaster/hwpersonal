#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace hwpersonal::platform {

struct BlockDeviceInfo {
  std::string name;
  std::string path;
  std::string device_type = "disk";
  std::string parent;
  int major = -1;
  int minor = -1;
  int partition_number = -1;
  std::string model;
  std::string vendor;
  std::string serial;
  std::string wwid;
  std::string firmware_revision;
  std::string transport;
  std::string controller;
  std::optional<bool> rotational;
  std::optional<long long> capacity_bytes;
  std::optional<long long> logical_block_size;
  std::optional<long long> physical_block_size;
  std::optional<long long> minimum_io_size;
  std::optional<long long> optimal_io_size;
  std::optional<long long> discard_max_bytes;
  std::optional<long long> discard_granularity;
  std::optional<long long> read_ahead_kb;
  std::optional<long long> nr_requests;
  std::optional<std::string> scheduler;
  std::optional<std::string> write_cache;
  std::optional<bool> io_poll;
  std::optional<std::string> zoned;
  std::optional<long long> chunk_sectors;
  std::string pci_address;
  std::optional<int> numa_node;
  std::optional<std::string> pcie_link_speed;
  std::optional<int> pcie_link_width;
  std::vector<std::string> backing_devices;
  std::vector<std::string> partitions;
};

struct DiskIoStats {
  long long reads_completed = 0;
  long long reads_merged = 0;
  long long sectors_read = 0;
  long long read_time_ms = 0;
  long long writes_completed = 0;
  long long writes_merged = 0;
  long long sectors_written = 0;
  long long write_time_ms = 0;
  long long inflight = 0;
  long long io_time_ms = 0;
  long long weighted_io_time_ms = 0;
  bool has_discard = false;
  long long discards_completed = 0;
  long long discards_merged = 0;
  long long sectors_discarded = 0;
  long long discard_time_ms = 0;
  bool has_flush = false;
  long long flushes_completed = 0;
  long long flush_time_ms = 0;
};

struct CgroupIoStat {
  std::string device;
  std::string device_name;
  long long rbytes = -1;
  long long wbytes = -1;
  long long rios = -1;
  long long wios = -1;
  long long dbytes = -1;
  long long dios = -1;
};

struct DiskPressureStats {
  bool present = false;
  double avg10 = 0.0;
  double avg60 = 0.0;
  double avg300 = 0.0;
  long long total_us = 0;
};

struct DiskPressureSample {
  DiskPressureStats some;
  DiskPressureStats full;
};

struct MountInfo {
  std::string major_minor;
  int major = -1;
  int minor = -1;
  std::string root;
  std::string mount_point;
  std::string options;
  std::string fs_type;
  std::string source;
  std::string super_options;
};

struct FilesystemSpaceInfo {
  long long block_size_bytes = 0;
  long long fragment_size_bytes = 0;
  long long total_bytes = 0;
  long long free_bytes = 0;
  long long available_bytes = 0;
  long long total_inodes = 0;
  long long free_inodes = 0;
  long long available_inodes = 0;
  bool read_only = false;
};

std::vector<BlockDeviceInfo> read_block_devices();
std::map<std::string, DiskIoStats> read_diskstats();
std::optional<std::map<std::string, CgroupIoStat>> read_cgroup_io_stat();
std::optional<std::string> read_cgroup_io_max();
std::optional<std::string> read_cgroup_io_weight();
std::optional<DiskPressureSample> read_io_pressure();
std::vector<MountInfo> read_mount_info();
std::optional<FilesystemSpaceInfo> read_filesystem_space(
    const std::string& mount_point,
    const std::string& options,
    const std::string& super_options);

}  // namespace hwpersonal::platform
