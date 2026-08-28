#include <cstdint>
#include <random>
#include <vector>

#include <gtest/gtest.h>

#include "hdiff.hpp"
#include "thresholds.hpp"

namespace {

std::vector<std::uint8_t> make_blob(std::size_t n, std::uint8_t seed) {
  std::vector<std::uint8_t> v(n);
  for (std::size_t i = 0; i < n; ++i) {
    v[i] = static_cast<std::uint8_t>((i * 131u + seed) & 0xff);
  }
  return v;
}

}  // namespace

TEST(Hdiff, RoundtripOnePercent) {
  auto oldb = make_blob(10 * 1024 * 1024, 1);
  auto newb = oldb;
  for (std::size_t i = 0; i < newb.size(); i += 100) {
    newb[i] ^= 0xff;
  }
  auto d = updater::diff_bytes(oldb.data(), oldb.size(), newb.data(), newb.size());
  ASSERT_TRUE(d) << d.error;
  EXPECT_FALSE(d->use_replace);
  EXPECT_LT(d->delta.size(), newb.size() / 2);
  auto patched = updater::patch_bytes(oldb.data(), oldb.size(), d->delta.data(), d->delta.size(),
                                      newb.size());
  ASSERT_TRUE(patched) << patched.error;
  EXPECT_EQ(*patched, newb);
}

TEST(Hdiff, WasteFallbackUnrelated) {
  std::vector<std::uint8_t> oldb(256 * 1024, 0);
  std::vector<std::uint8_t> newb(256 * 1024);
  std::mt19937 rng(12345);
  for (auto& b : newb) {
    b = static_cast<std::uint8_t>(rng());
  }
  auto d = updater::diff_bytes(oldb.data(), oldb.size(), newb.data(), newb.size());
  ASSERT_TRUE(d) << d.error;
  EXPECT_TRUE(d->use_replace);
  EXPECT_GE(static_cast<double>(d->delta.size()),
            static_cast<double>(newb.size()) * updater::kDeltaWasteRatio);
}
