#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>

#include "error.hpp"

namespace updater {

using DownloadProgress = std::function<void(std::uint64_t done, std::uint64_t total)>;

class Downloader {
 public:
  virtual ~Downloader() = default;
  virtual Result<std::string> get_text(const std::string& url) = 0;
  virtual Status get_file(const std::string& url,
                          const std::filesystem::path& dest,
                          bool resume,
                          DownloadProgress progress = {}) = 0;
};

class CurlDownloader : public Downloader {
 public:
  Result<std::string> get_text(const std::string& url) override;
  Status get_file(const std::string& url,
                  const std::filesystem::path& dest,
                  bool resume,
                  DownloadProgress progress = {}) override;
};

}  // namespace updater
