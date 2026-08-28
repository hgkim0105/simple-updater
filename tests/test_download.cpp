#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#include <gtest/gtest.h>

#include "download.hpp"
#include "hash.hpp"
#include "http_server.hpp"

namespace fs = std::filesystem;

TEST(Download, GetTextAndFile) {
  auto dir = fs::temp_directory_path() /
             ("updater-dl-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  fs::create_directories(dir);
  {
    std::ofstream out(dir / "hello.txt");
    out << "hello-cdn";
  }
  testutil::HttpServer server(dir);
  updater::CurlDownloader dl;
  auto text = dl.get_text(server.origin() + "/hello.txt");
  ASSERT_TRUE(text) << text.error;
  EXPECT_EQ(*text, "hello-cdn");

  auto dest = dir / "out.bin";
  auto st = dl.get_file(server.origin() + "/hello.txt", dest, false);
  ASSERT_TRUE(st) << st.error;
  auto hashed = updater::hash_file(dest);
  ASSERT_TRUE(hashed);
  EXPECT_EQ(*hashed, updater::hash_bytes(std::string_view("hello-cdn")));
  fs::remove_all(dir);
}

TEST(Download, ResumeAnd404) {
  auto dir = fs::temp_directory_path() /
             ("updater-dl2-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  fs::create_directories(dir);
  std::string payload(64 * 1024, 'Z');
  {
    std::ofstream out(dir / "blob.bin", std::ios::binary);
    out << payload;
  }
  testutil::HttpServer server(dir);
  updater::CurlDownloader dl;
  auto dest = dir / "partial.bin";
  {
    std::ofstream out(dest, std::ios::binary);
    out.write(payload.data(), 1000);
  }
  auto st = dl.get_file(server.origin() + "/blob.bin", dest, true);
  ASSERT_TRUE(st) << st.error;
  auto hashed = updater::hash_file(dest);
  ASSERT_TRUE(hashed);
  EXPECT_EQ(*hashed, updater::hash_bytes(payload.data(), payload.size()));

  auto missing = dl.get_text(server.origin() + "/nope.json");
  EXPECT_FALSE(missing);
  fs::remove_all(dir);
}
