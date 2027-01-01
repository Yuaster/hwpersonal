#include "hwpersonal/traits_parts.hpp"
#include "hwpersonal/utils/traits_helpers.hpp"

#include <algorithm>
#include <limits>
#include <map>
#include <set>
#include <string>

namespace hwpersonal::traits {

void append_tlb(const FactLayer& facts, JsonValue& out) {
  const auto* entries = trait_fact_value(facts, "tlb.tlb_entries");
  if (entries == nullptr || !entries->is_array() || entries->empty()) return;

  int count = 0;
  std::map<std::string, int> type_counts;
  std::set<long long> page_sizes;
  long long min_entries = std::numeric_limits<long long>::max();
  long long max_entries = std::numeric_limits<long long>::min();
  bool has_entries = false;

  for (const auto& row : *entries) {
    if (!row.is_object()) continue;
    ++count;
    if (const auto type = row.find("type");
        type != row.end() && type->is_string()) {
      ++type_counts[type->get<std::string>()];
    }
    if (const auto pages = row.find("page_sizes_bytes");
        pages != row.end() && pages->is_array()) {
      for (const auto& page : *pages) {
        if (page.is_number_integer()) page_sizes.insert(page.get<long long>());
      }
    }
    if (const auto value = row.find("entries");
        value != row.end() && value->is_number_integer()) {
      const long long entries_count = value->get<long long>();
      min_entries = std::min(min_entries, entries_count);
      max_entries = std::max(max_entries, entries_count);
      has_entries = true;
    }
  }
  if (count == 0) return;

  JsonValue tlb = JsonValue::object();
  tlb["tlb_entry_count"] = count;
  JsonValue types = JsonValue::object();
  for (const auto& [type, type_count] : type_counts) types[type] = type_count;
  tlb["type_counts"] = std::move(types);
  JsonValue pages = JsonValue::array();
  for (long long page_size : page_sizes) pages.push_back(page_size);
  if (!pages.empty()) tlb["page_sizes_bytes"] = std::move(pages);
  if (has_entries) {
    tlb["min_entries"] = min_entries;
    tlb["max_entries"] = max_entries;
  }
  out["tlb"] = std::move(tlb);
}

}  // namespace hwpersonal::traits
