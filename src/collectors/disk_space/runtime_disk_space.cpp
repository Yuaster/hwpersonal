/*
 * Runtime filesystem space facts. Mount-point parsing and statfs semantics
 * follow prometheus/node_exporter collector/filesystem_linux.go
 * (Apache-2.0; see docs/licenses/node-exporter-LICENSE and docs/sources.md).
 */

#include "hwpersonal/runtime_collectors.hpp"

#include <sys/statvfs.h>

#include <algorithm>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "hwpersonal/platform/linux/storage.hpp"

namespace hwpersonal {
namespace {

bool excluded_fs_type(const std::string& fs_type) {
  static const std::set<std::string> excluded = {
      "autofs",   "binfmt_misc", "bpf",        "cgroup",  "cgroup2",
      "configfs", "debugfs",     "devpts",     "devtmpfs", "fusectl",
      "hugetlbfs", "iso9660",    "mqueue",     "nsfs",    "overlay",
      "proc",     "procfs",      "pstore",     "rpc_pipefs", "securityfs",
      "selinuxfs", "squashfs",   "erofs",      "sysfs",   "tracefs",
      "tmpfs",    "9p",          "v9fs",       "fuse",    "fuseblk",
      "rootfs",   "nfs",         "nfs4",       "cifs",    "smb3",
      "glusterfs", "ceph",       "cephfs",     "virtiofs",
  };
  return excluded.find(fs_type) != excluded.end();
}

}  // namespace

DiskSpaceRuntimeCollector::DiskSpaceRuntimeCollector()
    : RuntimeCollectorBase("disk_space_runtime") {}

FactList DiskSpaceRuntimeCollector::run(
    const CollectionConfig& config,
    const RuntimeCollectionContext& context) const {
  FactList facts;
  const std::string collector = "disk_space_runtime";
  if (config.enabled(collector, "sample_window_ms")) {
    add_fact(facts, collector, "sample_window_ms", context.sample_window_ms, "ms",
             FactStatus::Ok, "runtime");
  }

  if (config.enabled(collector, "filesystems")) {
    std::map<std::pair<int, int>, std::string> block_names;
    for (const auto& device : platform::linux::read_block_devices()) {
      if (device.major >= 0 && device.minor >= 0) {
        block_names[{device.major, device.minor}] = device.name;
      }
    }

    JsonValue rows = JsonValue::array();
    for (const auto& mount : platform::linux::read_mount_info()) {
      if (mount.mount_point.empty() || excluded_fs_type(mount.fs_type)) continue;
      struct statvfs st {};
      if (statvfs(mount.mount_point.c_str(), &st) != 0) continue;
      const unsigned long long fragment =
          st.f_frsize > 0 ? static_cast<unsigned long long>(st.f_frsize)
                          : static_cast<unsigned long long>(st.f_bsize);
      if (fragment == 0) continue;
      const long long total_bytes =
          static_cast<long long>(static_cast<unsigned long long>(st.f_blocks) * fragment);
      const long long free_bytes =
          static_cast<long long>(static_cast<unsigned long long>(st.f_bfree) * fragment);
      const long long available_bytes =
          static_cast<long long>(static_cast<unsigned long long>(st.f_bavail) * fragment);
      const long long used_bytes = total_bytes - free_bytes;
      const bool read_only =
          (mount.options.find("ro") != std::string::npos &&
           (mount.options == "ro" ||
            mount.options.rfind("ro,", 0) == 0 ||
            mount.options.find(",ro") != std::string::npos)) ||
          (mount.super_options == "ro" ||
           mount.super_options.rfind("ro,", 0) == 0 ||
           mount.super_options.find(",ro") != std::string::npos);

      JsonValue row = JsonValue::object();
      row["device"] = mount.source;
      const auto block_it = block_names.find({mount.major, mount.minor});
      if (block_it != block_names.end()) row["block_device"] = block_it->second;
      row["mount_point"] = mount.mount_point;
      row["fs_type"] = mount.fs_type;
      row["major"] = mount.major;
      row["minor"] = mount.minor;
      row["read_only"] = read_only;
      row["block_size_bytes"] = static_cast<long long>(st.f_bsize);
      row["fragment_size_bytes"] = static_cast<long long>(fragment);
      row["total_bytes"] = total_bytes;
      row["free_bytes"] = free_bytes;
      row["available_bytes"] = available_bytes;
      row["used_bytes"] = used_bytes;
      row["used_percent"] =
          total_bytes > 0 ? static_cast<double>(used_bytes) * 100.0 /
                                static_cast<double>(total_bytes)
                          : 0.0;
      const long long total_inodes = static_cast<long long>(st.f_files);
      const long long free_inodes =
          total_inodes > 0 ? std::max(0LL, static_cast<long long>(st.f_ffree)) : 0;
      const long long available_inodes =
          total_inodes > 0 ? std::max(0LL, static_cast<long long>(st.f_favail)) : 0;
      const long long used_inodes =
          total_inodes > 0 ? std::max(0LL, total_inodes - free_inodes) : 0;
      row["total_inodes"] = total_inodes;
      row["free_inodes"] = free_inodes;
      row["available_inodes"] = available_inodes;
      row["used_inodes"] = used_inodes;
      row["inodes_used_percent"] =
          total_inodes > 0 ? static_cast<double>(used_inodes) * 100.0 /
                                 static_cast<double>(total_inodes)
                           : 0.0;
      rows.push_back(std::move(row));
    }
    if (!rows.empty()) {
      add_fact(facts, collector, "filesystems", std::move(rows), "table", FactStatus::Ok,
               "procfs:/proc/self/mountinfo,statvfs");
    } else {
      add_fact(facts, collector, "filesystems", nullptr, "table",
               FactStatus::NotAvailable, "procfs:/proc/self/mountinfo,statvfs");
    }
  }

  return facts;
}

}  // namespace hwpersonal
