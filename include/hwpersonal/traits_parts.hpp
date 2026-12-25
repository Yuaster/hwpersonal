#pragma once

#include "hwpersonal/traits.hpp"

namespace hwpersonal::traits {

void append_cpu_arch(const FactLayer& facts, JsonValue& out);
void append_cpu_microarch(const FactLayer& facts, JsonValue& out);
void append_cpu_cores(const FactLayer& facts, JsonValue& out);
void append_cpu_mapping(const FactLayer& facts, JsonValue& out);
void append_smt(const FactLayer& facts, JsonValue& out);
void append_core_type(const FactLayer& facts, JsonValue& out);
void append_cpu_frequency(const FactLayer& facts, JsonValue& out);
void append_numa(const FactLayer& facts, JsonValue& out);
void append_cache_l1(const FactLayer& facts, JsonValue& out);
void append_cache_l1i(const FactLayer& facts, JsonValue& out);
void append_cache_l2(const FactLayer& facts, JsonValue& out);
void append_cache_l3(const FactLayer& facts, JsonValue& out);
void append_cache_other(const FactLayer& facts, JsonValue& out);
void append_isa_x86(const FactLayer& facts, JsonValue& out);
void append_isa_arm(const FactLayer& facts, JsonValue& out);

}  // namespace hwpersonal::traits
