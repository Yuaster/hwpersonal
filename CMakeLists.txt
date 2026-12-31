cmake_minimum_required(VERSION 3.16)

project(hwpersonal VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(nlohmann_json CONFIG REQUIRED)

set(HWPERSONAL_SOURCES
    src/core/fact/fact.cpp
    src/core/persistence/fact_persistence.cpp
    src/core/output/json.cpp
    src/core/normalize/fact_normalizer.cpp
    src/core/validate/fact_validator.cpp
    src/core/merge/fact_merge.cpp
    src/core/registry/registry.cpp
    src/config/config.cpp
    src/utils/json_helpers.cpp
    src/utils/cache_helpers.cpp
    src/utils/traits_helpers.cpp
    src/utils/file_io.cpp
    src/app/fact_dispatch_bus.cpp
    src/app/runtime_fact_dispatch_bus.cpp
    src/app/topology_dispatch_bus.cpp
    src/app/traits_dispatch_bus.cpp
    src/app/runtime_traits_dispatch_bus.cpp
    src/app/complete_traits_dispatch_bus.cpp
    src/topology/topology_builder.cpp
    src/cli/cli.cpp
    src/collectors/cpu_arch/cpu_arch.cpp
    src/collectors/cpu_microarch/cpu_microarch.cpp
    src/collectors/cpu_cores/cpu_cores.cpp
    src/collectors/cpu_mapping/cpu_mapping.cpp
    src/collectors/smt/smt.cpp
    src/collectors/core_type/core_type.cpp
    src/collectors/cpu_frequency/cpu_frequency.cpp
    src/collectors/cpu_mapping/runtime_isolation.cpp
    src/collectors/cpu_mapping/runtime_virtualization.cpp
    src/collectors/cpu_cores/runtime_quota.cpp
    src/collectors/cpu_cores/runtime_utilization.cpp
    src/collectors/cache_l3/runtime_resctrl.cpp
    src/collectors/numa/numa.cpp
    src/collectors/numa/runtime_numa.cpp
    src/collectors/cpu_microarch/runtime_capability.cpp
    src/collectors/cpu_performance/runtime_benchmark.cpp
    src/collectors/cache_l1/cache_l1.cpp
    src/collectors/cache_l2/cache_l2.cpp
    src/collectors/cache_l3/cache_l3.cpp
    src/collectors/cache_other/cache_other.cpp
    src/collectors/isa_x86/isa_x86.cpp
    src/collectors/isa_arm/isa_arm.cpp
    src/collectors/disk_devices/disk_devices.cpp
    src/collectors/disk_io/runtime_disk_io.cpp
    src/collectors/disk_space/runtime_disk_space.cpp
    src/collectors/disk_health/runtime_disk_health.cpp
    src/collectors/disk_performance/runtime_disk_benchmark.cpp
    src/collectors/memory_topology/memory_topology.cpp
    src/collectors/memory_devices/memory_devices.cpp
    src/collectors/memory_capacity/runtime_memory_capacity.cpp
    src/collectors/memory_pressure/runtime_memory_pressure.cpp
    src/collectors/memory_vm/runtime_memory_vm.cpp
    src/collectors/memory_performance/runtime_memory_benchmark.cpp
    src/traits/traits_builder.cpp
    src/traits/cpu_arch/cpu_arch.cpp
    src/traits/cpu_microarch/cpu_microarch.cpp
    src/traits/cpu_cores/cpu_cores.cpp
    src/traits/cpu_mapping/cpu_mapping.cpp
    src/traits/smt/smt.cpp
    src/traits/core_type/core_type.cpp
    src/traits/cpu_frequency/cpu_frequency.cpp
    src/traits/numa/numa.cpp
    src/traits/cache_l1/cache_l1.cpp
    src/traits/cache_l2/cache_l2.cpp
    src/traits/cache_l3/cache_l3.cpp
    src/traits/cache_other/cache_other.cpp
    src/traits/isa_x86/isa_x86.cpp
    src/traits/isa_arm/isa_arm.cpp
    src/traits/cpu_mapping/runtime_virtualization.cpp
    src/traits/cpu_mapping/runtime_isolation.cpp
    src/traits/cpu_cores/runtime_quota.cpp
    src/traits/cpu_cores/runtime_utilization.cpp
    src/traits/cache_l3/runtime_resctrl.cpp
    src/traits/cpu_microarch/runtime_capability.cpp
    src/traits/cpu_performance/runtime_benchmark.cpp
    src/traits/numa/runtime_numa.cpp
    src/traits/cpu_capability/cpu_capability.cpp
    src/traits/disk_devices/disk_devices.cpp
    src/traits/disk_io/runtime_disk_io.cpp
    src/traits/disk_space/runtime_disk_space.cpp
    src/traits/disk_health/runtime_disk_health.cpp
    src/traits/disk_performance/runtime_disk_performance.cpp
    src/traits/memory_topology/memory_topology.cpp
    src/traits/memory_devices/memory_devices.cpp
    src/traits/memory_capacity/runtime_memory_capacity.cpp
    src/traits/memory_pressure/runtime_memory_pressure.cpp
    src/traits/memory_vm/runtime_memory_vm.cpp
    src/traits/memory_performance/runtime_memory_performance.cpp
    src/traits/combined_cpu/combined_cpu.cpp
)

set(HWPERSONAL_PLATFORM_SOURCES
    src/platform/common/runtime_sample_cache.cpp
    src/platform/common/smbios.cpp
)
if(WIN32)
    list(APPEND HWPERSONAL_PLATFORM_SOURCES
        src/platform/windows/platform_api.cpp
        src/platform/windows/isa.cpp
    )
elseif(UNIX AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    list(APPEND HWPERSONAL_PLATFORM_SOURCES
        src/platform/linux/sysfs.cpp
        src/platform/linux/affinity.cpp
        src/platform/linux/numa.cpp
        src/platform/linux/runtime.cpp
        src/platform/linux/runtime_cpu.cpp
        src/platform/linux/runtime_devices.cpp
        src/platform/linux/storage.cpp
        src/platform/linux/memory.cpp
        src/platform/linux/pmu.cpp
        src/platform/linux/platform_api.cpp
        src/platform/linux/isa.cpp
    )
else()
    message(FATAL_ERROR "Unsupported platform: implement hwpersonal::platform API under src/platform/<platform>/")
endif()
list(APPEND HWPERSONAL_PLATFORM_SOURCES
    src/platform/x86/cpuid.cpp
    src/platform/x86/cpuid_cache.cpp
    src/platform/x86/cpuid_topology.cpp
    src/platform/x86/cpu_identity.cpp
    src/platform/arm64/hwcap.cpp
    src/platform/arm64/cpu_identity.cpp
)
list(APPEND HWPERSONAL_SOURCES ${HWPERSONAL_PLATFORM_SOURCES})

add_library(hwpersonal_core STATIC ${HWPERSONAL_SOURCES})
target_include_directories(hwpersonal_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_include_directories(hwpersonal_core PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_compile_definitions(hwpersonal_core PUBLIC
    HWPERSONAL_VERSION="${PROJECT_VERSION}"
)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(hwpersonal_core PUBLIC -Wall -Wextra)
endif()
target_link_libraries(hwpersonal_core PUBLIC nlohmann_json::nlohmann_json)

# Default entry remains the standard Linux/POSIX main; Windows uses the
# Unicode-aware CLI entry under src/cli/cli_windows.cpp.
if(WIN32)
    add_executable(hwpersonal
        src/cli/cli_windows.cpp
    )
else()
    add_executable(hwpersonal
        src/main.cpp
    )
endif()
target_link_libraries(hwpersonal PRIVATE hwpersonal_core)

enable_testing()

set(HWPERSONAL_TEST_COLLECTORS
    cpu_arch
    cpu_microarch
    cpu_cores
    cpu_mapping
    smt
    core_type
    cpu_frequency
    numa
    cache_l1
    cache_l2
    cache_l3
    cache_other
    disk_devices
    memory_topology
    memory_devices
)

if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$")
    list(APPEND HWPERSONAL_TEST_COLLECTORS isa_x86)
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
    list(APPEND HWPERSONAL_TEST_COLLECTORS isa_arm)
endif()

if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$")
    add_executable(hwpersonal_platform_fallback_test
        tests/unit/platform_fallback_test.cpp
    )
    target_link_libraries(hwpersonal_platform_fallback_test PRIVATE hwpersonal_core)
    target_include_directories(hwpersonal_platform_fallback_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
    )
    add_test(NAME platform_fallback COMMAND hwpersonal_platform_fallback_test)
endif()

add_executable(hwpersonal_memory_platform_test
    tests/unit/memory_platform_test.cpp
)
target_link_libraries(hwpersonal_memory_platform_test PRIVATE hwpersonal_core)
add_test(NAME memory_platform COMMAND hwpersonal_memory_platform_test)

add_executable(hwpersonal_fact_dispatch_bus_test
    tests/unit/fact_dispatch_bus_test.cpp
)
target_link_libraries(hwpersonal_fact_dispatch_bus_test PRIVATE hwpersonal_core)
add_test(NAME fact_dispatch_bus COMMAND hwpersonal_fact_dispatch_bus_test)

add_executable(hwpersonal_config_parse_test
    tests/unit/config_parse_test.cpp
)
target_link_libraries(hwpersonal_config_parse_test PRIVATE hwpersonal_core)
add_test(NAME config_parse COMMAND hwpersonal_config_parse_test)

add_executable(hwpersonal_facts_fixture_test
    tests/unit/facts_fixture_test.cpp
)
target_link_libraries(hwpersonal_facts_fixture_test PRIVATE hwpersonal_core)
add_test(NAME facts_fixture COMMAND hwpersonal_facts_fixture_test)
set_tests_properties(facts_fixture PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
)

add_executable(hwpersonal_merge_normalize_test
    tests/unit/merge_normalize_test.cpp
)
target_link_libraries(hwpersonal_merge_normalize_test PRIVATE hwpersonal_core)
add_test(NAME merge_normalize COMMAND hwpersonal_merge_normalize_test)

add_executable(hwpersonal_traits_test
    tests/unit/traits_test.cpp
)
target_link_libraries(hwpersonal_traits_test PRIVATE hwpersonal_core)
add_test(NAME traits COMMAND hwpersonal_traits_test)
set_tests_properties(traits PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
)

add_executable(hwpersonal_runtime_dispatch_bus_test
    tests/unit/runtime_dispatch_bus_test.cpp
)
target_link_libraries(hwpersonal_runtime_dispatch_bus_test PRIVATE hwpersonal_core)
add_test(NAME runtime_dispatch_bus COMMAND hwpersonal_runtime_dispatch_bus_test)
set_tests_properties(runtime_dispatch_bus PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
)

add_executable(hwpersonal_topology_dispatch_bus_test
    tests/unit/topology_dispatch_bus_test.cpp
)
target_link_libraries(hwpersonal_topology_dispatch_bus_test PRIVATE hwpersonal_core)
add_test(NAME topology_dispatch_bus COMMAND hwpersonal_topology_dispatch_bus_test)
set_tests_properties(topology_dispatch_bus PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
)

add_executable(hwpersonal_traits_dispatch_test
    tests/unit/traits_dispatch_test.cpp
)
target_link_libraries(hwpersonal_traits_dispatch_test PRIVATE hwpersonal_core)
add_test(NAME traits_dispatch COMMAND hwpersonal_traits_dispatch_test)
set_tests_properties(traits_dispatch PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
)

add_executable(hwpersonal_runtime_traits_dispatch_test
    tests/unit/runtime_traits_dispatch_test.cpp
)
target_link_libraries(hwpersonal_runtime_traits_dispatch_test PRIVATE hwpersonal_core)
add_test(NAME runtime_traits_dispatch COMMAND hwpersonal_runtime_traits_dispatch_test)
set_tests_properties(runtime_traits_dispatch PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
)

add_executable(hwpersonal_complete_traits_dispatch_test
    tests/unit/complete_traits_dispatch_test.cpp
)
target_link_libraries(hwpersonal_complete_traits_dispatch_test PRIVATE hwpersonal_core)
add_test(NAME complete_traits_dispatch COMMAND hwpersonal_complete_traits_dispatch_test)
set_tests_properties(complete_traits_dispatch PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
)

foreach(collector IN LISTS HWPERSONAL_TEST_COLLECTORS)
    add_test(
        NAME "collector_${collector}"
        COMMAND hwpersonal --config "${CMAKE_CURRENT_SOURCE_DIR}/config/collectors.json"
                           --collector "${collector}"
    )
    set_tests_properties("collector_${collector}" PROPERTIES
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    )
endforeach()

add_test(
    NAME "collector_all"
    COMMAND hwpersonal --config "${CMAKE_CURRENT_SOURCE_DIR}/config/collectors.json"
)
set_tests_properties("collector_all" PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
)

add_test(
    NAME "runtime_request"
    COMMAND hwpersonal runtime --config "${CMAKE_CURRENT_SOURCE_DIR}/config/metrics.json"
                                --mode request --sample-window-ms 0
)
set_tests_properties("runtime_request" PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
)

add_test(
    NAME "runtime_timed"
    COMMAND hwpersonal runtime --config "${CMAKE_CURRENT_SOURCE_DIR}/config/metrics.json"
                                --mode timed --interval-ms 5 --count 2 --sample-window-ms 0
)
set_tests_properties("runtime_timed" PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
)

add_test(
    NAME "runtime_traits"
    COMMAND hwpersonal runtime-traits
                --config "${CMAKE_CURRENT_SOURCE_DIR}/config/metrics.json"
                --sample-window-ms 0
)
set_tests_properties("runtime_traits" PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
)

add_test(
    NAME "complete_traits"
    COMMAND hwpersonal complete-traits
                --config "${CMAKE_CURRENT_SOURCE_DIR}/config/collectors.json"
                --metrics-config "${CMAKE_CURRENT_SOURCE_DIR}/config/metrics.json"
                --sample-window-ms 0
)
set_tests_properties("complete_traits" PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
)

add_test(
    NAME "topology"
    COMMAND hwpersonal topology --config "${CMAKE_CURRENT_SOURCE_DIR}/config/collectors.json"
)
set_tests_properties("topology" PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
)
