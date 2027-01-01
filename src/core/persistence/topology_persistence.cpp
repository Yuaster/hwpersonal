#include "hwpersonal/topology_dispatch.hpp"

#include <string>

#include "hwpersonal/utils/file_io.hpp"

namespace hwpersonal {

bool save_topology_layer_file(const TopologyLayer& topology,
                              const std::string& path,
                              std::string* error) {
  return utils::write_text_file(path, topology_to_json(topology), "topology file",
                                error);
}

}  // namespace hwpersonal
