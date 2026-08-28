#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#include <gtest/gtest.h>

#include "content_roots.hpp"
#include "hash.hpp"
#include "inventory.hpp"
#include "planner.hpp"
#include "thresholds.hpp"

namespace fs = std::filesystem;

namespace {

struct TempDir {
  fs::path path;
  TempDir() {
    auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    path = fs::temp_directory_path() / ("updater-plan-" + std::to_string(stamp));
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

updater::FileEntry entry(std::string path, std::string_view data) {
  updater::FileEntry e;
  e.path = std::move(path);
  e.size = data.size();
  e.blake3 = updater::hash_bytes(data);
  e.kind = updater::FileKind::Pak;
  return e;
}

updater::FileEntry sized_entry(std::string path, std::uint64_t size, std::string_view seed) {
  auto e = entry(std::move(path), seed);
  e.size = size;
  return e;
}

const updater::PatchOp* find_op(const updater::PatchPlan& plan, std::string_view path) {
  for (const auto& op : plan.ops) {
    if (op.path == path) {
      return &op;
    }
  }
  return nullptr;
}

}  // namespace

TEST(Planner, KeepIdentical) {
  updater::Inventory old_inv;
  old_inv.files.push_back(entry("a.pak", "same"));
  auto newer = updater::manifest_from_inventory(old_inv, "1.1.0", "Win64", "live");
  auto plan = updater::plan_patch(old_inv, newer);
  auto* op = find_op(plan, "a.pak");
  ASSERT_NE(op, nullptr);
  EXPECT_EQ(op->type, updater::OpType::Keep);
}

TEST(Planner, AddAndDelete) {
  updater::Inventory old_inv;
  old_inv.files.push_back(entry("gone.pak", "old"));
  updater::Inventory neu;
  neu.files.push_back(entry("new.pak", "fresh"));
  auto newer = updater::manifest_from_inventory(neu, "2.0.0", "Win64", "live");
  auto plan = updater::plan_patch(old_inv, newer);
  auto* add = find_op(plan, "new.pak");
  auto* del = find_op(plan, "gone.pak");
  ASSERT_NE(add, nullptr);
  ASSERT_NE(del, nullptr);
  EXPECT_EQ(add->type, updater::OpType::Add);
  EXPECT_EQ(del->type, updater::OpType::Delete);
}

TEST(Planner, SmallReplace) {
  updater::Inventory old_inv;
  old_inv.files.push_back(sized_entry("small.pak", updater::kFullReplaceMax - 1, "v1"));
  updater::Inventory neu;
  neu.files.push_back(sized_entry("small.pak", updater::kFullReplaceMax - 1, "v2"));
  auto newer = updater::manifest_from_inventory(neu, "1.1.0", "Win64", "live");
  auto plan = updater::plan_patch(old_inv, newer);
  auto* op = find_op(plan, "small.pak");
  ASSERT_NE(op, nullptr);
  EXPECT_EQ(op->type, updater::OpType::Replace);
}

TEST(Planner, LargeHdiff) {
  updater::Inventory old_inv;
  old_inv.files.push_back(sized_entry("big.pak", updater::kFullReplaceMax, "v1"));
  updater::Inventory neu;
  neu.files.push_back(sized_entry("big.pak", updater::kFullReplaceMax, "v2"));
  auto newer = updater::manifest_from_inventory(neu, "1.1.0", "Win64", "live");
  auto plan = updater::plan_patch(old_inv, newer);
  auto* op = find_op(plan, "big.pak");
  ASSERT_NE(op, nullptr);
  EXPECT_EQ(op->type, updater::OpType::Hdiff);
}

TEST(Planner, ChainVsFullRatio) {
  updater::PatchPlan cheap;
  updater::PatchOp h;
  h.type = updater::OpType::Hdiff;
  h.new_size = 1000;
  h.delta_size = 100;
  cheap.ops.push_back(h);
  EXPECT_TRUE(updater::should_use_patch(cheap));

  updater::PatchPlan expensive;
  updater::PatchOp r;
  r.type = updater::OpType::Hdiff;
  r.new_size = 1000;
  r.delta_size = 900;
  expensive.ops.push_back(r);
  EXPECT_FALSE(updater::should_use_patch(expensive));
}

TEST(ContentRoots, OverlayWins) {
  TempDir base;
  TempDir overlay;
  write_file(base.path / "keep.pak", "base-keep");
  write_file(base.path / "changed.pak", "base-changed");
  write_file(overlay.path / "changed.pak", "overlay-changed");
  write_file(overlay.path / "added.pak", "overlay-added");

  updater::ContentRoots roots(base.path, overlay.path);
  auto inv = roots.scan_effective(updater::default_ignore_patterns());
  ASSERT_TRUE(inv) << inv.error;
  ASSERT_EQ(inv->files.size(), 3u);

  const updater::FileEntry* changed = nullptr;
  const updater::FileEntry* keep = nullptr;
  const updater::FileEntry* added = nullptr;
  for (const auto& f : inv->files) {
    if (f.path == "changed.pak") changed = &f;
    if (f.path == "keep.pak") keep = &f;
    if (f.path == "added.pak") added = &f;
  }
  ASSERT_NE(changed, nullptr);
  ASSERT_NE(keep, nullptr);
  ASSERT_NE(added, nullptr);
  EXPECT_EQ(changed->blake3, updater::hash_bytes(std::string_view("overlay-changed")));
  EXPECT_EQ(keep->blake3, updater::hash_bytes(std::string_view("base-keep")));
  EXPECT_EQ(added->blake3, updater::hash_bytes(std::string_view("overlay-added")));

  auto resolved = roots.resolve_existing("changed.pak");
  ASSERT_TRUE(resolved);
  EXPECT_EQ(*resolved, overlay.path / "changed.pak");
}
