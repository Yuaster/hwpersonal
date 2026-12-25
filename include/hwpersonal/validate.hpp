#pragma once

#include <string>
#include <vector>

#include "hwpersonal/fact.hpp"

namespace hwpersonal {

// Validates the structural consistency of a fact layer before it is handed
// to downstream consumers.
std::vector<std::string> validate_fact_layer(const FactLayer& layer);

}  // namespace hwpersonal
