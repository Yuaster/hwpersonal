#pragma once

#include "hwpersonal/fact.hpp"

namespace hwpersonal {

// Normalizes timestamps, version and fact ordering for deterministic
// downstream processing.
void normalize_fact_layer(FactLayer& layer);

}  // namespace hwpersonal
