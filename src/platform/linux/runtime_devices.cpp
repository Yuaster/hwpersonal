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
 * Linux resctrl readers adapted from prometheus/node_exporter and
 * prometheus/procfs (see docs/sources.md).
 */

#include "hwpersonal/platform/linux/runtime.hpp"

#include <cctype>
#include <string>
#include <vector>

#include "hwpersonal/platform/linux/sysfs.hpp"

namespace hwpersonal::platform::linux {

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
