#include "hwpersonal/traits_parts.hpp"

namespace hwpersonal::traits {

void append_memory_vm_runtime(const FactLayer& facts, JsonValue& out) {
  JsonValue vm = JsonValue::object();
  if (const auto* value = trait_fact_value(facts, "memory_vm_runtime.base_page_bytes")) {
    vm["base_page_bytes"] = *value;
  }
  if (const auto* value =
          trait_fact_value(facts, "memory_vm_runtime.transparent_hugepage")) {
    if (!value->is_null()) vm["transparent_hugepage"] = *value;
  }
  if (const auto* value = trait_fact_value(facts, "memory_vm_runtime.hugepages")) {
    if (!value->is_null()) vm["hugepages"] = *value;
  }
  if (const auto* value = trait_fact_value(facts, "memory_vm_runtime.zone_watermarks")) {
    if (value->is_array() && !value->empty()) {
      vm["zone_watermark_count"] = static_cast<int>(value->size());
      vm["zone_watermarks"] = *value;
    }
  }
  if (!vm.empty()) out["memory_vm_runtime"] = std::move(vm);
}

}  // namespace hwpersonal::traits
