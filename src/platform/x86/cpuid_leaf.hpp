#pragma once

#include <cstdint>
#include <cstring>
#include <string>

#include "platform/x86/cpuid_portable.hpp"

namespace hwpersonal::platform::x86 {

// Shared CPUID leaf result and helpers used by all x86 backends.
struct Leaf {
  uint32_t eax = 0;
  uint32_t ebx = 0;
  uint32_t ecx = 0;
  uint32_t edx = 0;
};

inline Leaf cpuid_leaf(uint32_t leaf_id, uint32_t subleaf = 0) {
  Leaf leaf;
  detail::cpuid_count(leaf_id, subleaf, leaf.eax, leaf.ebx, leaf.ecx, leaf.edx);
  return leaf;
}

inline std::string read_vendor() {
  const Leaf leaf = cpuid_leaf(0, 0);
  char vendor[13] = {};
  std::memcpy(vendor, &leaf.ebx, 4);
  std::memcpy(vendor + 4, &leaf.edx, 4);
  std::memcpy(vendor + 8, &leaf.ecx, 4);
  return vendor;
}

}  // namespace hwpersonal::platform::x86
