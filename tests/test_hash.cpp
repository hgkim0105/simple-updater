#include <cstdint>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "hash.hpp"

using updater::hash_bytes;
using updater::to_hex;

namespace {

std::vector<std::uint8_t> repeating_251(std::size_t n) {
  std::vector<std::uint8_t> out(n);
  for (std::size_t i = 0; i < n; ++i) {
    out[i] = static_cast<std::uint8_t>(i % 251);
  }
  return out;
}

}  // namespace

TEST(Hash, Empty) {
  auto h = hash_bytes("", 0);
  EXPECT_EQ(to_hex(h), "af1349b9f5f9a1a6a0404dea36dcc9499bcb25c9adc112b7cc9a93cae41f3262");
}

TEST(Hash, OfficialLen3) {
  auto input = repeating_251(3);
  auto h = hash_bytes(input.data(), input.size());
  EXPECT_EQ(to_hex(h), "e1be4d7a8ab5560aa4199eea339849ba8e293d55ca0a81006726d184519e647f");
}

TEST(Hash, AbcString) {
  auto h = hash_bytes(std::string_view("abc"));
  EXPECT_EQ(to_hex(h).size(), 64u);
  auto again = hash_bytes(std::string_view("abc"));
  EXPECT_EQ(h, again);
  EXPECT_NE(h, hash_bytes(std::string_view("abd")));
}

TEST(Hash, OfficialLen1024) {
  auto input = repeating_251(1024);
  auto h = hash_bytes(input.data(), input.size());
  EXPECT_EQ(to_hex(h), "42214739f095a406f3fc83deb889744ac00df831c10daa55189b5d121c855af7");
}

TEST(Hash, OneMiBRepeatStable) {
  auto input = repeating_251(1024 * 1024);
  auto a = hash_bytes(input.data(), input.size());
  auto b = hash_bytes(input.data(), input.size());
  EXPECT_EQ(a, b);
  input.push_back(0);
  auto c = hash_bytes(input.data(), input.size());
  EXPECT_NE(a, c);
}
