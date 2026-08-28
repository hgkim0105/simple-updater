#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

#include "error.hpp"

namespace updater {

using Blake3 = std::array<std::uint8_t, 32>;

std::string to_hex(const Blake3& hash);
Result<Blake3> from_hex(std::string_view hex);

Blake3 hash_bytes(const void* data, std::size_t size);
Blake3 hash_bytes(std::string_view data);
Result<Blake3> hash_file(const std::filesystem::path& path);

}  // namespace updater
