#include "hwpersonal/traits_parts.hpp"
#include "hwpersonal/utils/traits_helpers.hpp"

namespace hwpersonal::traits {

void append_cache_l2(const FactLayer& facts, JsonValue& out) {
  traits_helpers::append_cache_trait(facts, out, "cache_l2", false);
}

}  // namespace hwpersonal::traits
