#include <gtest/gtest.h>

#include "path_safety.hpp"

using updater::is_safe_rel_path;
using updater::normalize_rel_path;

TEST(PathSafety, AcceptsSimpleRelative) {
  auto p = normalize_rel_path("pakchunk0-Windows.pak");
  ASSERT_TRUE(p) << p.error;
  EXPECT_EQ(*p, "pakchunk0-Windows.pak");
}

TEST(PathSafety, AcceptsNested) {
  auto p = normalize_rel_path("a/b/c.pak");
  ASSERT_TRUE(p) << p.error;
  EXPECT_EQ(*p, "a/b/c.pak");
}

TEST(PathSafety, RejectsDotDot) {
  EXPECT_FALSE(is_safe_rel_path(".."));
  EXPECT_FALSE(is_safe_rel_path("../x"));
  EXPECT_FALSE(is_safe_rel_path("a/../b"));
  EXPECT_FALSE(is_safe_rel_path("a/b/.."));
}

TEST(PathSafety, RejectsAbsolute) {
  EXPECT_FALSE(is_safe_rel_path("/etc/passwd"));
  EXPECT_FALSE(is_safe_rel_path("/foo/bar"));
}

TEST(PathSafety, RejectsWindowsDrive) {
  EXPECT_FALSE(is_safe_rel_path("C:/windows"));
  EXPECT_FALSE(is_safe_rel_path("c:foo"));
}

TEST(PathSafety, RejectsBackslash) {
  EXPECT_FALSE(is_safe_rel_path("foo\\bar"));
  EXPECT_FALSE(is_safe_rel_path("C:\\windows"));
}

TEST(PathSafety, RejectsEmptyComponents) {
  EXPECT_FALSE(is_safe_rel_path("foo//bar"));
  EXPECT_FALSE(is_safe_rel_path("foo/"));
  EXPECT_FALSE(is_safe_rel_path(""));
}

TEST(PathSafety, RejectsDotComponent) {
  EXPECT_FALSE(is_safe_rel_path("./x"));
  EXPECT_FALSE(is_safe_rel_path("a/./b"));
}

TEST(PathSafety, RejectsNul) {
  std::string with_nul("a");
  with_nul.push_back('\0');
  with_nul.append("b");
  EXPECT_FALSE(is_safe_rel_path(with_nul));
}
