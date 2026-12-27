#include "hwpersonal/traits_parts.hpp"

#include <algorithm>
#include <initializer_list>
#include <optional>
#include <string>
#include <vector>

namespace hwpersonal::traits {
namespace {

bool fact_bool(const FactLayer& facts, const std::string& path) {
  const auto* value = trait_fact_value(facts, path);
  return value != nullptr && value->is_boolean() && value->get<bool>();
}

bool any_flag(const FactLayer& facts,
              std::initializer_list<const char*> names,
              std::vector<std::string>* present = nullptr) {
  bool found = false;
  for (const char* name : names) {
    const bool x86 = fact_bool(facts, std::string("isa_x86.") + name);
    const bool arm = fact_bool(facts, std::string("isa_arm.") + name);
    if (x86 || arm) {
      found = true;
      if (present != nullptr) present->push_back(name);
    }
  }
  return found;
}

std::optional<double> optional_number(const JsonValue* value) {
  if (value == nullptr || !value->is_number()) return std::nullopt;
  return value->get<double>();
}

std::optional<double> max_frequency_khz(const FactLayer& facts) {
  const auto* value = trait_fact_value(facts, "cpu_frequency.per_cpu_max_frequency_khz");
  if (value == nullptr || !value->is_object()) return std::nullopt;
  std::optional<double> maximum;
  for (auto it = value->begin(); it != value->end(); ++it) {
    if (!it.value().is_number()) continue;
    const double item = it.value().get<double>();
    if (!maximum || item > *maximum) maximum = item;
  }
  return maximum;
}

JsonValue capability_entry(bool supported,
                           const std::vector<std::string>& instruction_flags) {
  JsonValue entry = JsonValue::object();
  entry["supported"] = supported;
  JsonValue flags = JsonValue::array();
  for (const auto& flag : instruction_flags) flags.push_back(flag);
  entry["instruction_flags"] = std::move(flags);
  return entry;
}

}  // namespace

void append_cpu_capability(const FactLayer& facts, JsonValue& out) {
  JsonValue capability = JsonValue::object();

  JsonValue data_types = JsonValue::object();
  std::vector<std::string> flags;
  auto add_type = [&](const char* name,
                      std::initializer_list<const char*> candidates) {
    flags.clear();
    const bool supported = any_flag(facts, candidates, &flags);
    data_types[name] = capability_entry(supported, flags);
  };
  add_type("fp32", {"avx512f", "avx2", "avx", "sse", "asimd", "sve", "sme"});
  add_type("fp16", {"avx512_fp16", "f16c", "fphp", "fp16", "svef16f16", "smef16f16"});
  add_type("bf16", {"avx512_bf16", "amx_bf16", "bf16", "svebf16", "sveebf16",
                    "smeb16b16", "smeb16f32"});
  add_type("int8", {"amx_int8", "avx512_vnni", "avx_vnni", "asimddp", "i8mm",
                    "svei8mm", "smei8i32", "smebi32i32", "smei16i32"});
  add_type("int4", {});
  add_type("fp8", {"f8cvt", "f8dp4", "f8dp2", "f8fma", "f8mm", "smef8f16",
                   "smef8f32", "smelutv2", "smesf8dp2", "smesf8dp4",
                   "smesf8fma"});
  capability["data_types"] = std::move(data_types);

  JsonValue memory_operations = JsonValue::object();
  auto add_operation = [&](const char* name,
                           std::initializer_list<const char*> candidates) {
    flags.clear();
    const bool supported = any_flag(facts, candidates, &flags);
    memory_operations[name] = capability_entry(supported, flags);
  };
  add_operation("gather_scatter", {"avx2", "avx512f", "avx512vbmi", "sve2", "sme"});
  add_operation("permute_lookup", {"avx512vbmi", "avx512vbmi2", "avx512_bitalg",
                                   "gfni", "sve2", "svebitperm", "smelutv2", "lut"});
  add_operation("reduction", {"avx512f", "avx512_vpopcntdq", "sve2", "asimd",
                              "smei16i32", "smebi32i32"});
  add_operation("strided_load", {"avx2", "avx512f", "asimd", "sve", "sve2"});
  capability["memory_operations"] = std::move(memory_operations);

  const bool x86_vector = fact_bool(facts, "isa_x86.avx512f") ||
                          fact_bool(facts, "isa_x86.avx2") ||
                          fact_bool(facts, "isa_x86.avx") ||
                          fact_bool(facts, "isa_x86.sse");
  const bool arm_vector = fact_bool(facts, "isa_arm.asimd") ||
                          fact_bool(facts, "isa_arm.sve") ||
                          fact_bool(facts, "isa_arm.fp");

  double lanes_fp32 = 1.0;
  if (fact_bool(facts, "isa_x86.avx512f")) {
    lanes_fp32 = 16.0;
  } else if (fact_bool(facts, "isa_x86.avx2") || fact_bool(facts, "isa_x86.avx")) {
    lanes_fp32 = 8.0;
  } else if (fact_bool(facts, "isa_x86.sse")) {
    lanes_fp32 = 4.0;
  } else if (const auto sve_vl =
                 optional_number(trait_fact_value(facts, "isa_arm.sve_vl_bytes"));
             sve_vl && *sve_vl > 0.0) {
    lanes_fp32 = *sve_vl / 4.0;
  } else if (fact_bool(facts, "isa_arm.asimd")) {
    lanes_fp32 = 4.0;
  }

  const double fma_units = (x86_vector || arm_vector) ? 2.0 : 1.0;
  const double fp32_ops = lanes_fp32 * 2.0 * fma_units;

  auto ops_or_null = [&](bool supported, double ops) -> JsonValue {
    if (!supported || ops <= 0.0) return JsonValue(nullptr);
    return JsonValue(ops);
  };

  JsonValue ops_per_cycle = JsonValue::object();
  ops_per_cycle["fp32"] = fp32_ops;
  const bool fp16_compute = fact_bool(facts, "isa_x86.avx512_fp16") ||
                            fact_bool(facts, "isa_arm.fphp") ||
                            fact_bool(facts, "isa_arm.fp16");
  ops_per_cycle["fp16"] = ops_or_null(fp16_compute, fp32_ops);
  const bool bf16_compute = fact_bool(facts, "isa_x86.avx512_bf16") ||
                            fact_bool(facts, "isa_x86.amx_bf16") ||
                            fact_bool(facts, "isa_arm.bf16") ||
                            fact_bool(facts, "isa_arm.svebf16");
  ops_per_cycle["bf16"] = ops_or_null(bf16_compute, fp32_ops);
  const bool int8_compute = fact_bool(facts, "isa_x86.amx_int8") ||
                            fact_bool(facts, "isa_x86.avx512_vnni") ||
                            fact_bool(facts, "isa_x86.avx_vnni") ||
                            fact_bool(facts, "isa_arm.asimddp") ||
                            fact_bool(facts, "isa_arm.i8mm") ||
                            fact_bool(facts, "isa_arm.svei8mm");
  ops_per_cycle["int8"] = ops_or_null(int8_compute, lanes_fp32 * 4.0 * fma_units);
  ops_per_cycle["int4"] = JsonValue(nullptr);
  const bool fp8_compute = fact_bool(facts, "isa_arm.f8dp4") ||
                           fact_bool(facts, "isa_arm.f8fma") ||
                           fact_bool(facts, "isa_arm.f8mm");
  ops_per_cycle["fp8"] = ops_or_null(fp8_compute, lanes_fp32 * fma_units);

  const auto physical_cores =
      optional_number(trait_fact_value(facts, "cpu_cores.physical_cores"));
  const auto frequency_khz = max_frequency_khz(facts);
  const std::optional<double> frequency_ghz =
      frequency_khz ? std::optional<double>(*frequency_khz / 1000000.0)
                    : std::nullopt;

  JsonValue peak_gflops = JsonValue::object();
  auto peak_value = [&](const char* precision) -> JsonValue {
    if (!physical_cores || !frequency_ghz) return JsonValue(nullptr);
    const auto ops = optional_number(&ops_per_cycle[precision]);
    if (!ops || *ops <= 0.0) return JsonValue(nullptr);
    return JsonValue(*physical_cores * *frequency_ghz * *ops);
  };
  for (const char* precision : {"fp32", "fp16", "bf16", "int8", "int4", "fp8"}) {
    peak_gflops[precision] = peak_value(precision);
  }

  JsonValue peak = JsonValue::object();
  peak["theoretical"] = true;
  peak["method"] = "analytical";
  if (physical_cores) peak["physical_cores"] = *physical_cores;
  if (frequency_ghz) peak["frequency_ghz"] = *frequency_ghz;
  peak["ops_per_cycle"] = std::move(ops_per_cycle);
  peak["peak_gflops"] = std::move(peak_gflops);
  peak["assumptions"] =
      "upper-bound SIMD estimate: 2 FMA units for vector ISA, 4 int8 lanes per "
      "32-bit lane, AMX/SME peak not modeled; frequency from static max-frequency facts";
  JsonValue missing = JsonValue::array();
  if (!physical_cores) missing.push_back("cpu_cores.physical_cores");
  if (!frequency_ghz) missing.push_back("cpu_frequency.per_cpu_max_frequency_khz");
  if (!missing.empty()) peak["missing_inputs"] = std::move(missing);
  capability["theoretical_peak"] = std::move(peak);

  out["cpu_capability"] = std::move(capability);
}

}  // namespace hwpersonal::traits
