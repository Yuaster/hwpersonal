#include "hwpersonal/traits_parts.hpp"

namespace hwpersonal::traits {

void append_cpu_arch(const FactLayer& facts, JsonValue& out) {
  JsonValue arch = JsonValue::object();
  if (const auto* value = trait_fact_value(facts, "cpu_arch.isa_architecture")) {
    arch["isa_architecture"] = *value;
  }
  if (const auto* value = trait_fact_value(facts, "cpu_arch.bit_width")) {
    arch["bit_width"] = *value;
  }
  if (const auto* value = trait_fact_value(facts, "cpu_arch.endianness")) {
    arch["endianness"] = *value;
  }
  if (!arch.empty()) {
    out["cpu_arch"] = std::move(arch);
  }
}

}  // namespace hwpersonal::traits
