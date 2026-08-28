#pragma once

#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include "error.hpp"

namespace updater {

inline Result<std::string> slurp_text(const std::filesystem::path& path) {
  std::ifstream in(path);
  if (!in) {
    return Result<std::string>::Err("failed to read " + path.string());
  }
  return Result<std::string>::Ok(
      std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()));
}

inline Result<std::vector<std::uint8_t>> slurp_bytes(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return Result<std::vector<std::uint8_t>>::Err("failed to read " + path.string());
  }
  in.seekg(0, std::ios::end);
  auto n = static_cast<std::streamoff>(in.tellg());
  in.seekg(0);
  std::vector<std::uint8_t> buf(n < 0 ? 0 : static_cast<std::size_t>(n));
  if (!buf.empty()) {
    in.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
    if (!in) {
      return Result<std::vector<std::uint8_t>>::Err("short read " + path.string());
    }
  }
  return Result<std::vector<std::uint8_t>>::Ok(std::move(buf));
}

inline Status write_text(const std::filesystem::path& path, std::string_view text) {
  std::filesystem::create_directories(path.parent_path());
  std::ofstream out(path);
  if (!out) return Status::Err("failed to write " + path.string());
  out << text;
  if (!out) return Status::Err("failed to write " + path.string());
  return Status::Ok();
}

inline Status write_bytes(const std::filesystem::path& path, const std::uint8_t* data, std::size_t n) {
  std::filesystem::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) return Status::Err("failed to write " + path.string());
  out.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(n));
  if (!out) return Status::Err("failed to write " + path.string());
  return Status::Ok();
}

inline std::string join_url(std::string base, std::string_view rel) {
  if (base.empty()) return std::string(rel);
  if (base.back() == '/') base.pop_back();
  if (!rel.empty() && rel.front() == '/') rel.remove_prefix(1);
  return base + "/" + std::string(rel);
}

inline std::string cas_rel(const std::string& blake3_hex) {
  if (blake3_hex.size() < 2) return "files/" + blake3_hex;
  return "files/" + blake3_hex.substr(0, 2) + "/" + blake3_hex;
}

}  // namespace updater
