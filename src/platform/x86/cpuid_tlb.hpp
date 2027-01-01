#pragma once

#include <vector>

#include "hwpersonal/platform/cpu.hpp"

namespace hwpersonal::platform::x86 {

// Returns deterministic or legacy x86 TLB entries. Uses CPUID leaf 18H when
// available, otherwise falls back to CPUID leaf 2 descriptors adapted from
// google/cpu_features GetX86CacheInfo(). Returns an empty vector on non-x86.
std::vector<TlbEntryInfo> read_x86_tlb_entries();

}  // namespace hwpersonal::platform::x86
