#pragma once

#include <filesystem>
#include <string>

#include "error.hpp"

namespace updater {

struct DiffOutput {
  std::size_t op_count = 0;
  std::size_t hdiff_count = 0;
};

Result<DiffOutput> write_diff_package(const std::filesystem::path& old_dir,
                                      const std::filesystem::path& new_dir,
                                      const std::filesystem::path& old_manifest_path,
                                      const std::filesystem::path& new_manifest_path,
                                      const std::filesystem::path& out_dir);

Status verify_tree(const std::filesystem::path& dir, const std::filesystem::path& manifest_path);
Status verify_effective(const std::filesystem::path& base_dir,
                        const std::filesystem::path& patch_dir,
                        const std::filesystem::path& manifest_path);

Status apply_package(const std::filesystem::path& base_dir,
                     const std::filesystem::path& patch_dir,
                     const std::filesystem::path& package_dir);

}  // namespace updater
