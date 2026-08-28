#pragma once

#include <map>
#include <string>
#include <string_view>

#include "error.hpp"
#include "planner.hpp"

namespace updater {

std::string patch_plan_to_json(const PatchPlan& plan,
                               const std::map<std::string, std::string>& delta_relpaths);

Result<PatchPlan> patch_plan_from_json(std::string_view json_text);

}  // namespace updater
