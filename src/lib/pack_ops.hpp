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

struct PublishSpec {
  std::filesystem::path cdn_root;
  std::string channel;
  std::string platform;
  std::filesystem::path manifest_path;
  std::filesystem::path files_from;
  std::filesystem::path patch_package;  // optional
  std::filesystem::path key_path;
};

Status publish_cdn(const PublishSpec& spec);

}  // namespace updater
