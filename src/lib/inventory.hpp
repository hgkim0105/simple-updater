#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "error.hpp"
#include "hash.hpp"

namespace updater {

enum class FileKind { Pak, IoStore, Shader, Movie, Other };

struct FileEntry {
  std::string path;
  std::uint64_t size = 0;
  Blake3 blake3{};
  FileKind kind = FileKind::Other;
};

struct Inventory {
  std::vector<FileEntry> files;
};

std::vector<std::string> default_ignore_patterns();
FileKind kind_from_path(std::string_view rel_path);
bool matches_ignore(std::string_view rel_path, const std::vector<std::string>& patterns);

Result<Inventory> scan_tree(const std::filesystem::path& root,
                            const std::vector<std::string>& ignore_patterns);

std::string inventory_to_json(const Inventory& inv,
                              const std::string& version,
                              const std::string& platform,
                              const std::string& channel);

}  // namespace updater
