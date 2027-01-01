#pragma once

namespace hwpersonal::platform {

using RuntimeSampleMask = unsigned;

inline constexpr RuntimeSampleMask kSampleProcStat = 1u << 0;
inline constexpr RuntimeSampleMask kSampleCgroupCpuStat = 1u << 1;
inline constexpr RuntimeSampleMask kSampleDiskstats = 1u << 2;
inline constexpr RuntimeSampleMask kSampleCgroupIoStat = 1u << 3;
inline constexpr RuntimeSampleMask kSampleAll =
    kSampleProcStat | kSampleCgroupCpuStat | kSampleDiskstats | kSampleCgroupIoStat;

}  // namespace hwpersonal::platform
