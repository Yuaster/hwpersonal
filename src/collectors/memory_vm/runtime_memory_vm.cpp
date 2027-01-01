/*
 * Runtime virtual-memory facts: base page size, transparent hugepage policy,
 * global hugepage pools and per-node/zone watermarks.
 */

#include "hwpersonal/runtime_collectors.hpp"

#include <string>
#include <utility>
#include "hwpersonal/platform/api.hpp"
#include "hwpersonal/platform/linux_capabilities.hpp"


namespace hwpersonal {

MemoryVmRuntimeCollector::MemoryVmRuntimeCollector()
    : RuntimeCollectorBase("memory_vm_runtime") {}

FactList MemoryVmRuntimeCollector::run(
    const CollectionConfig& config,
    const RuntimeCollectionContext& context) const {
  FactList facts;
  const std::string collector = "memory_vm_runtime";
  if (config.enabled(collector, "sample_window_ms")) {
    add_fact(facts, collector, "sample_window_ms", context.sample_window_ms, "ms",
             FactStatus::Ok, "runtime");
  }

  const long long page_bytes = platform::page_size_bytes();
  if (config.enabled(collector, "base_page_bytes")) {
    if (page_bytes > 0) {
      add_fact(facts, collector, "base_page_bytes", page_bytes, "bytes", FactStatus::Ok,
               "sysconf(_SC_PAGESIZE)");
    } else {
      add_fact(facts, collector, "base_page_bytes", nullptr, "bytes",
               FactStatus::NotAvailable, "sysconf(_SC_PAGESIZE)");
    }
  }

  if (config.enabled(collector, "transparent_hugepage")) {
    if (const auto thp = platform::read_thp_info()) {
      JsonValue value = JsonValue::object();
      if (!thp->enabled.empty()) value["enabled"] = thp->enabled;
      if (!thp->defrag.empty()) value["defrag"] = thp->defrag;
      if (!thp->shmem_enabled.empty()) value["shmem_enabled"] = thp->shmem_enabled;
      add_fact(facts, collector, "transparent_hugepage", std::move(value), "table",
               FactStatus::Ok, "sysfs:/sys/kernel/mm/transparent_hugepage");
    } else {
      add_fact(facts, collector, "transparent_hugepage", nullptr, "table",
               FactStatus::NotAvailable, "sysfs:/sys/kernel/mm/transparent_hugepage");
    }
  }

  if (config.enabled(collector, "hugepages")) {
    const auto pools = platform::read_global_hugepage_pools();
    if (!pools.empty()) {
      JsonValue table = JsonValue::object();
      for (const auto& pool : pools) {
        if (pool.page_size_kb <= 0) continue;
        JsonValue row = JsonValue::object();
        row["page_size_bytes"] = pool.page_size_kb * 1024LL;
        if (pool.total_pages) row["total_pages"] = *pool.total_pages;
        if (pool.free_pages) row["free_pages"] = *pool.free_pages;
        if (pool.reserved_pages) row["reserved_pages"] = *pool.reserved_pages;
        if (pool.surplus_pages) row["surplus_pages"] = *pool.surplus_pages;
        if (pool.total_pages) {
          row["total_bytes"] = *pool.total_pages * pool.page_size_kb * 1024LL;
        }
        if (pool.free_pages) {
          row["free_bytes"] = *pool.free_pages * pool.page_size_kb * 1024LL;
        }
        table[std::to_string(pool.page_size_kb) + "kB"] = std::move(row);
      }
      if (!table.empty()) {
        add_fact(facts, collector, "hugepages", std::move(table), "table", FactStatus::Ok,
                 "sysfs:/sys/kernel/mm/hugepages/hugepages-*");
      } else {
        add_fact(facts, collector, "hugepages", nullptr, "table",
                 FactStatus::NotAvailable, "sysfs:/sys/kernel/mm/hugepages/hugepages-*");
      }
    } else {
      add_fact(facts, collector, "hugepages", nullptr, "table",
               FactStatus::NotAvailable, "sysfs:/sys/kernel/mm/hugepages/hugepages-*");
    }
  }

  if (config.enabled(collector, "zone_watermarks")) {
    const auto zones = platform::read_zone_watermarks(page_bytes);
    if (!zones.empty()) {
      JsonValue rows = JsonValue::array();
      for (const auto& zone : zones) {
        JsonValue row = JsonValue::object();
        row["node"] = zone.node;
        row["zone"] = zone.zone;
        if (zone.min_bytes) row["min_bytes"] = *zone.min_bytes;
        if (zone.low_bytes) row["low_bytes"] = *zone.low_bytes;
        if (zone.high_bytes) row["high_bytes"] = *zone.high_bytes;
        rows.push_back(std::move(row));
      }
      add_fact(facts, collector, "zone_watermarks", std::move(rows), "table",
               FactStatus::Ok, "procfs:/proc/zoneinfo");
    } else {
      add_fact(facts, collector, "zone_watermarks", nullptr, "table",
               FactStatus::NotAvailable, "procfs:/proc/zoneinfo");
    }
  }
  return facts;
}

}  // namespace hwpersonal
