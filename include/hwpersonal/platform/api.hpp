#pragma once

// Public, platform-independent hardware access interface.
// Collector, trait, topology, and application layers should include this
// facade instead of backend headers under platform/linux, platform/x86, or
// platform/arm64.

#include "hwpersonal/platform/cpu.hpp"
#include "hwpersonal/platform/isa.hpp"
#include "hwpersonal/platform/memory.hpp"
#include "hwpersonal/platform/numa.hpp"
#include "hwpersonal/platform/pmu.hpp"
#include "hwpersonal/platform/runtime.hpp"
#include "hwpersonal/platform/storage.hpp"
#include "hwpersonal/platform/system.hpp"
