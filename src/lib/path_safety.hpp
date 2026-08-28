#pragma once

#include <string>
#include <string_view>

#include "error.hpp"

namespace updater {

// Relative content path using '/' separators. Rejects traversal, absolute
// paths, backslashes, NUL, empty components, and '.' / '..'.
Result<std::string> normalize_rel_path(std::string_view raw);

bool is_safe_rel_path(std::string_view raw);

}  // namespace updater
