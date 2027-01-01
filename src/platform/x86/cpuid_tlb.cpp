/*
 * Copyright 2017 Google LLC
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *
 * Static TLB detection adapted from google/cpu_features 0.11.0:
 * - include/cpu_features_cache_info.h
 * - src/impl_x86__base_implementation.inl GetCacheLevelInfo(),
 *   ParseLeaf2(), GetX86CacheInfo()
 *
 * CPUID leaf 18H deterministic TLB parsing follows the Intel SDM layout.
 * See docs/licenses/cpu-features-LICENSE and docs/sources.md.
 */

#include "platform/x86/cpuid_tlb.hpp"

#include <cstdint>
#include <cstring>
#include <set>
#include <string>
#include <utility>

#include "platform/x86/cpuid_leaf.hpp"

namespace hwpersonal::platform::x86 {
namespace {

#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)

struct LegacyTlbDescriptor {
  uint8_t descriptor;
  const char* type;
  long long page_size_bytes;
  int ways;
  int entries;
};

// TLB descriptors from google/cpu_features GetCacheLevelInfo().
constexpr LegacyTlbDescriptor kLegacyTlbDescriptors[] = {
    {0x01, "tlb", 4 * 1024LL, 4, 32},
    {0x02, "tlb", 4 * 1024LL * 1024LL, 0xFF, 2},
    {0x03, "tlb", 4 * 1024LL, 4, 64},
    {0x04, "tlb", 4 * 1024LL * 1024LL, 4, 8},
    {0x05, "tlb", 4 * 1024LL * 1024LL, 4, 32},
    {0x0B, "tlb", 4 * 1024LL * 1024LL, 4, 4},
    {0x4F, "tlb", 4 * 1024LL, -1, 32},
    {0x50, "tlb", 4 * 1024LL, -1, 64},
    {0x51, "tlb", 4 * 1024LL, -1, 128},
    {0x52, "tlb", 4 * 1024LL, -1, 256},
    {0x55, "tlb", 2 * 1024LL * 1024LL, 0xFF, 7},
    {0x56, "tlb", 4 * 1024LL * 1024LL, 4, 16},
    {0x57, "tlb", 4 * 1024LL, 4, 16},
    {0x59, "tlb", 4 * 1024LL, 0xFF, 16},
    {0x5A, "tlb", 2 * 1024LL * 1024LL, 4, 32},
    {0x5B, "tlb", 4 * 1024LL, -1, 64},
    {0x5C, "tlb", 4 * 1024LL, -1, 128},
    {0x5D, "tlb", 4 * 1024LL, -1, 256},
    {0x61, "tlb", 4 * 1024LL, 0xFF, 48},
    {0x63, "tlb", 2 * 1024LL * 1024LL, 4, 4},
    {0x76, "tlb", 2 * 1024LL * 1024LL, 0xFF, 8},
    {0xA0, "data", 4 * 1024LL, 0xFF, 32},
    {0xB0, "tlb", 4 * 1024LL, 4, 128},
    {0xB1, "tlb", 2 * 1024LL * 1024LL, 4, 8},
    {0xB2, "tlb", 4 * 1024LL, 4, 64},
    {0xB3, "tlb", 4 * 1024LL, 4, 128},
    {0xB4, "tlb", 4 * 1024LL, 4, 256},
    {0xB5, "tlb", 4 * 1024LL, 8, 64},
    {0xB6, "tlb", 4 * 1024LL, 8, 128},
    {0xBA, "tlb", 4 * 1024LL, 4, 64},
    {0xC0, "tlb", 4 * 1024LL, 4, 8},
    {0xC1, "shared", 4 * 1024LL, 8, 1024},
    {0xC2, "data", 4 * 1024LL, 4, 16},
    {0xC3, "shared", 4 * 1024LL, 6, 1536},
    {0xCA, "shared", 4 * 1024LL, 4, 512},
};

const LegacyTlbDescriptor* find_legacy_descriptor(uint8_t descriptor) {
  for (const auto& item : kLegacyTlbDescriptors) {
    if (item.descriptor == descriptor) return &item;
  }
  return nullptr;
}

std::string leaf18_type_name(uint32_t type) {
  switch (type) {
    case 1:
      return "data";
    case 2:
      return "instruction";
    case 3:
      return "shared";
    case 4:
      return "load_only";
    case 5:
      return "store_only";
    default:
      return {};
  }
}

std::vector<TlbEntryInfo> read_leaf18_tlbs() {
  std::vector<TlbEntryInfo> result;
  const Leaf leaf_0 = cpuid_leaf(0, 0);
  if (leaf_0.eax < 0x18U) return result;

  const Leaf header = cpuid_leaf(0x18, 0);
  uint32_t max_subleaf = header.eax;
  if (max_subleaf > 31U) max_subleaf = 31U;
  for (uint32_t subleaf = 1; subleaf <= max_subleaf; ++subleaf) {
    const Leaf leaf = cpuid_leaf(0x18, subleaf);
    const uint32_t raw_type = leaf.edx & 0x1fU;
    const std::string type = leaf18_type_name(raw_type);
    if (type.empty()) continue;

    TlbEntryInfo entry;
    entry.type = type;
    entry.source = "cpuid:leaf_18";

    const uint32_t level = (leaf.edx >> 5) & 0x7U;
    if (level > 0) entry.level = static_cast<int>(level);

    const uint32_t flags = leaf.ebx;
    if ((flags & (1U << 0)) != 0U) entry.page_sizes_bytes.push_back(4LL * 1024LL);
    if ((flags & (1U << 1)) != 0U) entry.page_sizes_bytes.push_back(2LL * 1024LL * 1024LL);
    if ((flags & (1U << 2)) != 0U) entry.page_sizes_bytes.push_back(4LL * 1024LL * 1024LL);
    if ((flags & (1U << 3)) != 0U) entry.page_sizes_bytes.push_back(1024LL * 1024LL * 1024LL);

    const uint32_t ways = (flags >> 16) & 0xffffU;
    if (ways > 0) entry.ways = static_cast<int>(ways);
    if (leaf.ecx > 0) entry.sets = static_cast<long long>(leaf.ecx);
    if (ways > 0 && leaf.ecx > 0) {
      entry.entries = static_cast<long long>(ways) * static_cast<long long>(leaf.ecx);
    }
    entry.fully_associative = ((leaf.edx >> 8) & 1U) != 0U;
    const uint32_t shared = ((leaf.edx >> 14) & 0xfffU);
    entry.shared_logical_processors = static_cast<int>(shared + 1U);
    result.push_back(std::move(entry));
  }
  return result;
}

std::vector<TlbEntryInfo> read_leaf2_tlbs() {
  std::vector<TlbEntryInfo> result;
  Leaf leaf = cpuid_leaf(2, 0);
  // AL is the descriptor count/validity byte, not a descriptor itself.
  leaf.eax &= 0xFFFFFF00U;
  if ((leaf.eax & 0x80000000U) != 0U) leaf.eax = 0;
  if ((leaf.ebx & 0x80000000U) != 0U) leaf.ebx = 0;
  if ((leaf.ecx & 0x80000000U) != 0U) leaf.ecx = 0;
  if ((leaf.edx & 0x80000000U) != 0U) leaf.edx = 0;

  unsigned char raw[16] = {};
  std::memcpy(raw, &leaf, sizeof(raw));
  std::set<uint8_t> seen;
  for (unsigned char descriptor : raw) {
    if (descriptor == 0 || !seen.insert(descriptor).second) continue;
    const auto* item = find_legacy_descriptor(descriptor);
    if (item == nullptr) continue;
    TlbEntryInfo entry;
    entry.type = item->type;
    if (item->page_size_bytes > 0) {
      entry.page_sizes_bytes.push_back(item->page_size_bytes);
    }
    if (item->ways == 0xFF) {
      entry.fully_associative = true;
    } else if (item->ways > 0) {
      entry.ways = item->ways;
      entry.fully_associative = false;
    }
    if (item->entries > 0) entry.entries = item->entries;
    entry.source = "cpuid:leaf_2";
    result.push_back(std::move(entry));
  }
  return result;
}

#endif

}  // namespace

std::vector<TlbEntryInfo> read_x86_tlb_entries() {
  std::vector<TlbEntryInfo> result;
#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
  result = read_leaf18_tlbs();
  if (result.empty()) {
    result = read_leaf2_tlbs();
  }
#endif
  return result;
}

}  // namespace hwpersonal::platform::x86
