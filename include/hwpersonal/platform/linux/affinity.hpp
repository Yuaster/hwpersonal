#pragma once

#include <vector>

namespace hwpersonal::platform::linux {

// Dynamic CPU-set reader for the current process (hwloc-adapted; BSD-3-Clause;
// see docs/licenses/hwloc-COPYING).
std::vector<int> read_allowed_cpus();

}  // namespace hwpersonal::platform::linux
