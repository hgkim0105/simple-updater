#include "inventory.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <system_error>

#include "manifest.hpp"
#include "path_safety.hpp"

namespace updater {
namespace {

std::string to_lower(std::string s) {
  for (char& c : s) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return s;
}

std::string filename_of(std::string_view path) {
  auto slash = path.rfind('/');
  if (slash == std::string_view::npos) {
    return std::string(path);
  }
  return std::string(path.substr(slash + 1));
}

bool has_extension(std::string_view filename, std::string_view ext_with_dot) {
  if (filename.size() < ext_with_dot.size()) {
    return false;
  }
  auto tail = filename.substr(filename.size() - ext_with_dot.size());
  return to_lower(std::string(tail)) == to_lower(std::string(ext_with_dot));
}

bool path_has_prefix(std::string_view path, std::string_view prefix) {
  if (path == prefix) {
    return true;
  }
  if (path.size() > prefix.size() && path.substr(0, prefix.size()) == prefix &&
      path[prefix.size()] == '/') {
    return true;
  }
  return false;
}

bool component_suffix_dir(std::string_view path, std::string_view suffix) {
  std::size_t i = 0;
  while (i <= path.size()) {
    auto slash = path.find('/', i);
    auto part = path.substr(i, slash == std::string_view::npos ? path.size() - i : slash - i);
    if (part.size() >= suffix.size() &&
        to_lower(std::string(part.substr(part.size() - suffix.size()))) == to_lower(std::string(suffix))) {
      return true;
    }
    if (slash == std::string_view::npos) {
      break;
    }
    i = slash + 1;
  }
  return false;
}

}  // namespace

std::vector<std::string> default_ignore_patterns() {
  return {
      "*.exe",
      "*.dll",
      "*.so",
      "*.dylib",
      "*.app/",
      "Saved/Logs/",
      "*.log",
      ".DS_Store",
      "Engine/Binaries/",
      "Binaries/",
      ".updater/",
  };
}

FileKind kind_from_path(std::string_view rel_path) {
  auto name = filename_of(rel_path);
  auto lower = to_lower(name);
  if (has_extension(lower, ".pak")) {
    return FileKind::Pak;
  }
  if (has_extension(lower, ".utoc") || has_extension(lower, ".ucas")) {
    return FileKind::IoStore;
  }
  if (has_extension(lower, ".ushaderbytecode") || lower.find("shaderarchive") != std::string::npos) {
    return FileKind::Shader;
  }
  if (has_extension(lower, ".mp4") || has_extension(lower, ".mov") || has_extension(lower, ".webm")) {
    return FileKind::Movie;
  }
  return FileKind::Other;
}

bool matches_ignore(std::string_view rel_path, const std::vector<std::string>& patterns) {
  auto name = filename_of(rel_path);
  for (const auto& pattern : patterns) {
    if (pattern.empty()) {
      continue;
    }
    if (pattern.back() == '/') {
      auto dir = std::string_view(pattern).substr(0, pattern.size() - 1);
      if (dir.size() >= 2 && dir[0] == '*' && dir[1] == '.') {
        if (component_suffix_dir(rel_path, dir.substr(1))) {
          return true;
        }
      } else if (path_has_prefix(rel_path, dir)) {
        return true;
      }
      continue;
    }
    if (pattern.size() >= 2 && pattern[0] == '*' && pattern[1] == '.') {
      if (has_extension(name, std::string_view(pattern).substr(1))) {
        return true;
      }
      continue;
    }
    if (name == pattern || rel_path == pattern) {
      return true;
    }
  }
  return false;
}

Result<Inventory> scan_tree(const std::filesystem::path& root,
                            const std::vector<std::string>& ignore_patterns) {
  std::error_code ec;
  if (!std::filesystem::exists(root, ec) || !std::filesystem::is_directory(root, ec)) {
    return Result<Inventory>::Err("inventory root is not a directory: " + root.string());
  }

  Inventory inv;
  const auto opts = std::filesystem::directory_options::skip_permission_denied;
  auto it = std::filesystem::recursive_directory_iterator(root, opts, ec);
  if (ec) {
    return Result<Inventory>::Err("failed to walk directory: " + ec.message());
  }
  const auto end = std::filesystem::recursive_directory_iterator();
  for (; it != end; it.increment(ec)) {
    if (ec) {
      return Result<Inventory>::Err("directory walk error: " + ec.message());
    }
    if (it->is_symlink(ec)) {
      continue;
    }
    auto rel = std::filesystem::relative(it->path(), root, ec);
    if (ec) {
      return Result<Inventory>::Err("relative path failed: " + ec.message());
    }
    auto generic = rel.generic_string();
    if (generic == ".") {
      continue;
    }
    auto normalized = normalize_rel_path(generic);
    if (!normalized) {
      return Result<Inventory>::Err("unsafe path in tree: " + generic + " (" + normalized.error + ")");
    }
    if (matches_ignore(*normalized, ignore_patterns)) {
      if (it->is_directory(ec)) {
        it.disable_recursion_pending();
      }
      continue;
    }
    if (it->is_directory(ec)) {
      continue;
    }
    if (!it->is_regular_file(ec)) {
      continue;
    }
    auto size = std::filesystem::file_size(it->path(), ec);
    if (ec) {
      return Result<Inventory>::Err("file_size failed: " + it->path().string());
    }
    auto digest = hash_file(it->path());
    if (!digest) {
      return Result<Inventory>::Err(digest.error);
    }
    FileEntry entry;
    entry.path = std::move(*normalized);
    entry.size = size;
    entry.blake3 = *digest;
    entry.kind = kind_from_path(entry.path);
    inv.files.push_back(std::move(entry));
  }

  std::sort(inv.files.begin(), inv.files.end(),
            [](const FileEntry& a, const FileEntry& b) { return a.path < b.path; });
  return Result<Inventory>::Ok(std::move(inv));
}

std::string inventory_to_json(const Inventory& inv,
                              const std::string& version,
                              const std::string& platform,
                              const std::string& channel) {
  return manifest_to_json(manifest_from_inventory(inv, version, platform, channel));
}

}  // namespace updater
