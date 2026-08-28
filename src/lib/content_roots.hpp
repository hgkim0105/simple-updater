#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

#include "error.hpp"
#include "inventory.hpp"

namespace updater {

class ContentRoots {
 public:
  ContentRoots(std::filesystem::path base_dir, std::filesystem::path patch_dir);

  const std::filesystem::path& base_dir() const { return base_dir_; }
  const std::filesystem::path& patch_dir() const { return patch_dir_; }

  std::filesystem::path overlay_path(std::string_view rel) const;
  std::optional<std::filesystem::path> resolve_existing(std::string_view rel) const;

  Result<Inventory> scan_effective(const std::vector<std::string>& ignore_patterns) const;

 private:
  std::filesystem::path base_dir_;
  std::filesystem::path patch_dir_;
};

}  // namespace updater
