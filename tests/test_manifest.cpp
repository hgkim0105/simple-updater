#include <string>

#include <gtest/gtest.h>

#include "hash.hpp"
#include "manifest.hpp"

using updater::FileEntry;
using updater::FileKind;
using updater::Inventory;
using updater::manifest_from_inventory;
using updater::manifest_from_json;
using updater::manifest_to_json;

namespace {

FileEntry make_entry(std::string path, std::string_view data, FileKind kind = FileKind::Pak) {
  FileEntry e;
  e.path = std::move(path);
  e.size = data.size();
  e.blake3 = updater::hash_bytes(data);
  e.kind = kind;
  return e;
}

}  // namespace

TEST(Manifest, RoundTrip) {
  Inventory inv;
  inv.files.push_back(make_entry("a.pak", "AAAA"));
  auto m = manifest_from_inventory(inv, "1.2.0", "Win64", "live");
  m.created_unix = 1700000000;
  auto json = manifest_to_json(m);
  auto parsed = manifest_from_json(json);
  ASSERT_TRUE(parsed) << parsed.error;
  EXPECT_EQ(parsed->format, 1);
  EXPECT_EQ(parsed->version, "1.2.0");
  EXPECT_EQ(parsed->platform, "Win64");
  EXPECT_EQ(parsed->channel, "live");
  EXPECT_EQ(parsed->created_unix, 1700000000);
  ASSERT_EQ(parsed->files.size(), 1u);
  EXPECT_EQ(parsed->files[0].path, "a.pak");
  EXPECT_EQ(parsed->files[0].size, 4u);
  EXPECT_EQ(parsed->files[0].kind, FileKind::Pak);
  EXPECT_EQ(parsed->files[0].blake3, inv.files[0].blake3);
}

TEST(Manifest, IgnoresUnknownFields) {
  auto hex = updater::to_hex(updater::hash_bytes(std::string_view("x")));
  std::string json = R"({
    "format": 1,
    "version": "1",
    "channel": "live",
    "platform": "Win64",
    "extra": {"nope": true},
    "files": [{"path": "a.pak", "size": 1, "blake3": ")" +
                    hex + R"(", "kind": "pak", "note": "ignored"}]
  })";
  auto parsed = manifest_from_json(json);
  ASSERT_TRUE(parsed) << parsed.error;
  ASSERT_EQ(parsed->files.size(), 1u);
  EXPECT_EQ(parsed->files[0].path, "a.pak");
}

TEST(Manifest, RejectsUnsafePath) {
  auto hex = updater::to_hex(updater::hash_bytes(std::string_view("x")));
  std::string json = R"({
    "format": 1,
    "files": [{"path": "../x.pak", "size": 1, "blake3": ")" +
                    hex + R"("}]
  })";
  auto parsed = manifest_from_json(json);
  EXPECT_FALSE(parsed);
}

TEST(Manifest, RejectsDuplicatePath) {
  auto hex = updater::to_hex(updater::hash_bytes(std::string_view("x")));
  std::string json = R"({
    "format": 1,
    "files": [
      {"path": "a.pak", "size": 1, "blake3": ")" +
                    hex + R"("},
      {"path": "a.pak", "size": 1, "blake3": ")" +
                    hex + R"("}
    ]
  })";
  auto parsed = manifest_from_json(json);
  EXPECT_FALSE(parsed);
}

TEST(Manifest, RejectsBadFormat) {
  auto parsed = manifest_from_json(R"({"format": 2, "files": []})");
  EXPECT_FALSE(parsed);
}

TEST(Manifest, RejectsBadBlake3) {
  auto parsed = manifest_from_json(R"({
    "format": 1,
    "files": [{"path": "a.pak", "size": 1, "blake3": "zz"}]
  })");
  EXPECT_FALSE(parsed);
}
