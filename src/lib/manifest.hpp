#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "error.hpp"
#include "inventory.hpp"

namespace updater {

struct Manifest {
  int format = 1;
  std::string version;
  std::string channel;
  std::string platform;
  std::int64_t created_unix = 0;
  std::vector<FileEntry> files;
};

Manifest manifest_from_inventory(const Inventory& inv,
                                 std::string version,
                                 std::string platform,
                                 std::string channel);

std::string manifest_to_json(const Manifest& m);
Result<Manifest> manifest_from_json(std::string_view json_text);

}  // namespace updater
