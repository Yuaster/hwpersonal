#pragma once

#include <map>
#include <string>

namespace hwpersonal::platform::x86 {

// Returns the x86 feature flags used by the static profile.
// On non-x86 builds, every flag is false.
std::map<std::string, bool> read_isa_flags();

}  // namespace hwpersonal::platform::x86
