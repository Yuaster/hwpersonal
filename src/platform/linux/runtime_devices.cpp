/*
 * Copyright The Prometheus Authors
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *
 * Linux thermal/cooling/RAPL/resctrl readers adapted from
 * prometheus/node_exporter and prometheus/procfs (see docs/sources.md).
 */

#include "hwpersonal/platform/linux/runtime.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

#include "hwpersonal/platform/linux/sysfs.hpp"
#include "runtime_internal.hpp"

namespace hwpersonal::platform::linux {

using detail::parse_ll;

std::optional<std::vector<ThermalZoneInfo>> read_thermal_zones() {
  const std::string base = "/sys/class/thermal";
  if (!path_exists(base)) {
    return std::nullopt;
  }
  std::vector<ThermalZoneInfo> zones;
  for (const auto& entry : list_directory(base)) {
    if (entry.rfind("thermal_zone", 0) != 0) continue;
    const std::string path = base + "/" + entry;
    const auto type = read_text_file(path + "/type");
    const auto temp = read_integer_file(path + "/temp");
    if (!type || !temp) continue;
    ThermalZoneInfo zone;
    zone.name = entry.substr(std::string("thermal_zone").size());
    zone.type = *type;
    zone.temp_celsius = static_cast<double>(*temp) / 1000.0;
    zones.push_back(std::move(zone));
  }
  if (zones.empty()) return std::nullopt;
  return zones;
}

std::optional<std::vector<CoolingDeviceInfo>> read_cooling_devices() {
  const std::string base = "/sys/class/thermal";
  if (!path_exists(base)) {
    return std::nullopt;
  }
  std::vector<CoolingDeviceInfo> devices;
  for (const auto& entry : list_directory(base)) {
    if (entry.rfind("cooling_device", 0) != 0) continue;
    const std::string path = base + "/" + entry;
    const auto type = read_text_file(path + "/type");
    const auto cur = read_integer_file(path + "/cur_state");
    const auto max = read_integer_file(path + "/max_state");
    if (!type || !cur || !max) continue;
    CoolingDeviceInfo device;
    device.name = entry.substr(std::string("cooling_device").size());
    device.type = *type;
    device.cur_state = *cur;
    device.max_state = *max;
    devices.push_back(std::move(device));
  }
  if (devices.empty()) return std::nullopt;
  return devices;
}

std::optional<std::vector<RaplZoneInfo>> read_rapl_zones() {
  const std::string base = "/sys/class/powercap";
  if (!path_exists(base)) {
    return std::nullopt;
  }
  std::vector<RaplZoneInfo> zones;
  std::map<std::string, int> name_usages;
  for (const auto& entry : list_directory(base)) {
    const std::string path = base + "/" + entry;
    const auto raw_name = read_text_file(path + "/name");
    const auto energy_uj = read_integer_file(path + "/energy_uj");
    if (!raw_name || !energy_uj) continue;
    std::string name = *raw_name;
    int index = name_usages[name];
    const auto dash = name.rfind('-');
    if (dash != std::string::npos && dash + 1 < name.size()) {
      const auto suffix = parse_ll(name.substr(dash + 1));
      if (suffix && *suffix >= 0) {
        index = static_cast<int>(*suffix);
        name = name.substr(0, dash);
      }
    }
    name_usages[name] = index + 1;
    RaplZoneInfo zone;
    zone.name = std::move(name);
    zone.path = path;
    zone.index = index;
    zone.joules = static_cast<double>(*energy_uj) / 1000000.0;
    zones.push_back(std::move(zone));
  }
  if (zones.empty()) return std::nullopt;
  return zones;
}

std::optional<std::vector<ResctrlDomainInfo>> read_resctrl_l3_domains() {
  const std::string base = "/sys/fs/resctrl/mon_data";
  if (!path_exists(base)) {
    return std::nullopt;
  }
  std::vector<ResctrlDomainInfo> domains;
  for (const auto& entry : list_directory(base)) {
    if (entry.rfind("mon_", 0) != 0) continue;
    const std::string rest = entry.substr(4);
    const auto sep = rest.rfind('_');
    if (sep == std::string::npos || sep == 0) continue;
    const std::string resource = rest.substr(0, sep);
    std::string id = rest.substr(sep + 1);
    if (resource != "L3" || id.empty()) continue;
    bool digits = true;
    for (char c : id) {
      if (!std::isdigit(static_cast<unsigned char>(c))) {
        digits = false;
        break;
      }
    }
    if (!digits) continue;
    const std::string path = base + "/" + entry;
    ResctrlDomainInfo domain;
    const auto first_nonzero = id.find_first_not_of('0');
    domain.id = first_nonzero == std::string::npos ? "0" : id.substr(first_nonzero);
    domain.mbm_total_bytes = read_integer_file(path + "/mbm_total_bytes");
    domain.mbm_local_bytes = read_integer_file(path + "/mbm_local_bytes");
    domain.llc_occupancy = read_integer_file(path + "/llc_occupancy");
    if (!domain.mbm_total_bytes && !domain.mbm_local_bytes && !domain.llc_occupancy) {
      continue;
    }
    domains.push_back(std::move(domain));
  }
  if (domains.empty()) return std::nullopt;
  return domains;
}

}  // namespace hwpersonal::platform::linux
