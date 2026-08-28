#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "hash.hpp"
#include "inventory.hpp"

namespace fs = std::filesystem;

namespace {

struct TempDir {
  fs::path path;
  TempDir() {
    auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    path = fs::temp_directory_path() / ("updater-inv-" + std::to_string(stamp));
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

const updater::FileEntry* find_file(const updater::Inventory& inv, std::string_view path) {
  for (const auto& f : inv.files) {
    if (f.path == path) {
      return &f;
    }
  }
  return nullptr;
}

}  // namespace

TEST(Inventory, IgnoresRuntimeAndLogs) {
  TempDir dir;
  write_file(dir.path / "pakchunk0-Windows.pak", "PAKDATA");
  write_file(dir.path / "ShaderArchive.bin", "SHADERS");
  write_file(dir.path / "Binaries" / "Win64" / "Game.exe", "MZ");
  write_file(dir.path / "Engine" / "Binaries" / "Win64" / "UnrealEngine.exe", "MZ");
  write_file(dir.path / "Saved" / "Logs" / "log.txt", "log");
  write_file(dir.path / "debug.log", "log");
  write_file(dir.path / ".DS_Store", "ds");
  write_file(dir.path / "MyGame.app" / "Contents" / "MacOS" / "MyGame", "bin");

  auto inv = updater::scan_tree(dir.path, updater::default_ignore_patterns());
  ASSERT_TRUE(inv) << inv.error;

  EXPECT_NE(find_file(*inv, "pakchunk0-Windows.pak"), nullptr);
  EXPECT_NE(find_file(*inv, "ShaderArchive.bin"), nullptr);
  EXPECT_EQ(find_file(*inv, "Binaries/Win64/Game.exe"), nullptr);
  EXPECT_EQ(find_file(*inv, "Engine/Binaries/Win64/UnrealEngine.exe"), nullptr);
  EXPECT_EQ(find_file(*inv, "Saved/Logs/log.txt"), nullptr);
  EXPECT_EQ(find_file(*inv, "debug.log"), nullptr);
  EXPECT_EQ(find_file(*inv, ".DS_Store"), nullptr);
  EXPECT_EQ(find_file(*inv, "MyGame.app/Contents/MacOS/MyGame"), nullptr);
  EXPECT_EQ(inv->files.size(), 2u);
}

TEST(Inventory, HashesMatchDirectHash) {
  TempDir dir;
  write_file(dir.path / "pakchunk0-Windows.pak", "PAKDATA");
  auto inv = updater::scan_tree(dir.path, updater::default_ignore_patterns());
  ASSERT_TRUE(inv) << inv.error;
  auto* e = find_file(*inv, "pakchunk0-Windows.pak");
  ASSERT_NE(e, nullptr);
  EXPECT_EQ(e->size, 7u);
  EXPECT_EQ(e->kind, updater::FileKind::Pak);
  EXPECT_EQ(updater::to_hex(e->blake3), updater::to_hex(updater::hash_bytes(std::string_view("PAKDATA"))));
}

TEST(Inventory, StableOrder) {
  TempDir dir;
  write_file(dir.path / "z.pak", "z");
  write_file(dir.path / "a.pak", "a");
  write_file(dir.path / "m" / "n.pak", "n");

  auto a = updater::scan_tree(dir.path, updater::default_ignore_patterns());
  auto b = updater::scan_tree(dir.path, updater::default_ignore_patterns());
  ASSERT_TRUE(a) << a.error;
  ASSERT_TRUE(b) << b.error;
  ASSERT_EQ(a->files.size(), b->files.size());
  std::vector<std::string> paths;
  for (std::size_t i = 0; i < a->files.size(); ++i) {
    EXPECT_EQ(a->files[i].path, b->files[i].path);
    EXPECT_EQ(a->files[i].blake3, b->files[i].blake3);
    paths.push_back(a->files[i].path);
  }
  EXPECT_TRUE(std::is_sorted(paths.begin(), paths.end()));
}

TEST(Inventory, SkipsSymlink) {
  TempDir dir;
  write_file(dir.path / "real.pak", "real");
  std::error_code ec;
  fs::create_symlink(dir.path / "real.pak", dir.path / "link.pak", ec);
  if (ec) {
    GTEST_SKIP() << "symlinks not supported: " << ec.message();
  }
  auto inv = updater::scan_tree(dir.path, updater::default_ignore_patterns());
  ASSERT_TRUE(inv) << inv.error;
  EXPECT_NE(find_file(*inv, "real.pak"), nullptr);
  EXPECT_EQ(find_file(*inv, "link.pak"), nullptr);
}

TEST(Inventory, JsonRoundFields) {
  TempDir dir;
  write_file(dir.path / "pakchunk0-Windows.pak", "PAKDATA");
  auto inv = updater::scan_tree(dir.path, updater::default_ignore_patterns());
  ASSERT_TRUE(inv);
  auto json = updater::inventory_to_json(*inv, "1.0.0", "Win64", "live");
  EXPECT_NE(json.find("\"format\": 1"), std::string::npos);
  EXPECT_NE(json.find("pakchunk0-Windows.pak"), std::string::npos);
  EXPECT_NE(json.find("\"kind\": \"pak\""), std::string::npos);
  EXPECT_NE(json.find("\"version\": \"1.0.0\""), std::string::npos);
}

TEST(Inventory, KindInference) {
  EXPECT_EQ(updater::kind_from_path("a.pak"), updater::FileKind::Pak);
  EXPECT_EQ(updater::kind_from_path("a.ucas"), updater::FileKind::IoStore);
  EXPECT_EQ(updater::kind_from_path("a.utoc"), updater::FileKind::IoStore);
  EXPECT_EQ(updater::kind_from_path("ShaderArchive-Global.bin"), updater::FileKind::Shader);
  EXPECT_EQ(updater::kind_from_path("intro.mp4"), updater::FileKind::Movie);
  EXPECT_EQ(updater::kind_from_path("readme.txt"), updater::FileKind::Other);
}
