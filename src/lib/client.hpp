#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "download.hpp"
#include "error.hpp"

namespace updater {

struct ClientConfig {
  std::filesystem::path base_dir;
  std::filesystem::path patch_dir;
  std::string cdn_base;
  std::string public_key_hex;
  std::string platform;
};

struct CheckResult {
  std::string current;
  std::string latest;
  bool needs_update = false;
};

struct RunResult {
  bool needs_restart = false;
  std::vector<std::string> mount_list;
};

using ClientProgress = std::function<void(const char* phase, std::uint64_t done, std::uint64_t total)>;

Result<CheckResult> client_check(const ClientConfig& cfg, Downloader& dl);
Result<RunResult> client_run(const ClientConfig& cfg, Downloader& dl, ClientProgress progress);

}  // namespace updater
