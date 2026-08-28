#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

#include "error.hpp"

namespace updater {

struct KeyPair {
  std::array<std::uint8_t, 64> secret{};
  std::array<std::uint8_t, 32> pub{};
};

using Signature = std::array<std::uint8_t, 64>;

Result<KeyPair> generate_keypair();
Result<KeyPair> load_keypair(const std::filesystem::path& seed_path);
Status save_seed(const std::filesystem::path& seed_path, const KeyPair& kp);

std::string public_key_hex(const KeyPair& kp);
Result<std::array<std::uint8_t, 32>> parse_public_key_hex(std::string_view hex);

std::string canonical_json(std::string_view json_text);
Result<std::string> sign_json(std::string_view json_text, const KeyPair& kp);
Status verify_json(std::string_view json_text, const std::array<std::uint8_t, 32>& pub);

}  // namespace updater
