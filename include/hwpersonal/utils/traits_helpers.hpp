#pragma once

#include <string>

#include "hwpersonal/traits.hpp"

namespace hwpersonal::traits_helpers {

// Appends the shared cache trait projection. For L3 (include_l3_totals=true)
// it also mirrors total_size_bytes/instance_count/size_bytes_per_slice.
void append_cache_trait(const FactLayer& facts,
                        JsonValue& out,
                        const std::string& collector,
                        bool include_l3_totals);

}  // namespace hwpersonal::traits_helpers
