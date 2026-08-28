#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "pack_ops.hpp"

namespace fs = std::filesystem;

namespace {

struct TempDir {
  fs::path path;
  TempDir() {
    auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    path = fs::temp_directory_path() / ("updater-e2e-" + std::to_string(stamp));
    fs::create_directories(path);
  }
  ~TempDir() {
    std::error_code ec;
    fs::remove_all(path, ec);
  }
};

void write_file(const fs::path& p, std::string_view data) {
  fs::create_directories(p.parent_path());
  std::ofstream out(p, std::ios::binary);
  out.write(data.data(), static_cast<std::streamsize>(data.size()));
}

std::string blob(std::size_t n, char seed) {
  std::string s(n, seed);
  for (std::size_t i = 0; i < n; i += 1024) {
    s[i] = static_cast<char>(seed + static_cast<char>(i / 1024));
  }
  return s;
}

int run_pack(const std::vector<std::string>& args) {
  std::string cmd = std::string("\"") + UPDATER_PACK + "\"";
  for (const auto& a : args) {
    cmd += " \"";
    cmd += a;
    cmd += "\"";
  }
  cmd += " >/dev/null";
  return std::system(cmd.c_str());
}

}  // namespace

TEST(E2E, CliV1ToV2Overlay) {
  TempDir root;
  auto v1 = root.path / "v1";
  auto v2 = root.path / "v2";
  auto overlay = root.path / "overlay";
  auto pkg = root.path / "pkg";
  fs::create_directories(overlay);

  write_file(v1 / "keep.pak", blob(4096, 'K'));
  write_file(v1 / "changed.pak", blob(512 * 1024, 'A'));
  write_file(v1 / "gone.pak", "GONE");
  write_file(v1 / "Game.exe", "MZ");
  write_file(v1 / "Saved" / "Logs" / "log.txt", "log");

  write_file(v2 / "keep.pak", blob(4096, 'K'));
  write_file(v2 / "changed.pak", blob(512 * 1024, 'B'));
  write_file(v2 / "added.pak", "ADDED-PAK");
  write_file(v2 / "Game.exe", "MZ-NEW");

  ASSERT_EQ(run_pack({"inventory", v1.string(), "-o", (root.path / "v1.json").string(), "--version",
                      "1.0.0", "--platform", "Win64"}),
            0);
  ASSERT_EQ(run_pack({"inventory", v2.string(), "-o", (root.path / "v2.json").string(), "--version",
                      "1.1.0", "--platform", "Win64"}),
            0);

  std::ifstream man(root.path / "v1.json");
  std::string v1json((std::istreambuf_iterator<char>(man)), std::istreambuf_iterator<char>());
  EXPECT_EQ(v1json.find("Game.exe"), std::string::npos);

  ASSERT_EQ(run_pack({"diff", "--old-dir", v1.string(), "--new-dir", v2.string(), "--old-manifest",
                      (root.path / "v1.json").string(), "--new-manifest",
                      (root.path / "v2.json").string(), "--out-dir", pkg.string()}),
            0);

  ASSERT_EQ(run_pack({"apply", "--base-dir", v1.string(), "--patch-dir", overlay.string(),
                      "--patch-src", pkg.string()}),
            0);

  ASSERT_EQ(run_pack({"verify", overlay.string(), "--manifest", (root.path / "v2.json").string(),
                      "--base-dir", v1.string()}),
            0);

  EXPECT_EQ(std::ifstream(v1 / "changed.pak").tellg() >= 0, true);
  std::ifstream base_changed(v1 / "changed.pak", std::ios::binary);
  std::string base_bytes((std::istreambuf_iterator<char>(base_changed)),
                         std::istreambuf_iterator<char>());
  EXPECT_EQ(base_bytes, blob(512 * 1024, 'A'));
  EXPECT_TRUE(fs::exists(v1 / "Game.exe"));
}

TEST(E2E, VerifyDetectsMismatch) {
  TempDir root;
  write_file(root.path / "a.pak", "AAA");
  ASSERT_EQ(run_pack({"inventory", root.path.string(), "-o", (root.path / "m.json").string(),
                      "--version", "1", "--platform", "Win64"}),
            0);
  write_file(root.path / "a.pak", "BBB");
  EXPECT_NE(run_pack({"verify", root.path.string(), "--manifest", (root.path / "m.json").string()}),
            0);
}
