#include "patch_format.hpp"

#include "nlohmann/json.hpp"
#include "path_safety.hpp"

namespace updater {
namespace {

Result<OpType> op_from_name(std::string_view name) {
  if (name == "keep") return Result<OpType>::Ok(OpType::Keep);
  if (name == "hdiff") return Result<OpType>::Ok(OpType::Hdiff);
  if (name == "replace") return Result<OpType>::Ok(OpType::Replace);
  if (name == "add") return Result<OpType>::Ok(OpType::Add);
  if (name == "delete") return Result<OpType>::Ok(OpType::Delete);
  return Result<OpType>::Err("unknown op: " + std::string(name));
}

}  // namespace

std::string patch_plan_to_json(const PatchPlan& plan,
                               const std::map<std::string, std::string>& delta_relpaths) {
  nlohmann::json ops = nlohmann::json::array();
  for (const auto& op : plan.ops) {
    nlohmann::json j = {{"op", op_type_name(op.type)}, {"path", op.path}};
    if (op.type != OpType::Add && op.type != OpType::Keep) {
      if (op.old_size || op.type == OpType::Delete || op.type == OpType::Hdiff ||
          op.type == OpType::Replace) {
        j["old_blake3"] = to_hex(op.old_blake3);
        j["old_size"] = op.old_size;
      }
    }
    if (op.type != OpType::Delete) {
      j["blake3"] = to_hex(op.new_blake3);
      j["size"] = op.new_size;
    }
    if (op.type == OpType::Hdiff) {
      auto rel = op.delta_rel;
      auto it = delta_relpaths.find(op.path);
      if (it != delta_relpaths.end()) {
        rel = it->second;
      }
      if (!rel.empty()) {
        j["delta"] = rel;
      }
      j["new_blake3"] = to_hex(op.new_blake3);
      j["new_size"] = op.new_size;
      j["delta_size"] = op.delta_size;
    }
    ops.push_back(std::move(j));
  }
  nlohmann::json j = {
      {"format", 1},
      {"from", plan.from},
      {"to", plan.to},
      {"platform", plan.platform},
      {"ops", std::move(ops)},
  };
  return j.dump(2) + "\n";
}

Result<PatchPlan> patch_plan_from_json(std::string_view json_text) {
  nlohmann::json j;
  try {
    j = nlohmann::json::parse(json_text);
  } catch (const nlohmann::json::exception& ex) {
    return Result<PatchPlan>::Err(std::string("patch json: ") + ex.what());
  }
  if (j.value("format", 0) != 1) {
    return Result<PatchPlan>::Err("unsupported patch format");
  }
  PatchPlan plan;
  plan.from = j.value("from", "");
  plan.to = j.value("to", "");
  plan.platform = j.value("platform", "");
  if (!j.contains("ops") || !j["ops"].is_array()) {
    return Result<PatchPlan>::Err("patch missing ops");
  }
  for (const auto& item : j["ops"]) {
    PatchOp op;
    auto type = op_from_name(item.value("op", ""));
    if (!type) return Result<PatchPlan>::Err(type.error);
    op.type = *type;
    auto path = item.value("path", "");
    auto n = normalize_rel_path(path);
    if (!n) return Result<PatchPlan>::Err("unsafe op path: " + path);
    op.path = *n;
    if (item.contains("old_blake3")) {
      auto d = from_hex(item.value("old_blake3", ""));
      if (!d) return Result<PatchPlan>::Err(d.error);
      op.old_blake3 = *d;
    }
    if (item.contains("blake3") || item.contains("new_blake3")) {
      auto hex = item.contains("new_blake3") ? item.value("new_blake3", "") : item.value("blake3", "");
      auto d = from_hex(hex);
      if (!d) return Result<PatchPlan>::Err(d.error);
      op.new_blake3 = *d;
    }
    op.old_size = item.value("old_size", static_cast<std::uint64_t>(0));
    op.new_size = item.contains("new_size") ? item.value("new_size", static_cast<std::uint64_t>(0))
                                            : item.value("size", static_cast<std::uint64_t>(0));
    op.delta_size = item.value("delta_size", static_cast<std::uint64_t>(0));
    op.delta_rel = item.value("delta", "");
    plan.ops.push_back(std::move(op));
  }
  return Result<PatchPlan>::Ok(std::move(plan));
}

}  // namespace updater
