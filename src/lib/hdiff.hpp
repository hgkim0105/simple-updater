#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

#include "error.hpp"
#include "hash.hpp"

namespace updater {

struct DiffResult {
  std::vector<std::uint8_t> delta;
  bool use_replace = false;  // true if delta is wasteful
};

Result<DiffResult> diff_bytes(const std::uint8_t* old_data, std::size_t old_size,
                              const std::uint8_t* new_data, std::size_t new_size);

Result<std::vector<std::uint8_t>> patch_bytes(const std::uint8_t* old_data, std::size_t old_size,
                                              const std::uint8_t* delta, std::size_t delta_size,
                                              std::size_t new_size);

Result<DiffResult> diff_files(const std::filesystem::path& old_path,
                              const std::filesystem::path& new_path);

Status patch_files(const std::filesystem::path& old_path,
                   const std::filesystem::path& delta_path,
                   const std::filesystem::path& out_path,
                   std::uint64_t new_size,
                   const Blake3& expected);

}  // namespace updater
