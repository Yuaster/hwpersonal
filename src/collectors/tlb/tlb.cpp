/*
 * Static TLB facts. x86 TLB detection is adapted from google/cpu_features
 * 0.11.0 GetX86CacheInfo() and extended with CPUID leaf 18H deterministic
 * TLB parameters. See docs/sources.md and docs/licenses/cpu-features-LICENSE.
 */

#include "hwpersonal/collectors.hpp"
#include "hwpersonal/platform/api.hpp"

#include <string>
#include <utility>
#include <vector>

namespace hwpersonal {

TlbCollector::TlbCollector() : CollectorBase("tlb") {}

FactList TlbCollector::run(const CollectionConfig& config) const {
  FactList facts;
  if (!config.enabled("tlb", "tlb_entries")) return facts;

  const auto entries = platform::read_tlb_entries();
  const auto architecture = platform::read_os_architecture();
  const bool x86 = architecture.name == "x86_64" || architecture.name == "i686" ||
                   architecture.name == "x86";
  const std::string default_source =
      x86 ? "cpuid:leaf_18,cpuid:leaf_2" : "platform:" + architecture.name;
  if (entries.empty()) {
    add_fact(facts, "tlb", "tlb_entries", nullptr, "table",
             x86 ? FactStatus::NotAvailable : FactStatus::Unsupported,
             default_source.c_str());
    return facts;
  }

  JsonValue rows = JsonValue::array();
  for (const auto& entry : entries) {
    JsonValue row = JsonValue::object();
    row["level"] = entry.level ? JsonValue(*entry.level) : JsonValue(nullptr);
    row["type"] = entry.type;

    JsonValue pages = JsonValue::array();
    for (long long page_size : entry.page_sizes_bytes) pages.push_back(page_size);
    row["page_sizes_bytes"] = std::move(pages);

    row["ways"] = entry.ways ? JsonValue(*entry.ways) : JsonValue(nullptr);
    row["sets"] = entry.sets ? JsonValue(*entry.sets) : JsonValue(nullptr);
    row["entries"] = entry.entries ? JsonValue(*entry.entries) : JsonValue(nullptr);
    row["fully_associative"] =
        entry.fully_associative ? JsonValue(*entry.fully_associative)
                                : JsonValue(nullptr);
    row["shared_logical_processors"] =
        entry.shared_logical_processors
            ? JsonValue(*entry.shared_logical_processors)
            : JsonValue(nullptr);
    rows.push_back(std::move(row));
  }
  const std::string source = entries.front().source.empty()
                                 ? default_source
                                 : entries.front().source;
  add_fact(facts, "tlb", "tlb_entries", std::move(rows), "table",
           FactStatus::Ok, source.c_str());
  return facts;
}

}  // namespace hwpersonal
