#include <chrono>
#include <filesystem>

#include <gtest/gtest.h>

#include "sign.hpp"

TEST(Sign, RoundTripAndTamper) {
  auto kp = updater::generate_keypair();
  ASSERT_TRUE(kp) << kp.error;
  std::string body = R"({"channel":"live","version":"1.0.0","platform":"Win64"})";
  auto signed_json = updater::sign_json(body, *kp);
  ASSERT_TRUE(signed_json) << signed_json.error;
  EXPECT_NE(signed_json->find("\"sig\""), std::string::npos);

  auto canon_signed = updater::canonical_json(*signed_json);
  auto canon_plain = updater::canonical_json(body);
  EXPECT_EQ(canon_signed, canon_plain);
  EXPECT_EQ(canon_signed.find("sig"), std::string::npos);

  auto st = updater::verify_json(*signed_json, kp->pub);
  EXPECT_TRUE(st) << st.error;

  auto flipped = *signed_json;
  auto pos = flipped.find("live");
  ASSERT_NE(pos, std::string::npos);
  flipped.replace(pos, 4, "beta");
  auto bad = updater::verify_json(flipped, kp->pub);
  EXPECT_FALSE(bad);
}

TEST(Sign, SaveLoadSeed) {
  auto kp = updater::generate_keypair();
  ASSERT_TRUE(kp);
  auto path = std::filesystem::temp_directory_path() /
              ("updater-seed-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  ASSERT_TRUE(updater::save_seed(path, *kp));
  auto loaded = updater::load_keypair(path);
  ASSERT_TRUE(loaded) << loaded.error;
  EXPECT_EQ(loaded->pub, kp->pub);
  std::filesystem::remove(path);
}
