#include <cstdint>
#include <vector>

#include "hwpersonal/platform/linux/memory.hpp"

namespace {

void put16(std::vector<unsigned char>& bytes, size_t offset, uint16_t value) {
  bytes[offset] = static_cast<unsigned char>(value & 0xFF);
  bytes[offset + 1] = static_cast<unsigned char>((value >> 8) & 0xFF);
}

}  // namespace

int main() {
  std::vector<unsigned char> dmi;

  // SMBIOS Type 17 (Memory Device): 16 GiB DDR5-4800, configured 4400 MT/s.
  {
    std::vector<unsigned char> record(0x29 + 2, 0);
    record[0] = 17;
    record[1] = 0x29;
    put16(record, 0x04, 1);  // physical memory array handle
    put16(record, 0x08, 72);
    put16(record, 0x0A, 64);
    put16(record, 0x0C, 16384);  // MiB
    record[0x0E] = 9;
    record[0x12] = 0x22;  // DDR5
    put16(record, 0x15, 4800);
    put16(record, 0x20, 4400);
    record[0x28] = 3;
    dmi.insert(dmi.end(), record.begin(), record.end());
  }

  // SMBIOS Type 37 (Memory Channel): one populated, one empty channel.
  for (unsigned char device_count : {1, 0}) {
    std::vector<unsigned char> record(8 + 2, 0);
    record[0] = 37;
    record[1] = 8;
    record[0x06] = device_count;
    dmi.insert(dmi.end(), record.begin(), record.end());
  }

  std::vector<unsigned char> terminator(4 + 2, 0);
  terminator[0] = 127;
  terminator[1] = 4;
  dmi.insert(dmi.end(), terminator.begin(), terminator.end());

  const auto dimms =
      hwpersonal::platform::linux::parse_smbios_memory_devices(dmi);
  if (!dimms || dimms->size() != 1) return 1;
  const auto& dimm = dimms->front();
  if (dimm.size_bytes != 16384LL * 1024LL * 1024LL) return 2;
  if (dimm.device_type_name != "DDR5") return 3;
  if (dimm.data_width_bits != 64) return 4;
  if (dimm.speed_mtps != 4800 || dimm.configured_speed_mtps != 4400) return 5;
  if (dimm.memory_technology != 3) return 6;

  const auto channels =
      hwpersonal::platform::linux::parse_smbios_memory_channel_count(dmi);
  if (!channels || *channels != 1) return 7;
  return 0;
}
