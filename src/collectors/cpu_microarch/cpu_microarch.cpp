#include "hwpersonal/collectors.hpp"

#include <map>
#include <string>
#include <utility>

#include "hwpersonal/platform/api.hpp"

namespace hwpersonal {
namespace {

JsonValue registers_json(const platform::VectorRegistersInfo& info) {
  JsonValue registers = JsonValue::object();
  registers["register_file_count"] = info.register_file_count;
  registers["register_file_width_bits"] = info.register_file_width_bits;
  for (const auto& [name, cls] : info.registers) {
    JsonValue entry = JsonValue::object();
    entry["supported"] = cls.supported;
    entry["count"] = cls.supported ? cls.count : 0;
    entry["width_bits"] = cls.width_bits;
    entry["total_bytes"] =
        cls.supported ? cls.count * cls.width_bits / 8 : 0;
    registers[name] = std::move(entry);
  }
  return registers;
}

}  // namespace

CpuMicroarchCollector::CpuMicroarchCollector() : CollectorBase("cpu_microarch") {}

FactList CpuMicroarchCollector::run(const CollectionConfig& config) const {
  FactList facts;
  const auto identity = platform::read_cpu_identity();
  const auto vector = platform::read_vector_registers();
  const auto amx = platform::read_amx_tile_info();

  if (config.enabled("cpu_microarch", "microarchitecture")) {
    const std::string source =
        identity.source.empty() ? "platform" : identity.source;
    add_fact(facts, "cpu_microarch", "microarchitecture", identity.microarchitecture,
             "enum", identity.supported ? FactStatus::Ok : FactStatus::Unsupported,
             source);
  }
  if (config.enabled("cpu_microarch", "vector_registers")) {
    if (vector.available) {
      add_fact(facts, "cpu_microarch", "vector_registers",
               registers_json(vector), "table", FactStatus::Ok,
               vector.source.empty() ? "platform" : vector.source);
    } else {
      const std::string source =
          vector.source.empty() ? "platform" : vector.source;
      add_fact(facts, "cpu_microarch", "vector_registers", nullptr, "table",
               FactStatus::Unsupported, source);
    }
  }
  if (config.enabled("cpu_microarch", "amx_tile")) {
    if (amx.hardware_supported) {
      JsonValue tile = JsonValue::object();
      tile["hardware_supported"] = true;
      tile["max_palette"] = amx.info.max_palette;
      tile["palette"] = 1;
      tile["tile_registers"] = amx.info.tile_registers;
      tile["max_rows"] = amx.info.max_rows;
      tile["bytes_per_row"] = amx.info.bytes_per_row;
      tile["bytes_per_tile"] = amx.info.bytes_per_tile;
      tile["total_tile_bytes"] = amx.info.total_tile_bytes;
      tile["tile_config_bytes"] = 64;
      add_fact(facts, "cpu_microarch", "amx_tile", std::move(tile), "table",
               FactStatus::Ok, amx.source);
    } else if (amx.architecture_supported) {
      add_fact(facts, "cpu_microarch", "amx_tile", nullptr, "table",
               FactStatus::NotAvailable, amx.source);
    } else {
      add_fact(facts, "cpu_microarch", "amx_tile", nullptr, "table",
               FactStatus::Unsupported, "platform");
    }
  }
  return facts;
}

}  // namespace hwpersonal
