#include "sign.hpp"

#include <algorithm>
#include <fstream>
#include <map>

#include "hash.hpp"
#include "io.hpp"
#include "monocypher-ed25519.h"
#include "monocypher.h"
#include "nlohmann/json.hpp"

namespace updater {
namespace {

nlohmann::json strip_and_sort(const nlohmann::json& j) {
  if (j.is_object()) {
    std::map<std::string, nlohmann::json> ordered;
    for (auto it = j.begin(); it != j.end(); ++it) {
      if (it.key() == "sig") {
        continue;
      }
      ordered.emplace(it.key(), strip_and_sort(*it));
    }
    nlohmann::json out = nlohmann::json::object();
    for (auto& [k, v] : ordered) {
      out[k] = std::move(v);
    }
    return out;
  }
  if (j.is_array()) {
    nlohmann::json out = nlohmann::json::array();
    for (const auto& item : j) {
      out.push_back(strip_and_sort(item));
    }
    return out;
  }
  return j;
}

KeyPair from_seed(std::array<std::uint8_t, 32> seed) {
  KeyPair kp;
  crypto_ed25519_key_pair(kp.secret.data(), kp.pub.data(), seed.data());
  crypto_wipe(seed.data(), seed.size());
  return kp;
}

}  // namespace

Result<KeyPair> generate_keypair() {
  std::array<std::uint8_t, 32> seed{};
#ifdef _WIN32
  return Result<KeyPair>::Err("keygen is not implemented on Windows yet");
#else
  std::ifstream urandom("/dev/urandom", std::ios::binary);
  if (!urandom) {
    return Result<KeyPair>::Err("failed to open /dev/urandom");
  }
  urandom.read(reinterpret_cast<char*>(seed.data()), static_cast<std::streamsize>(seed.size()));
  if (!urandom) {
    return Result<KeyPair>::Err("failed to read /dev/urandom");
  }
  return Result<KeyPair>::Ok(from_seed(seed));
#endif
}

Result<KeyPair> load_keypair(const std::filesystem::path& seed_path) {
  auto text = slurp_text(seed_path);
  if (!text) return Result<KeyPair>::Err(text.error);
  std::string hex;
  for (char c : *text) {
    if (c != '\n' && c != '\r' && c != ' ') hex.push_back(c);
  }
  auto bytes = from_hex_bytes(hex);
  if (!bytes || bytes->size() != 32) {
    return Result<KeyPair>::Err("seed key must be 32-byte hex");
  }
  std::array<std::uint8_t, 32> seed{};
  std::copy(bytes->begin(), bytes->end(), seed.begin());
  return Result<KeyPair>::Ok(from_seed(seed));
}

Status save_seed(const std::filesystem::path& seed_path, const KeyPair& kp) {
  return write_text(seed_path, to_hex(kp.secret.data(), 32) + "\n");
}

std::string public_key_hex(const KeyPair& kp) { return to_hex(kp.pub.data(), kp.pub.size()); }

Result<std::array<std::uint8_t, 32>> parse_public_key_hex(std::string_view hex) {
  auto bytes = from_hex_bytes(hex);
  if (!bytes || bytes->size() != 32) {
    return Result<std::array<std::uint8_t, 32>>::Err("public key must be 32-byte hex");
  }
  std::array<std::uint8_t, 32> out{};
  std::copy(bytes->begin(), bytes->end(), out.begin());
  return Result<std::array<std::uint8_t, 32>>::Ok(out);
}

std::string canonical_json(std::string_view json_text) {
  auto j = nlohmann::json::parse(json_text, nullptr, false);
  if (j.is_discarded()) {
    return {};
  }
  return strip_and_sort(j).dump();
}

Result<std::string> sign_json(std::string_view json_text, const KeyPair& kp) {
  nlohmann::json j;
  try {
    j = nlohmann::json::parse(json_text);
  } catch (const nlohmann::json::exception& ex) {
    return Result<std::string>::Err(std::string("sign json: ") + ex.what());
  }
  auto canon = strip_and_sort(j).dump();
  Signature sig{};
  crypto_ed25519_sign(sig.data(), kp.secret.data(),
                      reinterpret_cast<const std::uint8_t*>(canon.data()), canon.size());
  j["sig"] = to_hex(sig.data(), sig.size());
  return Result<std::string>::Ok(j.dump(2) + "\n");
}

Status verify_json(std::string_view json_text, const std::array<std::uint8_t, 32>& pub) {
  nlohmann::json j;
  try {
    j = nlohmann::json::parse(json_text);
  } catch (const nlohmann::json::exception& ex) {
    return Status::Err(std::string("verify json: ") + ex.what());
  }
  auto sighex = j.value("sig", "");
  auto sigb = from_hex_bytes(sighex);
  if (!sigb || sigb->size() != 64) {
    return Status::Err("missing or invalid sig");
  }
  Signature sig{};
  std::copy(sigb->begin(), sigb->end(), sig.begin());
  auto canon = strip_and_sort(j).dump();
  if (crypto_ed25519_check(sig.data(), pub.data(),
                           reinterpret_cast<const std::uint8_t*>(canon.data()), canon.size()) != 0) {
    return Status::Err("signature mismatch");
  }
  return Status::Ok();
}

}  // namespace updater
