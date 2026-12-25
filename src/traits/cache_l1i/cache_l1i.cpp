#include "hwpersonal/traits_parts.hpp"
#include "hwpersonal/utils/traits_helpers.hpp"

namespace hwpersonal::traits {

void append_cache_l1i(const FactLayer& facts, JsonValue& out) {
  traits_helpers::append_cache_trait(facts, out, "cache_l1i", false);
}

}  // namespace hwpersonal::traits
