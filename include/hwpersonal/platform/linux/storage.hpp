#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "hwpersonal/platform/storage.hpp"

namespace hwpersonal::platform::linux {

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
std::optional<std::string> find_executable(const std::string& name);
std::optional<std::string> run_command_capture(const std::vector<std::string>& args);

}  // namespace hwpersonal::platform::linux
