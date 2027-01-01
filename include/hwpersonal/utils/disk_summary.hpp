#pragma once

#include <map>
#include <set>
#include <string>

#include "hwpersonal/fact.hpp"

namespace hwpersonal::utils {

struct DiskDeviceSummary {
  int device_count = 0;
  int disk_count = 0;
  int partition_count = 0;
  int dm_count = 0;
  int md_count = 0;
  int rotational_disk_count = 0;
  int non_rotational_disk_count = 0;
  int nvme_disk_count = 0;
  long long total_capacity_bytes = 0;
  long long dm_capacity_bytes = 0;
  long long md_capacity_bytes = 0;
  long long min_disk_capacity_bytes = -1;
  long long max_disk_capacity_bytes = -1;
  std::map<std::string, int> transport_counts;
  std::set<int> numa_nodes;
};

// Summarizes disk_devices.devices using the shared physical-disk vs
// logical-device (dm/md) rules used by traits and topology projection.
DiskDeviceSummary summarize_disk_devices(const JsonValue* devices);

}  // namespace hwpersonal::utils
