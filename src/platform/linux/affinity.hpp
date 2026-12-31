#pragma once

#include <vector>

#include "hwpersonal/platform/cpu.hpp"

namespace hwpersonal::platform::linux {

std::vector<int> read_allowed_cpus();
bool bind_current_thread_to_cpu(int cpu);

}  // namespace hwpersonal::platform::linux
