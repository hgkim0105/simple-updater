#pragma once

#include <filesystem>
#include <map>
#include <string>

#include "content_roots.hpp"
#include "error.hpp"
#include "planner.hpp"

namespace updater {

struct ApplyAssets {
  std::map<std::string, std::filesystem::path> deltas;
  std::map<std::string, std::filesystem::path> full_files;
};

struct ApplyResult {
  bool needs_restart = false;
};

Result<ApplyResult> apply_plan(const ContentRoots& roots,
                               const PatchPlan& plan,
                               const ApplyAssets& assets);

}  // namespace updater
