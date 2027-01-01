#pragma once

// Optional Linux-oriented capability and runtime interfaces.
//
// Keep this separate from hwpersonal/platform/api.hpp so generic CPU/ISA/NUMA
// consumers do not depend on procfs, cgroup, PSI, resctrl, perf_event_open or
// Linux mount/diskstat models. Non-Linux backends provide safe stub/empty
// implementations for collectors that compile across platforms.

#include "hwpersonal/platform/memory.hpp"
#include "hwpersonal/platform/pmu.hpp"
#include "hwpersonal/platform/runtime.hpp"
#include "hwpersonal/platform/storage.hpp"
