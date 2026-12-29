#include "hwpersonal/traits_parts.hpp"

#include <set>
#include <string>

namespace hwpersonal::traits {
namespace {

std::string filesystem_identity(const JsonValue& row) {
  const auto block = row.find("block_device");
  if (block != row.end() && block->is_string() && !block->get<std::string>().empty()) {
    return "block:" + block->get<std::string>();
  }
  const auto major = row.find("major");
  const auto minor = row.find("minor");
  if (major != row.end() && major->is_number_integer() && minor != row.end() &&
      minor->is_number_integer()) {
    return "dev:" + std::to_string(major->get<long long>()) + ":" +
           std::to_string(minor->get<long long>());
  }
  const auto device = row.find("device");
  if (device != row.end() && device->is_string()) {
    return "device:" + device->get<std::string>();
  }
  return {};
}

}  // namespace

void append_disk_space_runtime(const FactLayer& facts, JsonValue& out) {
  JsonValue summary = JsonValue::object();
  if (const auto* value = trait_fact_value(facts, "disk_space_runtime.sample_window_ms")) {
    summary["sample_window_ms"] = *value;
  }
  if (const auto* filesystems = trait_fact_value(facts, "disk_space_runtime.filesystems");
      filesystems != nullptr && filesystems->is_array()) {
    long long total_bytes = 0;
    long long free_bytes = 0;
    long long available_bytes = 0;
    long long used_bytes = 0;
    int read_only_count = 0;
    int unique_filesystem_count = 0;
    std::set<std::string> seen;
    for (const auto& row : *filesystems) {
      if (!row.is_object()) continue;
      if (const auto ro = row.find("read_only");
          ro != row.end() && ro->is_boolean() && ro->get<bool>()) {
        ++read_only_count;
      }
      const std::string identity = filesystem_identity(row);
      if (!identity.empty() && !seen.insert(identity).second) continue;
      ++unique_filesystem_count;
      if (const auto it = row.find("total_bytes"); it != row.end() && it->is_number_integer()) {
        total_bytes += it->get<long long>();
      }
      if (const auto it = row.find("free_bytes"); it != row.end() && it->is_number_integer()) {
        free_bytes += it->get<long long>();
      }
      if (const auto it = row.find("available_bytes");
          it != row.end() && it->is_number_integer()) {
        available_bytes += it->get<long long>();
      }
      if (const auto it = row.find("used_bytes"); it != row.end() && it->is_number_integer()) {
        used_bytes += it->get<long long>();
      }
    }
    summary["mount_point_count"] = static_cast<int>(filesystems->size());
    summary["filesystem_count"] = unique_filesystem_count;
    summary["total_bytes"] = total_bytes;
    summary["free_bytes"] = free_bytes;
    summary["available_bytes"] = available_bytes;
    summary["used_bytes"] = used_bytes;
    summary["used_percent"] =
        total_bytes > 0 ? static_cast<double>(used_bytes) * 100.0 /
                              static_cast<double>(total_bytes)
                        : 0.0;
    summary["read_only_count"] = read_only_count;
  }
  if (!summary.empty()) out["disk_space_runtime"] = std::move(summary);
}

}  // namespace hwpersonal::traits
