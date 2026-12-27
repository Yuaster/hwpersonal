#pragma once

#include <initializer_list>
#include <set>
#include <string>
#include <vector>

#include "hwpersonal/traits.hpp"

namespace hwpersonal::traits_helpers {

// Appends the shared cache trait projection. For L3 (include_l3_totals=true)
// it also mirrors total_size_bytes/instance_count/size_bytes_per_slice.
void append_cache_trait(const FactLayer& facts,
                        JsonValue& out,
                        const std::string& collector,
                        bool include_l3_totals);

// Copies selected fact values (skipping missing/null facts) from one collector
// into a trait object. Keys are copied under output_prefix unless empty.
void copy_trait_fields(const FactLayer& facts,
                       JsonValue& out,
                       const std::string& collector,
                       std::initializer_list<const char*> metrics,
                       const std::string& output_prefix = "");

// Summarizes an object of numeric values as {count, min, max, avg[, sum]}.
// Returns an empty object when no numeric values exist.
JsonValue numeric_map_summary(const JsonValue* value, bool include_sum = false);

// Returns a JSON array containing the sorted set values.
JsonValue sorted_string_array(const std::set<std::string>& values);

// Runs a registered feature list against one FactLayer and records scheduling
// and per-feature error information. Shared by static and runtime traits buses.
void run_trait_features(const std::vector<TraitsFeatureEntry>& features,
                        const FactLayer& facts,
                        JsonValue& out,
                        std::vector<std::string>& scheduled,
                        std::vector<std::string>& errors);

}  // namespace hwpersonal::traits_helpers
