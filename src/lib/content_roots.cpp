#include "content_roots.hpp"

#include <map>
#include <system_error>

#include "path_safety.hpp"

namespace updater {

ContentRoots::ContentRoots(std::filesystem::path base_dir, std::filesystem::path patch_dir)
    : base_dir_(std::move(base_dir)), patch_dir_(std::move(patch_dir)) {}

std::filesystem::path ContentRoots::overlay_path(std::string_view rel) const {
  return patch_dir_ / std::filesystem::path(rel.begin(), rel.end());
}

std::optional<std::filesystem::path> ContentRoots::resolve_existing(std::string_view rel) const {
  std::error_code ec;
  auto over = overlay_path(rel);
  if (std::filesystem::is_regular_file(over, ec)) {
    return over;
  }
  if (!base_dir_.empty()) {
    auto base = base_dir_ / std::filesystem::path(rel.begin(), rel.end());
    if (std::filesystem::is_regular_file(base, ec)) {
      return base;
    }
  }
  return std::nullopt;
}

Result<Inventory> ContentRoots::scan_effective(const std::vector<std::string>& ignore_patterns) const {
  Inventory merged;
  std::map<std::string, FileEntry> by_path;

  auto absorb = [&](const Inventory& inv, bool overlay) {
    (void)overlay;
    for (const auto& f : inv.files) {
      by_path[f.path] = f;
    }
  };

  if (!base_dir_.empty()) {
    std::error_code ec;
    if (std::filesystem::is_directory(base_dir_, ec)) {
      auto base = scan_tree(base_dir_, ignore_patterns);
      if (!base) {
        return Result<Inventory>::Err("base_dir: " + base.error);
      }
      absorb(*base, false);
    }
  }

  std::error_code ec;
  if (std::filesystem::is_directory(patch_dir_, ec)) {
    auto over = scan_tree(patch_dir_, ignore_patterns);
    if (!over) {
      return Result<Inventory>::Err("patch_dir: " + over.error);
    }
    absorb(*over, true);
  }

  merged.files.reserve(by_path.size());
  for (auto& [_, e] : by_path) {
    merged.files.push_back(std::move(e));
  }
  return Result<Inventory>::Ok(std::move(merged));
}

}  // namespace updater
