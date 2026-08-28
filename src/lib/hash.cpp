#include "hash.hpp"

#include <fstream>
#include <vector>

#include "blake3.h"

namespace updater {
namespace {

char hex_digit(std::uint8_t n) { return n < 10 ? static_cast<char>('0' + n) : static_cast<char>('a' + (n - 10)); }

int hex_value(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

Blake3 finish(blake3_hasher* hasher) {
  Blake3 out{};
  blake3_hasher_finalize(hasher, out.data(), out.size());
  return out;
}

}  // namespace

std::string to_hex(const Blake3& hash) {
  std::string s(hash.size() * 2, '\0');
  for (std::size_t i = 0; i < hash.size(); ++i) {
    s[i * 2] = hex_digit(hash[i] >> 4);
    s[i * 2 + 1] = hex_digit(hash[i] & 0x0f);
  }
  return s;
}

Result<Blake3> from_hex(std::string_view hex) {
  if (hex.size() != 64) {
    return Result<Blake3>::Err("blake3 hex must be 64 characters");
  }
  Blake3 out{};
  for (std::size_t i = 0; i < 32; ++i) {
    int hi = hex_value(hex[i * 2]);
    int lo = hex_value(hex[i * 2 + 1]);
    if (hi < 0 || lo < 0) {
      return Result<Blake3>::Err("blake3 hex has non-hex characters");
    }
    out[i] = static_cast<std::uint8_t>((hi << 4) | lo);
  }
  return Result<Blake3>::Ok(out);
}

Blake3 hash_bytes(const void* data, std::size_t size) {
  blake3_hasher hasher;
  blake3_hasher_init(&hasher);
  blake3_hasher_update(&hasher, data, size);
  return finish(&hasher);
}

Blake3 hash_bytes(std::string_view data) { return hash_bytes(data.data(), data.size()); }

Result<Blake3> hash_file(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return Result<Blake3>::Err("failed to open file for hashing: " + path.string());
  }
  blake3_hasher hasher;
  blake3_hasher_init(&hasher);
  std::vector<char> buf(64 * 1024);
  while (in) {
    in.read(buf.data(), static_cast<std::streamsize>(buf.size()));
    auto n = in.gcount();
    if (n > 0) {
      blake3_hasher_update(&hasher, buf.data(), static_cast<std::size_t>(n));
    }
  }
  if (!in.eof()) {
    return Result<Blake3>::Err("failed to read file for hashing: " + path.string());
  }
  return Result<Blake3>::Ok(finish(&hasher));
}

}  // namespace updater
