/*
 * Copyright The Prometheus Authors (node_exporter-derived portions)
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Disk and filesystem Linux readers: /proc/diskstats and /proc/self/mountinfo
 * parsing follow prometheus/node_exporter collector/diskstats_linux.go and
 * collector/filesystem_linux.go (Apache-2.0; see docs/licenses/node-exporter-LICENSE
 * and docs/sources.md). Additional block-device and cgroup IO helpers wrap
 * Linux sysfs/procfs/cgroup v2 interfaces.
 */

#include "platform/linux/storage.hpp"
#include "platform/linux/runtime.hpp"

#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <filesystem>
#include <fstream>
#include <limits>
#include <set>
#include <sstream>
#include <utility>

#include "platform/linux/sysfs.hpp"

namespace hwpersonal::platform::linux {
namespace {

namespace fs = std::filesystem;

bool starts_with(const std::string& value, const std::string& prefix) {
  return value.rfind(prefix, 0) == 0;
}

bool skip_block_device(const std::string& name) {
  return starts_with(name, "loop") || starts_with(name, "ram") ||
         starts_with(name, "zram") || starts_with(name, "fd") ||
         starts_with(name, "sr") || starts_with(name, "nbd");
}

std::optional<long long> read_size_sectors(const std::string& base) {
  const auto sectors = read_integer_file(base + "/size");
  if (!sectors || *sectors < 0 ||
      *sectors > std::numeric_limits<long long>::max() / 512LL) {
    return std::nullopt;
  }
  return *sectors * 512LL;
}

std::optional<long long> read_queue_integer(const std::string& base, const char* field) {
  return read_integer_file(base + "/queue/" + field);
}

std::optional<std::string> read_nonempty(const std::string& path) {
  const auto text = read_text_file(path);
  if (!text || text->empty()) return std::nullopt;
  return *text;
}

std::optional<std::string> read_selected_scheduler(const std::string& path) {
  const auto text = read_text_file(path);
  if (!text || text->empty()) return std::nullopt;
  const auto left = text->find('[');
  const auto right = text->find(']', left == std::string::npos ? 0 : left);
  if (left != std::string::npos && right != std::string::npos && right > left + 1) {
    return text->substr(left + 1, right - left - 1);
  }
  return *text;
}

std::string find_pci_address(const std::string& canonical_path) {
  std::string component;
  auto is_hex = [](char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
           (c >= 'A' && c <= 'F');
  };
  std::stringstream stream(canonical_path);
  while (std::getline(stream, component, '/')) {
    if (component.size() != 12 || component[4] != ':' || component[7] != ':' ||
        component[10] != '.') {
      continue;
    }
    bool valid = true;
    for (size_t i = 0; i < component.size(); ++i) {
      if (i == 4 || i == 7 || i == 10) continue;
      if (!is_hex(component[i])) {
        valid = false;
        break;
      }
    }
    if (valid) return component;
  }
  return {};
}

struct NvmeControllerInfo {
  std::string controller;
  std::string model;
  std::string serial;
  std::string firmware;
  std::string transport;
  std::optional<int> numa_node;
};

NvmeControllerInfo read_nvme_controller_info(const std::string& device_name) {
  NvmeControllerInfo info;
  if (!starts_with(device_name, "nvme")) return info;
  const auto npos = device_name.find('n', 4);
  if (npos == std::string::npos || npos <= 4) return info;
  info.controller = device_name.substr(0, npos);
  const std::string base = "/sys/class/nvme/" + info.controller;
  if (const auto value = read_nonempty(base + "/model")) info.model = *value;
  if (const auto value = read_nonempty(base + "/serial")) info.serial = *value;
  if (const auto value = read_nonempty(base + "/firmware_rev")) info.firmware = *value;
  if (const auto value = read_nonempty(base + "/transport")) info.transport = *value;
  if (const auto value = read_integer_file(base + "/numa_node")) {
    info.numa_node = static_cast<int>(*value);
  }
  return info;
}

std::string infer_transport(const std::string& name, const std::string& canonical) {
  if (starts_with(name, "nvme")) return "nvme";
  if (starts_with(name, "vd") || canonical.find("virtio") != std::string::npos) {
    return "virtio";
  }
  if (canonical.find("/usb") != std::string::npos) return "usb";
  if (canonical.find("/mmc") != std::string::npos || starts_with(name, "mmc")) {
    return "mmc";
  }
  if (canonical.find("/ata") != std::string::npos) return "sata";
  if (canonical.find("/host") != std::string::npos) return "scsi";
  return "block";
}

void fill_identity(const std::string& base, BlockDeviceInfo& info) {
  if (const auto value = read_nonempty(base + "/device/model")) info.model = *value;
  if (const auto value = read_nonempty(base + "/device/vendor")) info.vendor = *value;
  if (const auto value = read_nonempty(base + "/device/rev")) info.firmware_revision = *value;
  if (const auto value = read_nonempty(base + "/device/serial")) info.serial = *value;
  if (const auto value = read_nonempty(base + "/device/wwid")) info.wwid = *value;
  if (info.model.empty()) {
    if (const auto value = read_nonempty(base + "/device/name")) info.model = *value;
  }
}

void fill_queue(const std::string& base, BlockDeviceInfo& info) {
  if (const auto value = read_queue_integer(base, "rotational")) {
    info.rotational = (*value != 0);
  }
  info.logical_block_size = read_queue_integer(base, "logical_block_size");
  info.physical_block_size = read_queue_integer(base, "physical_block_size");
  info.minimum_io_size = read_queue_integer(base, "minimum_io_size");
  info.optimal_io_size = read_queue_integer(base, "optimal_io_size");
  info.discard_max_bytes = read_queue_integer(base, "discard_max_bytes");
  info.discard_granularity = read_queue_integer(base, "discard_granularity");
  info.read_ahead_kb = read_queue_integer(base, "read_ahead_kb");
  info.nr_requests = read_queue_integer(base, "nr_requests");
  info.scheduler = read_selected_scheduler(base + "/queue/scheduler");
  if (auto write_cache = read_nonempty(base + "/queue/write_cache")) {
    info.write_cache = *write_cache;
  } else if (auto device_write_cache = read_nonempty(base + "/device/write_cache")) {
    info.write_cache = *device_write_cache;
  }
  if (const auto value = read_queue_integer(base, "io_poll")) {
    info.io_poll = (*value != 0);
  }
  // queue/zoned is a string ABI ("none", "host-aware", "host-managed",
  // "drive-managed"), not an integer boolean.
  info.zoned = read_nonempty(base + "/queue/zoned");
  info.chunk_sectors = read_queue_integer(base, "chunk_sectors");
}

void fill_pci_and_numa(const BlockDeviceInfo& info,
                       const std::string& canonical,
                       BlockDeviceInfo& filled) {
  filled.pci_address = find_pci_address(canonical);
  if (!filled.pci_address.empty()) {
    const std::string pci_base = "/sys/bus/pci/devices/" + filled.pci_address;
    if (const auto value = read_integer_file(pci_base + "/numa_node")) {
      filled.numa_node = static_cast<int>(*value);
    }
    filled.pcie_link_speed = read_nonempty(pci_base + "/current_link_speed");
    if (const auto value = read_integer_file(pci_base + "/current_link_width")) {
      filled.pcie_link_width = static_cast<int>(*value);
    }
  }
  if (!filled.numa_node && info.numa_node) filled.numa_node = info.numa_node;
  if (filled.numa_node && *filled.numa_node < 0) filled.numa_node.reset();
}

void fill_backing_devices(const std::string& base, BlockDeviceInfo& info) {
  const std::string slaves_path = base + "/slaves";
  for (const auto& entry : list_directory(slaves_path)) {
    info.backing_devices.push_back(entry);
  }
  std::sort(info.backing_devices.begin(), info.backing_devices.end());
}

std::optional<int> parse_int(const std::string& value) {
  char* end = nullptr;
  errno = 0;
  const long parsed = std::strtol(value.c_str(), &end, 10);
  if (errno != 0 || end == value.c_str() || *end != '\0') return std::nullopt;
  return static_cast<int>(parsed);
}

std::string unescape_mount_field(const std::string& input) {
  std::string out;
  out.reserve(input.size());
  for (size_t i = 0; i < input.size(); ++i) {
    if (input[i] == '\\' && i + 3 < input.size() &&
        input[i + 1] >= '0' && input[i + 1] <= '7' &&
        input[i + 2] >= '0' && input[i + 2] <= '7' &&
        input[i + 3] >= '0' && input[i + 3] <= '7') {
      const int value = (input[i + 1] - '0') * 64 +
                        (input[i + 2] - '0') * 8 + (input[i + 3] - '0');
      out.push_back(static_cast<char>(value));
      i += 3;
    } else {
      out.push_back(input[i]);
    }
  }
  return out;
}

}  // namespace

std::vector<BlockDeviceInfo> read_block_devices() {
  std::vector<BlockDeviceInfo> devices;

  for (const auto& entry : list_directory("/sys/block")) {
    if (entry.empty() || skip_block_device(entry)) continue;
    const std::string base = "/sys/block/" + entry;
    BlockDeviceInfo info;
    info.name = entry;
    info.path = "/dev/" + entry;
    if (const auto dev_text = read_text_file(base + "/dev")) {
      const auto colon = dev_text->find(':');
      if (colon != std::string::npos) {
        if (const auto major = parse_int(dev_text->substr(0, colon))) info.major = *major;
        if (const auto minor = parse_int(dev_text->substr(colon + 1))) info.minor = *minor;
      }
    }
    if (path_exists(base + "/dm")) {
      info.device_type = "dm";
    } else if (path_exists(base + "/md")) {
      info.device_type = "md";
    } else {
      info.device_type = "disk";
    }
    info.capacity_bytes = read_size_sectors(base);
    fill_identity(base, info);
    fill_queue(base, info);
    fill_backing_devices(base, info);

    const NvmeControllerInfo nvme = read_nvme_controller_info(entry);
    if (!nvme.controller.empty()) {
      info.controller = nvme.controller;
      if (info.model.empty()) info.model = nvme.model;
      if (info.serial.empty()) info.serial = nvme.serial;
      if (info.firmware_revision.empty()) info.firmware_revision = nvme.firmware;
      info.numa_node = nvme.numa_node;
    }

    std::error_code ec;
    const auto canonical = fs::canonical(base, ec);
    const std::string canonical_text = ec ? base : canonical.string();
    info.transport = infer_transport(entry, canonical_text);
    if (!nvme.transport.empty()) info.transport = nvme.transport;
    fill_pci_and_numa(info, canonical_text, info);

    devices.push_back(std::move(info));
  }

  // Add partitions visible under /sys/class/block, keeping a link to the parent disk.
  // Store indices instead of pointers because devices can reallocate below.
  std::map<std::string, size_t> by_name_index;
  for (size_t i = 0; i < devices.size(); ++i) by_name_index[devices[i].name] = i;

  for (const auto& entry : list_directory("/sys/class/block")) {
    if (entry.empty() || skip_block_device(entry)) continue;
    if (by_name_index.find(entry) != by_name_index.end()) continue;
    const std::string base = "/sys/class/block/" + entry;
    const auto partition_text = read_integer_file(base + "/partition");
    if (!partition_text || *partition_text <= 0) continue;
    std::error_code ec;
    const auto canonical = fs::canonical(base, ec);
    if (ec) continue;
    const std::string parent_name = canonical.parent_path().filename().string();
    const auto parent_it = by_name_index.find(parent_name);
    if (parent_it == by_name_index.end()) continue;

    BlockDeviceInfo part;
    part.name = entry;
    part.path = "/dev/" + entry;
    part.device_type = "partition";
    part.parent = parent_name;
    part.partition_number = static_cast<int>(*partition_text);
    if (const auto dev_text = read_text_file(base + "/dev")) {
      const auto colon = dev_text->find(':');
      if (colon != std::string::npos) {
        if (const auto major = parse_int(dev_text->substr(0, colon))) part.major = *major;
        if (const auto minor = parse_int(dev_text->substr(colon + 1))) part.minor = *minor;
      }
    }
    part.capacity_bytes = read_size_sectors(base);
    const size_t parent_index = parent_it->second;
    const BlockDeviceInfo& parent = devices[parent_index];
    part.model = parent.model;
    part.vendor = parent.vendor;
    part.serial = parent.serial;
    part.wwid = parent.wwid;
    part.firmware_revision = parent.firmware_revision;
    part.transport = parent.transport;
    part.controller = parent.controller;
    part.rotational = parent.rotational;
    part.logical_block_size = parent.logical_block_size;
    part.physical_block_size = parent.physical_block_size;
    part.minimum_io_size = parent.minimum_io_size;
    part.optimal_io_size = parent.optimal_io_size;
    part.discard_max_bytes = parent.discard_max_bytes;
    part.discard_granularity = parent.discard_granularity;
    part.read_ahead_kb = parent.read_ahead_kb;
    part.nr_requests = parent.nr_requests;
    part.scheduler = parent.scheduler;
    part.write_cache = parent.write_cache;
    part.io_poll = parent.io_poll;
    part.zoned = parent.zoned;
    part.chunk_sectors = parent.chunk_sectors;
    part.pci_address = parent.pci_address;
    part.numa_node = parent.numa_node;
    part.pcie_link_speed = parent.pcie_link_speed;
    part.pcie_link_width = parent.pcie_link_width;
    devices[parent_index].partitions.push_back(entry);
    devices.push_back(std::move(part));
  }

  for (auto& device : devices) {
    std::sort(device.partitions.begin(), device.partitions.end());
  }
  std::sort(devices.begin(), devices.end(),
            [](const BlockDeviceInfo& a, const BlockDeviceInfo& b) {
              if (a.device_type == b.device_type) return a.name < b.name;
              if (a.device_type == "partition") return false;
              if (b.device_type == "partition") return true;
              return a.name < b.name;
            });
  return devices;
}

std::map<std::string, DiskIoStats> read_diskstats() {
  std::map<std::string, DiskIoStats> result;
  std::ifstream in("/proc/diskstats");
  if (!in) return result;
  std::string line;
  while (std::getline(in, line)) {
    std::istringstream row(line);
    long long major = 0;
    long long minor = 0;
    std::string name;
    if (!(row >> major >> minor >> name)) continue;
    (void)major;
    (void)minor;
    DiskIoStats stats;
    if (!(row >> stats.reads_completed >> stats.reads_merged >> stats.sectors_read >>
          stats.read_time_ms >> stats.writes_completed >> stats.writes_merged >>
          stats.sectors_written >> stats.write_time_ms >> stats.inflight >>
          stats.io_time_ms >> stats.weighted_io_time_ms)) {
      continue;
    }
    if (row >> stats.discards_completed >> stats.discards_merged >>
        stats.sectors_discarded >> stats.discard_time_ms) {
      stats.has_discard = true;
    }
    if (row >> stats.flushes_completed >> stats.flush_time_ms) {
      stats.has_flush = true;
    }
    result[name] = stats;
  }
  return result;
}

std::optional<std::map<std::string, CgroupIoStat>> read_cgroup_io_stat() {
  auto parse_v2 = [](const std::string& path)
      -> std::optional<std::map<std::string, CgroupIoStat>> {
    const auto text = read_text_file(path);
    if (!text) return std::nullopt;
    std::map<std::string, CgroupIoStat> result;
    std::istringstream lines(*text);
    std::string line;
    while (std::getline(lines, line)) {
      std::istringstream row(line);
      std::string device;
      if (!(row >> device)) continue;
      CgroupIoStat stat;
      stat.device = device;
      std::string token;
      bool any = false;
      while (row >> token) {
        const auto eq = token.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = token.substr(0, eq);
        const std::string value_text = token.substr(eq + 1);
        char* end = nullptr;
        errno = 0;
        const long long value = std::strtoll(value_text.c_str(), &end, 10);
        if (errno != 0 || end == value_text.c_str()) continue;
        any = true;
        if (key == "rbytes") stat.rbytes = value;
        else if (key == "wbytes") stat.wbytes = value;
        else if (key == "rios") stat.rios = value;
        else if (key == "wios") stat.wios = value;
        else if (key == "dbytes") stat.dbytes = value;
        else if (key == "dios") stat.dios = value;
      }
      if (!any) continue;
      std::error_code ec;
      const auto link = fs::canonical("/sys/dev/block/" + device, ec);
      if (!ec) stat.device_name = link.filename().string();
      result[device] = std::move(stat);
    }
    if (result.empty()) return std::nullopt;
    return result;
  };

  if (const auto dir = cgroup_v2_dir()) {
    if (const auto result = parse_v2(*dir + "/io.stat")) return result;
  }

  const auto dir = cgroup_v1_dir("blkio");
  if (!dir) return std::nullopt;
  std::map<std::string, CgroupIoStat> result;
  auto parse_v1 = [&](const char* base_name, bool bytes) {
    for (const std::string& filename :
         {std::string(base_name) + "_recursive", std::string(base_name)}) {
      const auto text = read_text_file(*dir + "/" + filename);
      if (!text) continue;
      bool saw_data = false;
      std::istringstream lines(*text);
      std::string line;
      while (std::getline(lines, line)) {
        std::istringstream row(line);
        std::string device;
        std::string operation;
        long long value = 0;
        if (!(row >> device >> operation >> value)) continue;
        if (operation != "Read" && operation != "Write") continue;
        auto& stat = result[device];
        stat.device = device;
        if (bytes) {
          if (operation == "Read") stat.rbytes = value;
          else stat.wbytes = value;
        } else {
          if (operation == "Read") stat.rios = value;
          else stat.wios = value;
        }
        saw_data = true;
      }
      if (saw_data) break;
    }
  };
  parse_v1("blkio.io_service_bytes", true);
  parse_v1("blkio.io_serviced", false);
  for (auto& [device, stat] : result) {
    std::error_code ec;
    const auto link = fs::canonical("/sys/dev/block/" + device, ec);
    if (!ec) stat.device_name = link.filename().string();
  }
  if (!result.empty()) return result;
  return std::nullopt;
}

std::optional<std::string> read_cgroup_io_max() {
  if (const auto dir = cgroup_v2_dir()) {
    if (const auto text = read_text_file(*dir + "/io.max"); text && !text->empty()) {
      return text;
    }
  }
  const auto dir = cgroup_v1_dir("blkio");
  if (!dir) return std::nullopt;
  std::map<std::string, std::map<std::string, std::string>> limits;
  const std::pair<const char*, const char*> files[] = {
      {"blkio.throttle.read_bps_device", "rbps"},
      {"blkio.throttle.write_bps_device", "wbps"},
      {"blkio.throttle.read_iops_device", "riops"},
      {"blkio.throttle.write_iops_device", "wiops"},
  };
  for (const auto& [filename, key] : files) {
    const auto text = read_text_file(*dir + "/" + filename);
    if (!text) continue;
    std::istringstream lines(*text);
    std::string line;
    while (std::getline(lines, line)) {
      std::istringstream row(line);
      std::string device;
      std::string value;
      if (!(row >> device >> value)) continue;
      limits[device][key] = value;
    }
  }
  if (limits.empty()) return std::nullopt;
  std::ostringstream out;
  for (const auto& [device, values] : limits) {
    out << device;
    for (const char* key : {"rbps", "wbps", "riops", "wiops"}) {
      const auto it = values.find(key);
      if (it != values.end()) out << " " << key << "=" << it->second;
    }
    out << "\n";
  }
  return out.str();
}

std::optional<std::string> read_cgroup_io_weight() {
  if (const auto dir = cgroup_v2_dir()) {
    if (const auto text = read_text_file(*dir + "/io.weight"); text && !text->empty()) {
      return text;
    }
  }
  const auto dir = cgroup_v1_dir("blkio");
  if (!dir) return std::nullopt;
  const auto text = read_text_file(*dir + "/blkio.weight");
  if (!text || text->empty()) return std::nullopt;
  return "default " + trim(*text) + "\n";
}

std::optional<DiskPressureSample> read_io_pressure() {
  std::ifstream in("/proc/pressure/io");
  if (!in) return std::nullopt;
  DiskPressureSample sample;
  std::string line;
  while (std::getline(in, line)) {
    std::istringstream row(line);
    std::string kind;
    if (!(row >> kind)) continue;
    DiskPressureStats* target = nullptr;
    if (kind == "some") target = &sample.some;
    else if (kind == "full") target = &sample.full;
    else continue;
    target->present = true;
    std::string token;
    while (row >> token) {
      const auto eq = token.find('=');
      if (eq == std::string::npos) continue;
      const std::string key = token.substr(0, eq);
      const std::string value = token.substr(eq + 1);
      if (key == "avg10") target->avg10 = std::strtod(value.c_str(), nullptr);
      else if (key == "avg60") target->avg60 = std::strtod(value.c_str(), nullptr);
      else if (key == "avg300") target->avg300 = std::strtod(value.c_str(), nullptr);
      else if (key == "total") {
        char* end = nullptr;
        const long long total = std::strtoll(value.c_str(), &end, 10);
        if (end != value.c_str()) target->total_us = total;
      }
    }
  }
  if (!sample.some.present && !sample.full.present) return std::nullopt;
  return sample;
}

std::vector<MountInfo> read_mount_info() {
  std::vector<MountInfo> mounts;
  std::ifstream in("/proc/self/mountinfo");
  if (!in) return mounts;
  std::string line;
  while (std::getline(in, line)) {
    std::istringstream row(line);
    std::vector<std::string> before;
    std::vector<std::string> after;
    std::string token;
    bool separator = false;
    while (row >> token) {
      if (!separator && token == "-") {
        separator = true;
        continue;
      }
      if (separator) {
        after.push_back(token);
      } else {
        before.push_back(token);
      }
    }
    if (before.size() < 6 || after.size() < 3) continue;
    MountInfo info;
    info.major_minor = before[2];
    const auto colon = info.major_minor.find(':');
    if (colon == std::string::npos) continue;
    if (const auto major = parse_int(info.major_minor.substr(0, colon))) {
      info.major = *major;
    }
    if (const auto minor = parse_int(info.major_minor.substr(colon + 1))) {
      info.minor = *minor;
    }
    info.root = unescape_mount_field(before[3]);
    info.mount_point = unescape_mount_field(before[4]);
    info.options = before[5];
    info.fs_type = after[0];
    info.source = unescape_mount_field(after[1]);
    info.super_options = after[2];
    mounts.push_back(std::move(info));
  }
  return mounts;
}

std::optional<FilesystemSpaceInfo> read_filesystem_space(
    const std::string& mount_point,
    const std::string& options,
    const std::string& super_options) {
  struct statvfs st {};
  if (statvfs(mount_point.c_str(), &st) != 0) return std::nullopt;
  const unsigned long long fragment =
      st.f_frsize > 0 ? static_cast<unsigned long long>(st.f_frsize)
                      : static_cast<unsigned long long>(st.f_bsize);
  if (fragment == 0) return std::nullopt;
  FilesystemSpaceInfo info;
  info.block_size_bytes = static_cast<long long>(st.f_bsize);
  info.fragment_size_bytes = static_cast<long long>(fragment);
  info.total_bytes =
      static_cast<long long>(static_cast<unsigned long long>(st.f_blocks) * fragment);
  info.free_bytes =
      static_cast<long long>(static_cast<unsigned long long>(st.f_bfree) * fragment);
  info.available_bytes =
      static_cast<long long>(static_cast<unsigned long long>(st.f_bavail) * fragment);
  info.total_inodes = static_cast<long long>(st.f_files);
  info.free_inodes =
      info.total_inodes > 0 ? std::max(0LL, static_cast<long long>(st.f_ffree)) : 0;
  info.available_inodes =
      info.total_inodes > 0 ? std::max(0LL, static_cast<long long>(st.f_favail)) : 0;
  const auto has_ro_option = [](const std::string& opts) {
    size_t start = 0;
    while (start <= opts.size()) {
      const auto end = opts.find(',', start);
      const auto token = opts.substr(start, end == std::string::npos
                                                ? std::string::npos
                                                : end - start);
      if (token == "ro") return true;
      if (end == std::string::npos) break;
      start = end + 1;
    }
    return false;
  };
  bool read_only = has_ro_option(options) || has_ro_option(super_options);
#ifdef ST_RDONLY
  read_only = read_only || ((st.f_flag & ST_RDONLY) != 0);
#endif
  info.read_only = read_only;
  return info;
}

}  // namespace hwpersonal::platform::linux
