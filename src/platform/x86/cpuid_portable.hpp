#pragma once

#include <cstdint>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__x86_64__) || defined(__i386__)
#include <sched.h>
#endif

#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
#include <intrin.h>
#elif defined(__x86_64__) || defined(__i386__)
#include <cpuid.h>
#endif

#if defined(_WIN32)
// Minimal sched affinity compatibility for the CPUID topology fallback.
using cpu_set_t = DWORD_PTR;
inline std::size_t CPU_ALLOC_SIZE(int) { return sizeof(DWORD_PTR); }
inline cpu_set_t* CPU_ALLOC(int) { return new cpu_set_t(0); }
inline void CPU_FREE(cpu_set_t* set) { delete set; }
inline void CPU_ZERO_S(std::size_t, cpu_set_t* set) { *set = 0; }
inline void CPU_SET_S(int cpu, std::size_t, cpu_set_t* set) {
  if (cpu >= 0 && cpu < 64) *set |= (static_cast<DWORD_PTR>(1) << cpu);
}
inline int sched_getaffinity(int, std::size_t, cpu_set_t* set) {
  DWORD_PTR process_mask = 0;
  DWORD_PTR system_mask = 0;
  if (!::GetProcessAffinityMask(::GetCurrentProcess(), &process_mask, &system_mask)) {
    return -1;
  }
  *set = process_mask;
  return 0;
}
inline int sched_setaffinity(int, std::size_t, const cpu_set_t* set) {
  return ::SetThreadAffinityMask(::GetCurrentThread(), *set) != 0 ? 0 : -1;
}
#endif

namespace hwpersonal::platform::x86::detail {

inline void cpuid_count(std::uint32_t leaf,
                        std::uint32_t subleaf,
                        std::uint32_t& eax,
                        std::uint32_t& ebx,
                        std::uint32_t& ecx,
                        std::uint32_t& edx) {
#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
  int regs[4] = {0, 0, 0, 0};
  __cpuidex(regs, static_cast<int>(leaf), static_cast<int>(subleaf));
  eax = static_cast<std::uint32_t>(regs[0]);
  ebx = static_cast<std::uint32_t>(regs[1]);
  ecx = static_cast<std::uint32_t>(regs[2]);
  edx = static_cast<std::uint32_t>(regs[3]);
#elif defined(__x86_64__) || defined(__i386__)
  __cpuid_count(leaf, subleaf, eax, ebx, ecx, edx);
#else
  eax = ebx = ecx = edx = 0;
#endif
}

inline std::uint64_t xgetbv_value(std::uint32_t index = 0) {
#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
  return static_cast<std::uint64_t>(_xgetbv(index));
#elif defined(__x86_64__) || defined(__i386__)
  std::uint32_t eax = 0;
  std::uint32_t edx = 0;
  __asm__ volatile(".byte 0x0F, 0x01, 0xd0" : "=a"(eax), "=d"(edx) : "c"(index));
  return (static_cast<std::uint64_t>(edx) << 32) | eax;
#else
  (void)index;
  return 0;
#endif
}

inline std::uint32_t xgetbv_eax() {
  return static_cast<std::uint32_t>(xgetbv_value(0) & 0xFFFFFFFFULL);
}

}  // namespace hwpersonal::platform::x86::detail
