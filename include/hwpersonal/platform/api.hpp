#pragma once

// Public, platform-independent hardware access interface.
// Collector, trait, topology, and application layers should include this
// facade instead of backend headers under platform/linux, platform/x86, or
// platform/arm64. Linux-oriented runtime/procfs/cgroup/PMU capabilities live
// in hwpersonal/platform/linux_capabilities.hpp.

#include "hwpersonal/platform/cpu.hpp"
#include "hwpersonal/platform/isa.hpp"
#include "hwpersonal/platform/numa.hpp"
#include "hwpersonal/platform/system.hpp"
