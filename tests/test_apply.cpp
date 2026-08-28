#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#include <gtest/gtest.h>

#ifndef _WIN32
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

#include "apply.hpp"
#include "hash.hpp"
#include "hdiff.hpp"
#include "inventory.hpp"
#include "planner.hpp"

namespace fs = std::filesystem;

namespace {

struct TempDir {
  fs::path path;
  TempDir() {
    auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    path = fs::temp_directory_path() / ("updater-apply-" + std::to_string(stamp));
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

std::string read_file(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

updater::FileEntry hashed(std::string path, std::string_view data) {
  updater::FileEntry e;
  e.path = std::move(path);
  e.size = data.size();
  e.blake3 = updater::hash_bytes(data);
  e.kind = updater::FileKind::Pak;
  return e;
}

}  // namespace

TEST(Apply, MixedOpsLeavesBaseUntouched) {
  TempDir base;
  TempDir overlay;
  TempDir assets;
  write_file(base.path / "keep.pak", "KEEP");
  write_file(base.path / "changed.pak", "OLD-CHANGED-DATA");
  write_file(base.path / "gone.pak", "GONE");

  const std::string changed_new = "NEW-CHANGED-DATA";
  write_file(assets.path / "added.pak", "ADDED");
  write_file(assets.path / "replaced.pak", "REPLACED");
  write_file(assets.path / "changed-new.pak", changed_new);
  write_file(base.path / "tiny.pak", "TINY-OLD");

  auto d = updater::diff_files(base.path / "changed.pak", assets.path / "changed-new.pak");
  ASSERT_TRUE(d) << d.error;
  write_file(assets.path / "changed.hdiff",
             std::string_view(reinterpret_cast<const char*>(d->delta.data()), d->delta.size()));

  updater::PatchPlan plan;
  {
    updater::PatchOp keep;
    keep.type = updater::OpType::Keep;
    keep.path = "keep.pak";
    plan.ops.push_back(keep);

    updater::PatchOp hdiff;
    hdiff.type = updater::OpType::Hdiff;
    hdiff.path = "changed.pak";
    hdiff.old_size = 16;
    hdiff.new_size = changed_new.size();
    hdiff.new_blake3 = updater::hash_bytes(std::string_view(changed_new));
    plan.ops.push_back(hdiff);

    updater::PatchOp add;
    add.type = updater::OpType::Add;
    add.path = "added.pak";
    add.new_size = 5;
    add.new_blake3 = updater::hash_bytes(std::string_view("ADDED"));
    plan.ops.push_back(add);

    updater::PatchOp replace;
    replace.type = updater::OpType::Replace;
    replace.path = "tiny.pak";
    replace.new_size = 8;
    replace.new_blake3 = updater::hash_bytes(std::string_view("REPLACED"));
    plan.ops.push_back(replace);

    updater::PatchOp del;
    del.type = updater::OpType::Delete;
    del.path = "gone.pak";
    plan.ops.push_back(del);
  }

  updater::ApplyAssets aa;
  aa.deltas["changed.pak"] = assets.path / "changed.hdiff";
  aa.full_files["added.pak"] = assets.path / "added.pak";
  aa.full_files["tiny.pak"] = assets.path / "replaced.pak";

  updater::ContentRoots roots(base.path, overlay.path);
  auto r = updater::apply_plan(roots, plan, aa);
  ASSERT_TRUE(r) << r.error;

  EXPECT_EQ(read_file(base.path / "keep.pak"), "KEEP");
  EXPECT_EQ(read_file(base.path / "changed.pak"), "OLD-CHANGED-DATA");
  EXPECT_EQ(read_file(base.path / "gone.pak"), "GONE");
  EXPECT_EQ(read_file(overlay.path / "changed.pak"), changed_new);
  EXPECT_EQ(read_file(overlay.path / "added.pak"), "ADDED");
  EXPECT_EQ(read_file(overlay.path / "tiny.pak"), "REPLACED");
  EXPECT_FALSE(fs::exists(overlay.path / "gone.pak"));
  EXPECT_FALSE(fs::exists(overlay.path / "keep.pak"));
}

TEST(Apply, RollbackOnCorruptDelta) {
  TempDir base;
  TempDir overlay;
  TempDir assets;
  write_file(base.path / "a.pak", "AAAA-OLD-FILE");
  write_file(overlay.path / "b.pak", "BBBB");
  write_file(assets.path / "b-new.pak", "BBBB-NEW");
  write_file(assets.path / "bad.hdiff", "not-a-delta");

  updater::Inventory old_inv;
  old_inv.files = {hashed("a.pak", "AAAA-OLD-FILE"), hashed("b.pak", "BBBB")};
  updater::Inventory neu;
  neu.files = {hashed("a.pak", "AAAA-NEW-FILE"), hashed("b.pak", "BBBB-NEW")};
  auto plan = updater::plan_patch(old_inv, updater::manifest_from_inventory(neu, "2", "Win64", "live"));

  updater::ApplyAssets aa;
  aa.deltas["a.pak"] = assets.path / "bad.hdiff";
  aa.full_files["b.pak"] = assets.path / "b-new.pak";

  updater::ContentRoots roots(base.path, overlay.path);
  auto r = updater::apply_plan(roots, plan, aa);
  EXPECT_FALSE(r);
  EXPECT_EQ(read_file(base.path / "a.pak"), "AAAA-OLD-FILE");
  EXPECT_EQ(read_file(overlay.path / "b.pak"), "BBBB");
}

TEST(Apply, RejectsEscape) {
  TempDir base;
  TempDir overlay;
  updater::PatchPlan plan;
  updater::PatchOp op;
  op.type = updater::OpType::Add;
  op.path = "../evil.pak";
  plan.ops.push_back(op);
  updater::ContentRoots roots(base.path, overlay.path);
  auto r = updater::apply_plan(roots, plan, {});
  EXPECT_FALSE(r);
}

TEST(Apply, FailsIfTargetLocked) {
#ifndef _WIN32
  TempDir base;
  TempDir overlay;
  TempDir assets;
  write_file(overlay.path / "lock.pak", "OLD");
  write_file(assets.path / "lock.pak", "NEW");
  int fd = ::open((overlay.path / "lock.pak").c_str(), O_RDWR);
  ASSERT_GE(fd, 0);
  ASSERT_EQ(flock(fd, LOCK_EX | LOCK_NB), 0);

  updater::Inventory old_inv;
  old_inv.files = {hashed("lock.pak", "OLD")};
  updater::Inventory neu;
  neu.files = {hashed("lock.pak", "NEW")};
  auto plan = updater::plan_patch(old_inv, updater::manifest_from_inventory(neu, "2", "Win64", "live"));
  updater::ApplyAssets aa;
  aa.full_files["lock.pak"] = assets.path / "lock.pak";
  updater::ContentRoots roots(base.path, overlay.path);
  auto r = updater::apply_plan(roots, plan, aa);
  EXPECT_FALSE(r);
  flock(fd, LOCK_UN);
  ::close(fd);
  EXPECT_EQ(read_file(overlay.path / "lock.pak"), "OLD");
#else
  GTEST_SKIP() << "lock test is POSIX";
#endif
}
