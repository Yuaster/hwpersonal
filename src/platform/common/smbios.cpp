#include "hwpersonal/platform/memory.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace hwpersonal::platform {
namespace {

uint16_t le16(const std::vector<unsigned char>& data, size_t offset) {
  if (offset + 2 > data.size()) return 0;
  return static_cast<uint16_t>(data[offset] | (data[offset + 1] << 8));
}

uint32_t le32(const std::vector<unsigned char>& data, size_t offset) {
  if (offset + 4 > data.size()) return 0;
  return static_cast<uint32_t>(data[offset] | (data[offset + 1] << 8) |
                               (data[offset + 2] << 16) | (data[offset + 3] << 24));
}

uint64_t le64(const std::vector<unsigned char>& data, size_t offset) {
  if (offset + 8 > data.size()) return 0;
  uint64_t value = 0;
  for (int i = 7; i >= 0; --i) value = (value << 8) | data[offset + static_cast<size_t>(i)];
  return value;
}

std::string memory_type_name(int type) {
  switch (type) {
    case 0x12: return "DDR";
    case 0x13: return "DDR2";
    case 0x14: return "DDR2_FB_DIMM";
    case 0x18: return "DDR3";
    case 0x19: return "FBD2";
    case 0x1A: return "DDR4";
    case 0x1B: return "LPDDR";
    case 0x1C: return "LPDDR2";
    case 0x1D: return "LPDDR3";
    case 0x1E: return "LPDDR4";
    case 0x1F: return "LPDDR4X";
    case 0x20: return "HBM";
    case 0x21: return "HBM2";
    case 0x22: return "DDR5";
    case 0x23: return "LPDDR5";
    case 0x24: return "LPDDR5X";
    default: return "unknown";
  }
}

}  // namespace

std::optional<std::vector<DimmInfo>> parse_smbios_memory_devices(
    const std::vector<unsigned char>& data) {
  if (data.size() < 4) return std::nullopt;

  std::vector<DimmInfo> devices;
  size_t offset = 0;
  while (offset + 4 <= data.size()) {
    const unsigned char type = data[offset];
    const unsigned char length = data[offset + 1];
    if (type == 127) break;
    if (length < 4 || offset + length > data.size()) break;

    // Skip the string set at the end of the formatted structure.
    size_t strings_start = offset + length;
    if (strings_start + 1 < data.size() && data[strings_start] == 0 &&
        data[strings_start + 1] == 0) {
      strings_start += 2;
    } else {
      size_t p = strings_start;
      while (p < data.size() && data[p] != 0) {
        while (p < data.size() && data[p] != 0) ++p;
        if (p < data.size()) ++p;
      }
      if (p < data.size() && data[p] == 0) ++p;
      strings_start = p;
    }
    const size_t next_offset = strings_start;

    if (type == 17 && length >= 0x15) {
      DimmInfo dimm;
      const uint16_t data_width = le16(data, offset + 0x0A);
      const uint16_t size_raw = le16(data, offset + 0x0C);
      if (data_width != 0xFFFF) dimm.data_width_bits = data_width;
      if (length > 0x12) {
        dimm.device_type_id = data[offset + 0x12];
        dimm.device_type_name = memory_type_name(dimm.device_type_id);
      }
      if (length >= 0x17) {
        const uint16_t speed = le16(data, offset + 0x15);
        if (speed != 0 && speed != 0xFFFF) dimm.speed_mtps = speed;
      }
      if (size_raw == 0) {
        // Empty slot.
      } else if (size_raw == 0xFFFF) {
        // Unknown size; keep row without size_bytes.
      } else if (size_raw == 0x7FFF && length >= 0x20) {
        const uint32_t extended = le32(data, offset + 0x1C);
        if (extended != 0 && extended != 0xFFFFFFFFU) {
          dimm.size_bytes = static_cast<long long>(extended) * 1024LL * 1024LL;
        }
      } else if ((size_raw & 0x8000U) != 0) {
        dimm.size_bytes = static_cast<long long>(size_raw & 0x7FFFU) * 1024LL;
      } else {
        dimm.size_bytes = static_cast<long long>(size_raw) * 1024LL * 1024LL;
      }
      if (length >= 0x22) {
        const uint16_t configured_speed = le16(data, offset + 0x20);
        if (configured_speed != 0 && configured_speed != 0xFFFF) {
          dimm.configured_speed_mtps = configured_speed;
        }
      }
      if (length >= 0x29) dimm.memory_technology = data[offset + 0x28];
      if (length >= 0x44) {
        const uint64_t non_volatile = le64(data, offset + 0x34);
        const uint64_t volatile_size = le64(data, offset + 0x3C);
        if (non_volatile != 0 && non_volatile != UINT64_MAX) {
          dimm.non_volatile_size_bytes = static_cast<long long>(non_volatile);
        }
        if (volatile_size != 0 && volatile_size != UINT64_MAX) {
          dimm.volatile_size_bytes = static_cast<long long>(volatile_size);
        }
      }
      if (size_raw != 0) devices.push_back(std::move(dimm));
    }
    if (next_offset <= offset) break;
    offset = next_offset;
  }
  if (devices.empty()) return std::nullopt;
  return devices;
}


std::optional<int> parse_smbios_memory_channel_count(
    const std::vector<unsigned char>& data) {
  if (data.size() < 4) return std::nullopt;
  int total_channels = 0;
  int populated_channels = 0;
  size_t offset = 0;
  while (offset + 4 <= data.size()) {
    const unsigned char type = data[offset];
    const unsigned char length = data[offset + 1];
    if (type == 127) break;
    if (length < 4 || offset + length > data.size()) break;
    if (type == 37) {
      ++total_channels;
      if (length >= 0x07 && data[offset + 0x06] > 0) ++populated_channels;
    }
    size_t p = offset + length;
    if (p + 1 < data.size() && data[p] == 0 && data[p + 1] == 0) {
      p += 2;
    } else {
      while (p < data.size() && data[p] != 0) {
        while (p < data.size() && data[p] != 0) ++p;
        if (p < data.size()) ++p;
      }
      if (p < data.size() && data[p] == 0) ++p;
    }
    if (p <= offset) break;
    offset = p;
  }
  const int channels = populated_channels > 0 ? populated_channels : total_channels;
  if (channels <= 0) return std::nullopt;
  return channels;
}


}  // namespace hwpersonal::platform
