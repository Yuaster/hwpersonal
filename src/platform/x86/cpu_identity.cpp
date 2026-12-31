/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * Portions of this file are adapted from google/cpu_features v0.11.0:
 *   src/impl_x86__base_implementation.inl (GetX86Microarchitecture)
 *
 * Copyright 2017 Google LLC
 * Copyright 2020 Intel Corporation
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *    http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 * See docs/licenses/cpu-features-LICENSE.
 */

#include "hwpersonal/platform/x86/cpu_identity.hpp"

#include <cstdint>
#include <cstring>
#include <string>

#include "hwpersonal/platform/x86/cpuid_portable.hpp"

namespace hwpersonal::platform::x86 {
namespace {

#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)

struct Leaf {
  uint32_t eax, ebx, ecx, edx;
};

Leaf cpuid_leaf(uint32_t leaf_id, uint32_t subleaf) {
  Leaf leaf{};
  detail::cpuid_count(leaf_id, subleaf, leaf.eax, leaf.ebx, leaf.ecx, leaf.edx);
  return leaf;
}

// Upstream CPUID encoding helper.
#define CPUID(FAMILY, MODEL) ((((FAMILY) & 0xFF) << 8) | ((MODEL) & 0xFF))

// Adapted verbatim from cpu_features GetX86Microarchitecture(), with
// upstream enum returns mapped to lower-case identifier strings.
std::string detect_x86_microarchitecture(const X86CpuIdentity& info) {
  if (info.vendor == "GenuineIntel") {
    switch (CPUID(info.family, info.model)) {
      case CPUID(0x04, 0x01):
      case CPUID(0x04, 0x02):
      case CPUID(0x04, 0x03):
      case CPUID(0x04, 0x04):
      case CPUID(0x04, 0x05):
      case CPUID(0x04, 0x07):
      case CPUID(0x04, 0x08):
      case CPUID(0x04, 0x09):
        // https://en.wikichip.org/wiki/intel/microarchitectures/80486
        return "intel_80486";
      case CPUID(0x05, 0x01):
      case CPUID(0x05, 0x02):
      case CPUID(0x05, 0x04):
      case CPUID(0x05, 0x07):
      case CPUID(0x05, 0x08):
        // https://en.wikichip.org/wiki/intel/microarchitectures/p5
        return "intel_p5";
      case CPUID(0x05, 0x09):
      case CPUID(0x05, 0x0A):
        // https://en.wikichip.org/wiki/intel/quark
        return "intel_lakemont";
      case CPUID(0x06, 0x1C):  // Intel(R) Atom(TM) CPU 230 @ 1.60GHz
      case CPUID(0x06, 0x35):
      case CPUID(0x06, 0x36):
      case CPUID(0x06, 0x70):  // https://en.wikichip.org/wiki/intel/atom/230
        // https://en.wikipedia.org/wiki/Bonnell_(microarchitecture)
        return "intel_atom_bnl";
      case CPUID(0x06, 0x37):
      case CPUID(0x06, 0x4C):
        // https://en.wikipedia.org/wiki/Silvermont
        return "intel_atom_smt";
      case CPUID(0x06, 0x5C):
        // https://en.wikipedia.org/wiki/Goldmont
        return "intel_atom_gmt";
      case CPUID(0x06, 0x7A):
        // https://en.wikichip.org/wiki/intel/microarchitectures/goldmont_plus
        return "intel_atom_gmt_plus";
      case CPUID(0x06, 0x8A):
      case CPUID(0x06, 0x96):
      case CPUID(0x06, 0x9C):
        // https://en.wikichip.org/wiki/intel/microarchitectures/tremont
        return "intel_atom_tmt";
      case CPUID(0x06, 0x0E):
      case CPUID(0x06, 0x0F):
      case CPUID(0x06, 0x16):
        // https://en.wikipedia.org/wiki/Intel_Core_(microarchitecture)
        return "intel_core";
      case CPUID(0x06, 0x17):
      case CPUID(0x06, 0x1D):
        // https://en.wikipedia.org/wiki/Penryn_(microarchitecture)
        return "intel_pnr";
      case CPUID(0x06, 0x1A):
      case CPUID(0x06, 0x1E):
      case CPUID(0x06, 0x1F):
      case CPUID(0x06, 0x2E):
        // https://en.wikipedia.org/wiki/Nehalem_(microarchitecture)
        return "intel_nhm";
      case CPUID(0x06, 0x25):
      case CPUID(0x06, 0x2C):
      case CPUID(0x06, 0x2F):
        // https://en.wikipedia.org/wiki/Westmere_(microarchitecture)
        return "intel_wsm";
      case CPUID(0x06, 0x2A):
      case CPUID(0x06, 0x2D):
        // https://en.wikipedia.org/wiki/Sandy_Bridge#Models_and_steppings
        return "intel_snb";
      case CPUID(0x06, 0x3A):
      case CPUID(0x06, 0x3E):
        // https://en.wikipedia.org/wiki/Ivy_Bridge_(microarchitecture)#Models_and_steppings
        return "intel_ivb";
      case CPUID(0x06, 0x3C):
      case CPUID(0x06, 0x3F):
      case CPUID(0x06, 0x45):
      case CPUID(0x06, 0x46):
        // https://en.wikipedia.org/wiki/Haswell_(microarchitecture)
        return "intel_hsw";
      case CPUID(0x06, 0x3D):
      case CPUID(0x06, 0x47):
      case CPUID(0x06, 0x4F):
      case CPUID(0x06, 0x56):
        // https://en.wikipedia.org/wiki/Broadwell_(microarchitecture)
        return "intel_bdw";
      case CPUID(0x06, 0x4E):
      case CPUID(0x06, 0x5E):
        // https://en.wikipedia.org/wiki/Skylake_(microarchitecture)
        return "intel_skl";
      case CPUID(0x06, 0x55):
        if (info.stepping >= 6 && info.stepping <= 7) {
          // https://en.wikipedia.org/wiki/Cascade_Lake_(microprocessor)
          return "intel_ccl";
        }
        return "intel_skl";
      case CPUID(0x06, 0x66):
        // https://en.wikipedia.org/wiki/Cannon_Lake_(microarchitecture)
        return "intel_cnl";
      case CPUID(0x06, 0x7D):  // client
      case CPUID(0x06, 0x7E):  // client
      case CPUID(0x06, 0x9D):  // NNP-I
      case CPUID(0x06, 0x6A):  // server
      case CPUID(0x06, 0x6C):  // server
        // https://en.wikipedia.org/wiki/Ice_Lake_(microprocessor)
        return "intel_icl";
      case CPUID(0x06, 0x8C):
      case CPUID(0x06, 0x8D):
        // https://en.wikipedia.org/wiki/Tiger_Lake_(microarchitecture)
        return "intel_tgl";
      case CPUID(0x06, 0x8F):
        // https://en.wikipedia.org/wiki/Sapphire_Rapids
        return "intel_spr";
      case CPUID(0x06, 0x8E):
        switch (info.stepping) {
          case 9:
            return "intel_kbl";  // https://en.wikipedia.org/wiki/Kaby_Lake
          case 10:
            return "intel_cfl";  // https://en.wikipedia.org/wiki/Coffee_Lake
          case 11:
            return "intel_whl";  // https://en.wikipedia.org/wiki/Whiskey_Lake_(microarchitecture)
          case 12:
            return "intel_cml";  // https://en.wikichip.org/wiki/intel/microarchitectures/comet_lake
          default:
            return "unknown";
        }
      case CPUID(0x06, 0x9E):
        if (info.stepping > 9) {
          // https://en.wikipedia.org/wiki/Coffee_Lake
          return "intel_cfl";
        } else {
          // https://en.wikipedia.org/wiki/Kaby_Lake
          return "intel_kbl";
        }
      case CPUID(0x06, 0x97):
      case CPUID(0x06, 0x9A):
      case CPUID(0x06, 0xBE):
        // https://en.wikichip.org/wiki/intel/microarchitectures/alder_lake
        return "intel_adl";
      case CPUID(0x06, 0xA5):
      case CPUID(0x06, 0xA6):
        // https://en.wikichip.org/wiki/intel/microarchitectures/comet_lake
        return "intel_cml";
      case CPUID(0x06, 0xA7):
        // https://en.wikichip.org/wiki/intel/microarchitectures/rocket_lake
        return "intel_rcl";
      case CPUID(0x06, 0xB7):
      case CPUID(0x06, 0xBA):
      case CPUID(0x06, 0xBF):
        // https://en.wikichip.org/wiki/intel/microarchitectures/raptor_lake
        return "intel_rpl";
      case CPUID(0x06, 0xBD):
        // https://github.com/torvalds/linux/blob/70eda68668d1476b459b64e69b8f36659fa9dfa8/arch/x86/include/asm/intel-family.h#L151
        return "intel_lnl";
      case CPUID(0x06, 0xC5):
      case CPUID(0x06, 0xC6):
      case CPUID(0x06, 0xB5):
        // https://github.com/torvalds/linux/blob/70eda68668d1476b459b64e69b8f36659fa9dfa8/arch/x86/include/asm/intel-family.h#L147
        return "intel_arl";
      case CPUID(0x06, 0x85):
        // https://en.wikichip.org/wiki/intel/microarchitectures/knights_mill
        return "intel_knights_m";
      case CPUID(0x06, 0x57):
        // https://en.wikichip.org/wiki/intel/microarchitectures/knights_landing
        return "intel_knights_l";
      case CPUID(0x0B, 0x00):
        // https://en.wikichip.org/wiki/intel/microarchitectures/knights_ferry
        return "intel_knights_f";
      case CPUID(0x0B, 0x01):
        // https://en.wikichip.org/wiki/intel/microarchitectures/knights_corner
        return "intel_knights_c";
      case CPUID(0x0F, 0x01):
      case CPUID(0x0F, 0x02):
      case CPUID(0x0F, 0x03):
      case CPUID(0x0F, 0x04):
      case CPUID(0x0F, 0x06):
        // https://en.wikichip.org/wiki/intel/microarchitectures/netburst
        return "intel_netburst";
      default:
        return "unknown";
    }
  }
  if (info.vendor == "CentaurHauls") {
    switch (CPUID(info.family, info.model)) {
      case CPUID(0x06, 0x0F):
      case CPUID(0x06, 0x19):
        // https://en.wikichip.org/wiki/zhaoxin/microarchitectures/zhangjiang
        return "zhaoxin_zhangjiang";
      case CPUID(0x07, 0x1B):
        // https://en.wikichip.org/wiki/zhaoxin/microarchitectures/wudaokou
        return "zhaoxin_wudaokou";
      case CPUID(0x07, 0x3B):
        // https://en.wikichip.org/wiki/zhaoxin/microarchitectures/lujiazui
        return "zhaoxin_lujiazui";
      case CPUID(0x07, 0x5B):
        return "zhaoxin_yongfeng";
      default:
        return "unknown";
    }
  }
  if (info.vendor == "  Shanghai  ") {
    switch (CPUID(info.family, info.model)) {
      case CPUID(0x06, 0x0F):
      case CPUID(0x06, 0x19):
        // https://en.wikichip.org/wiki/zhaoxin/microarchitectures/zhangjiang
        return "zhaoxin_zhangjiang";
      case CPUID(0x07, 0x1B):
        // https://en.wikichip.org/wiki/zhaoxin/microarchitectures/wudaokou
        return "zhaoxin_wudaokou";
      case CPUID(0x07, 0x3B):
        // https://en.wikichip.org/wiki/zhaoxin/microarchitectures/lujiazui
        return "zhaoxin_lujiazui";
      case CPUID(0x07, 0x5B):
        return "zhaoxin_yongfeng";
      default:
        return "unknown";
    }
  }
  if (info.vendor == "AuthenticAMD") {
    switch (CPUID(info.family, info.model)) {
      // https://en.wikichip.org/wiki/amd/cpuid
      case CPUID(0xF, 0x04):
      case CPUID(0xF, 0x05):
      case CPUID(0xF, 0x07):
      case CPUID(0xF, 0x08):
      case CPUID(0xF, 0x0C):
      case CPUID(0xF, 0x0E):
      case CPUID(0xF, 0x0F):
      case CPUID(0xF, 0x14):
      case CPUID(0xF, 0x15):
      case CPUID(0xF, 0x17):
      case CPUID(0xF, 0x18):
      case CPUID(0xF, 0x1B):
      case CPUID(0xF, 0x1C):
      case CPUID(0xF, 0x1F):
      case CPUID(0xF, 0x21):
      case CPUID(0xF, 0x23):
      case CPUID(0xF, 0x24):
      case CPUID(0xF, 0x25):
      case CPUID(0xF, 0x27):
      case CPUID(0xF, 0x2B):
      case CPUID(0xF, 0x2C):
      case CPUID(0xF, 0x2F):
      case CPUID(0xF, 0x41):
      case CPUID(0xF, 0x43):
      case CPUID(0xF, 0x48):
      case CPUID(0xF, 0x4B):
      case CPUID(0xF, 0x4C):
      case CPUID(0xF, 0x4F):
      case CPUID(0xF, 0x5D):
      case CPUID(0xF, 0x5F):
      case CPUID(0xF, 0x68):
      case CPUID(0xF, 0x6B):
      case CPUID(0xF, 0x6F):
      case CPUID(0xF, 0x7F):
      case CPUID(0xF, 0xC1):
        return "amd_hammer";
      case CPUID(0x10, 0x02):
      case CPUID(0x10, 0x04):
      case CPUID(0x10, 0x05):
      case CPUID(0x10, 0x06):
      case CPUID(0x10, 0x08):
      case CPUID(0x10, 0x09):
      case CPUID(0x10, 0x0A):
        return "amd_k10";
      case CPUID(0x11, 0x03):
        // http://developer.amd.com/wordpress/media/2012/10/41788.pdf
        return "amd_k11";
      case CPUID(0x12, 0x00):
      case CPUID(0x12, 0x01):
        // https://www.amd.com/system/files/TechDocs/44739_12h_Rev_Gd.pdf
        return "amd_k12";
      case CPUID(0x14, 0x00):
      case CPUID(0x14, 0x01):
      case CPUID(0x14, 0x02):
        // https://www.amd.com/system/files/TechDocs/47534_14h_Mod_00h-0Fh_Rev_Guide.pdf
        return "amd_bobcat";
      case CPUID(0x15, 0x01):
        // https://en.wikichip.org/wiki/amd/microarchitectures/bulldozer
        return "amd_bulldozer";
      case CPUID(0x15, 0x02):
      case CPUID(0x15, 0x10):
      case CPUID(0x15, 0x11):
      case CPUID(0x15, 0x13):
        // https://en.wikichip.org/wiki/amd/microarchitectures/piledriver
        // https://www.amd.com/system/files/TechDocs/48931_15h_Mod_10h-1Fh_Rev_Guide.pdf
        return "amd_piledriver";
      case CPUID(0x15, 0x30):
      case CPUID(0x15, 0x38):
        // https://en.wikichip.org/wiki/amd/microarchitectures/steamroller
        return "amd_streamroller";
      case CPUID(0x15, 0x60):
      case CPUID(0x15, 0x65):
      case CPUID(0x15, 0x70):
        // https://en.wikichip.org/wiki/amd/microarchitectures/excavator
        return "amd_excavator";
      case CPUID(0x16, 0x00):
      case CPUID(0x16, 0x26):
        return "amd_jaguar";
      case CPUID(0x16, 0x30):
        return "amd_puma";
      case CPUID(0x17, 0x01):
      case CPUID(0x17, 0x11):
      case CPUID(0x17, 0x18):
      case CPUID(0x17, 0x20):
        // https://en.wikichip.org/wiki/amd/microarchitectures/zen
        return "amd_zen";
      case CPUID(0x17, 0x08):
        // https://en.wikichip.org/wiki/amd/microarchitectures/zen%2B
        return "amd_zen_plus";
      case CPUID(0x17, 0x31):
      case CPUID(0x17, 0x47):
      case CPUID(0x17, 0x60):
      case CPUID(0x17, 0x68):
      case CPUID(0x17, 0x71):
      case CPUID(0x17, 0x84):
      case CPUID(0x17, 0x90):
      case CPUID(0x17, 0x98):
      case CPUID(0x17, 0xA0):
        // https://en.wikichip.org/wiki/amd/microarchitectures/zen_2
        return "amd_zen2";
      case CPUID(0x19, 0x00):
      case CPUID(0x19, 0x01):
      case CPUID(0x19, 0x08):
      case CPUID(0x19, 0x21):
      case CPUID(0x19, 0x30):
      case CPUID(0x19, 0x40):
      case CPUID(0x19, 0x44):
      case CPUID(0x19, 0x50):
        // https://en.wikichip.org/wiki/amd/microarchitectures/zen_3
        return "amd_zen3";
      case CPUID(0x19, 0x10):
      case CPUID(0x19, 0x11):
      case CPUID(0x19, 0x61):
      case CPUID(0x19, 0x74):
        // https://en.wikichip.org/wiki/amd/microarchitectures/zen_4
        return "amd_zen4";
      // Breithorn
      case CPUID(0x1A, 0x00):
      case CPUID(0x1A, 0x01):
      case CPUID(0x1A, 0x02):
      case CPUID(0x1A, 0x03):
      case CPUID(0x1A, 0x04):
      case CPUID(0x1A, 0x05):
      case CPUID(0x1A, 0x06):
      case CPUID(0x1A, 0x07):
      case CPUID(0x1A, 0x08):
      case CPUID(0x1A, 0x09):
      case CPUID(0x1A, 0x0A):
      case CPUID(0x1A, 0x0B):
      case CPUID(0x1A, 0x0C):
      case CPUID(0x1A, 0x0D):
      case CPUID(0x1A, 0x0E):
      case CPUID(0x1A, 0x0F):
      // Breithorn-dense
      case CPUID(0x1A, 0x10):
      case CPUID(0x1A, 0x11):
      case CPUID(0x1A, 0x12):
      case CPUID(0x1A, 0x13):
      case CPUID(0x1A, 0x14):
      case CPUID(0x1A, 0x15):
      case CPUID(0x1A, 0x16):
      case CPUID(0x1A, 0x17):
      case CPUID(0x1A, 0x18):
      case CPUID(0x1A, 0x19):
      case CPUID(0x1A, 0x1A):
      case CPUID(0x1A, 0x1B):
      case CPUID(0x1A, 0x1C):
      case CPUID(0x1A, 0x1D):
      case CPUID(0x1A, 0x1E):
      case CPUID(0x1A, 0x1F):
      // Strix 1
      case CPUID(0x1A, 0x20):
      case CPUID(0x1A, 0x21):
      case CPUID(0x1A, 0x22):
      case CPUID(0x1A, 0x23):
      case CPUID(0x1A, 0x24):
      case CPUID(0x1A, 0x25):
      case CPUID(0x1A, 0x26):
      case CPUID(0x1A, 0x27):
      case CPUID(0x1A, 0x28):
      case CPUID(0x1A, 0x29):
      case CPUID(0x1A, 0x2A):
      case CPUID(0x1A, 0x2B):
      case CPUID(0x1A, 0x2C):
      case CPUID(0x1A, 0x2D):
      case CPUID(0x1A, 0x2E):
      case CPUID(0x1A, 0x2F):
      // Strix 2
      case CPUID(0x1A, 0x30):
      case CPUID(0x1A, 0x31):
      case CPUID(0x1A, 0x32):
      case CPUID(0x1A, 0x33):
      case CPUID(0x1A, 0x34):
      case CPUID(0x1A, 0x35):
      case CPUID(0x1A, 0x36):
      case CPUID(0x1A, 0x37):
      // Strix 3
      case CPUID(0x1A, 0x38):
      case CPUID(0x1A, 0x39):
      case CPUID(0x1A, 0x3A):
      case CPUID(0x1A, 0x3B):
      case CPUID(0x1A, 0x3C):
      case CPUID(0x1A, 0x3D):
      case CPUID(0x1A, 0x3E):
      case CPUID(0x1A, 0x3F):
      // Granite ridge
      case CPUID(0x1A, 0x40):
      case CPUID(0x1A, 0x41):
      case CPUID(0x1A, 0x42):
      case CPUID(0x1A, 0x43):
      case CPUID(0x1A, 0x44):
      case CPUID(0x1A, 0x45):
      case CPUID(0x1A, 0x46):
      case CPUID(0x1A, 0x47):
      case CPUID(0x1A, 0x48):
      case CPUID(0x1A, 0x49):
      case CPUID(0x1A, 0x4A):
      case CPUID(0x1A, 0x4B):
      case CPUID(0x1A, 0x4C):
      case CPUID(0x1A, 0x4D):
      case CPUID(0x1A, 0x4E):
      case CPUID(0x1A, 0x4F):
      // Krackan1
      case CPUID(0x1A, 0x60):
      case CPUID(0x1A, 0x61):
      case CPUID(0x1A, 0x62):
      case CPUID(0x1A, 0x63):
      case CPUID(0x1A, 0x64):
      case CPUID(0x1A, 0x65):
      case CPUID(0x1A, 0x66):
      case CPUID(0x1A, 0x67):
      case CPUID(0x1A, 0x68):
      case CPUID(0x1A, 0x69):
      case CPUID(0x1A, 0x6A):
      case CPUID(0x1A, 0x6B):
      case CPUID(0x1A, 0x6C):
      case CPUID(0x1A, 0x6D):
      case CPUID(0x1A, 0x6E):
      case CPUID(0x1A, 0x6F):
      // Sarlak
      case CPUID(0x1A, 0x70):
      case CPUID(0x1A, 0x71):
      case CPUID(0x1A, 0x72):
      case CPUID(0x1A, 0x73):
      case CPUID(0x1A, 0x74):
      case CPUID(0x1A, 0x75):
      case CPUID(0x1A, 0x76):
      case CPUID(0x1A, 0x77):
      // Annapurna
      case CPUID(0x1A, 0xD0):
      case CPUID(0x1A, 0xD1):
      case CPUID(0x1A, 0xD2):
      case CPUID(0x1A, 0xD3):
      case CPUID(0x1A, 0xD4):
      case CPUID(0x1A, 0xD5):
      case CPUID(0x1A, 0xD6):
      case CPUID(0x1A, 0xD7):
        // https://github.com/llvm/llvm-project/blob/c998fcb0d1757309656ee0dfe4f2aa8dcf06aecc/llvm/lib/TargetParser/Host.cpp#L1328
        return "amd_zen5";
      default:
        return "unknown";
    }
  }
  if (info.vendor == "HygonGenuine") {
    switch (CPUID(info.family, info.model)) {
      case CPUID(0x18, 0x00):
      case CPUID(0x18, 0x01):
        return "amd_zen";
    }
  }
  return "unknown";
}

#undef CPUID

#endif

}  // namespace

X86CpuIdentity read_cpu_identity() {
  X86CpuIdentity identity;
#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
  identity.supported = true;

  const Leaf leaf_0 = cpuid_leaf(0, 0);
  const Leaf leaf_1 = cpuid_leaf(1, 0);

  char vendor[13] = {};
  std::memcpy(vendor, &leaf_0.ebx, 4);
  std::memcpy(vendor + 4, &leaf_0.edx, 4);
  std::memcpy(vendor + 8, &leaf_0.ecx, 4);
  identity.vendor = vendor;

  const uint32_t base_family = (leaf_1.eax >> 8) & 0xfU;
  const uint32_t extended_family = (leaf_1.eax >> 20) & 0xffU;
  const uint32_t base_model = (leaf_1.eax >> 4) & 0xfU;
  const uint32_t extended_model = (leaf_1.eax >> 16) & 0xfU;
  identity.family = static_cast<int>(extended_family + base_family);
  identity.model = static_cast<int>((extended_model << 4) + base_model);
  identity.stepping = static_cast<int>(leaf_1.eax & 0xfU);

  const Leaf leaf_80000000 = cpuid_leaf(0x80000000U, 0);
  if (leaf_80000000.eax >= 0x80000004U) {
    char brand[49] = {};
    for (uint32_t i = 0; i < 3; ++i) {
      const Leaf l = cpuid_leaf(0x80000002U + i, 0);
      std::memcpy(brand + i * 16 + 0, &l.eax, 4);
      std::memcpy(brand + i * 16 + 4, &l.ebx, 4);
      std::memcpy(brand + i * 16 + 8, &l.ecx, 4);
      std::memcpy(brand + i * 16 + 12, &l.edx, 4);
    }
    identity.brand_string = brand;
    // Trim surrounding spaces as reported by CPUID brand strings.
    const size_t first = identity.brand_string.find_first_not_of(' ');
    if (first == std::string::npos) {
      identity.brand_string.clear();
    } else {
      const size_t last = identity.brand_string.find_last_not_of(' ');
      identity.brand_string = identity.brand_string.substr(first, last - first + 1);
    }
  }

  identity.microarchitecture = detect_x86_microarchitecture(identity);
#endif
  return identity;
}

}  // namespace hwpersonal::platform::x86
