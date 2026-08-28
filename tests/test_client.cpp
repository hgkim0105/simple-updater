#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#include <gtest/gtest.h>

#include "client.hpp"
#include "hash.hpp"
#include "http_server.hpp"
#include "pack_ops.hpp"
#include "sign.hpp"
#include "updater/updater.h"

namespace fs = std::filesystem;

namespace {

void write_file(const fs::path& p, std::string_view data) {
  fs::create_directories(p.parent_path());
  std::ofstream out(p, std::ios::binary);
  out.write(data.data(), static_cast<std::streamsize>(data.size()));
}

std::string blob(std::size_t n, char seed) {
  std::string s(n, seed);
  for (std::size_t i = 0; i < n; i += 512) s[i] = static_cast<char>(seed + 1);
  return s;
}

}  // namespace

TEST(Client, HttpV1ToV2AndAlreadyLatest) {
  auto root = fs::temp_directory_path() /
              ("updater-cdn-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  auto v1 = root / "v1";
  auto v2 = root / "v2";
  auto overlay = root / "overlay";
  auto pkg = root / "pkg";
  auto cdn = root / "cdn";
  auto key = root / "seed.key";
  fs::create_directories(overlay);

  write_file(v1 / "keep.pak", blob(2048, 'K'));
  write_file(v1 / "changed.pak", blob(300 * 1024, 'A'));
  write_file(v2 / "keep.pak", blob(2048, 'K'));
  write_file(v2 / "changed.pak", blob(300 * 1024, 'B'));
  write_file(v2 / "added.pak", "NEWPAK");

  auto kp = updater::generate_keypair();
  ASSERT_TRUE(kp);
  ASSERT_TRUE(updater::save_seed(key, *kp));

  ASSERT_EQ(std::system((std::string("\"") + UPDATER_PACK + "\" inventory \"" + v1.string() +
                         "\" -o \"" + (root / "v1.json").string() +
                         "\" --version 1.0.0 --platform Win64 --key \"" + key.string() + "\" >/dev/null")
                            .c_str()),
            0);
  ASSERT_EQ(std::system((std::string("\"") + UPDATER_PACK + "\" inventory \"" + v2.string() +
                         "\" -o \"" + (root / "v2.json").string() +
                         "\" --version 1.1.0 --platform Win64 --key \"" + key.string() + "\" >/dev/null")
                            .c_str()),
            0);
  ASSERT_EQ(std::system((std::string("\"") + UPDATER_PACK + "\" diff --old-dir \"" + v1.string() +
                         "\" --new-dir \"" + v2.string() + "\" --old-manifest \"" +
                         (root / "v1.json").string() + "\" --new-manifest \"" +
                         (root / "v2.json").string() + "\" --out-dir \"" + pkg.string() + "\" >/dev/null")
                            .c_str()),
            0);
  ASSERT_EQ(std::system((std::string("\"") + UPDATER_PACK + "\" publish --cdn-root \"" + cdn.string() +
                         "\" --channel live --platform Win64 --manifest \"" +
                         (root / "v2.json").string() + "\" --files-from \"" + v2.string() +
                         "\" --patch-src \"" + pkg.string() + "\" --key \"" + key.string() +
                         "\" >/dev/null")
                            .c_str()),
            0);

  write_file(overlay / ".updater" / "local.json", R"({"version":"1.0.0","platform":"Win64"})");

  testutil::HttpServer server(cdn);
  updater::ClientConfig cfg;
  cfg.base_dir = v1;
  cfg.patch_dir = overlay;
  cfg.cdn_base = server.origin() + "/live/Win64";
  cfg.public_key_hex = updater::public_key_hex(*kp);
  cfg.platform = "Win64";

  updater::CurlDownloader dl;
  std::vector<std::string> phases;
  auto run = updater::client_run(cfg, dl, [&](const char* phase, uint64_t, uint64_t) {
    if (phases.empty() || phases.back() != phase) phases.push_back(phase);
  });
  ASSERT_TRUE(run) << run.error;
  EXPECT_FALSE(run->mount_list.empty());
  bool saw_check = false, saw_dl = false, saw_apply = false, saw_verify = false;
  for (auto& p : phases) {
    if (p == "check") saw_check = true;
    if (p == "download") saw_dl = true;
    if (p == "apply") saw_apply = true;
    if (p == "verify") saw_verify = true;
  }
  EXPECT_TRUE(saw_check);
  EXPECT_TRUE(saw_dl);
  EXPECT_TRUE(saw_apply);
  EXPECT_TRUE(saw_verify);

  auto check = updater::client_check(cfg, dl);
  ASSERT_TRUE(check) << check.error;
  EXPECT_FALSE(check->needs_update);
  EXPECT_EQ(check->latest, "1.1.0");

  UpdaterConfig c{};
  auto cdn_s = cfg.cdn_base;
  auto pk = cfg.public_key_hex;
  auto base_s = v1.string();
  auto patch_s = overlay.string();
  c.base_dir = base_s.c_str();
  c.patch_dir = patch_s.c_str();
  c.cdn_base = cdn_s.c_str();
  c.public_key_hex = pk.c_str();
  c.platform = "Win64";
  auto* u = updater_create(&c);
  ASSERT_NE(u, nullptr);
  ASSERT_EQ(updater_run(u, nullptr, nullptr), 0);
  const char** paths = nullptr;
  int n = 0;
  ASSERT_EQ(updater_mount_list(u, &paths, &n), 0);
  EXPECT_GT(n, 0);
  bool has_gone = false;
  for (int i = 0; i < n; ++i) {
    if (std::string(paths[i]) == "gone.pak") has_gone = true;
  }
  EXPECT_FALSE(has_gone);
  updater_destroy(u);

  fs::remove_all(root);
}
