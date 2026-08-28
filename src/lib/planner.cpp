#include "planner.hpp"

#include <algorithm>
#include <map>

#include "thresholds.hpp"

namespace updater {

const char* op_type_name(OpType t) {
  switch (t) {
    case OpType::Keep:
      return "keep";
    case OpType::Hdiff:
      return "hdiff";
    case OpType::Replace:
      return "replace";
    case OpType::Add:
      return "add";
    case OpType::Delete:
      return "delete";
  }
  return "keep";
}

PatchPlan plan_patch(const Inventory& old_inv, const Manifest& newer) {
  std::map<std::string, const FileEntry*> old_by;
  for (const auto& f : old_inv.files) {
    old_by.emplace(f.path, &f);
  }
  std::map<std::string, const FileEntry*> new_by;
  for (const auto& f : newer.files) {
    new_by.emplace(f.path, &f);
  }

  PatchPlan plan;
  plan.to = newer.version;
  plan.platform = newer.platform;

  for (const auto& [path, neu] : new_by) {
    PatchOp op;
    op.path = path;
    op.new_blake3 = neu->blake3;
    op.new_size = neu->size;
    auto it = old_by.find(path);
    if (it == old_by.end()) {
      op.type = OpType::Add;
      plan.ops.push_back(std::move(op));
      continue;
    }
    const auto* old = it->second;
    op.old_blake3 = old->blake3;
    op.old_size = old->size;
    if (old->blake3 == neu->blake3) {
      op.type = OpType::Keep;
    } else if (std::min(old->size, neu->size) < kFullReplaceMax) {
      op.type = OpType::Replace;
    } else {
      op.type = OpType::Hdiff;
    }
    plan.ops.push_back(std::move(op));
  }

  for (const auto& [path, old] : old_by) {
    if (new_by.contains(path)) {
      continue;
    }
    PatchOp op;
    op.type = OpType::Delete;
    op.path = path;
    op.old_blake3 = old->blake3;
    op.old_size = old->size;
    plan.ops.push_back(std::move(op));
  }

  std::sort(plan.ops.begin(), plan.ops.end(),
            [](const PatchOp& a, const PatchOp& b) { return a.path < b.path; });
  return plan;
}

std::uint64_t estimate_patch_bytes(const PatchPlan& plan) {
  std::uint64_t n = 0;
  for (const auto& op : plan.ops) {
    if (op.type == OpType::Keep || op.type == OpType::Delete) {
      continue;
    }
    if (op.type == OpType::Hdiff) {
      n += op.delta_size;
    } else {
      n += op.new_size;
    }
  }
  return n;
}

std::uint64_t estimate_full_changed_bytes(const PatchPlan& plan) {
  std::uint64_t n = 0;
  for (const auto& op : plan.ops) {
    if (op.type == OpType::Keep || op.type == OpType::Delete) {
      continue;
    }
    n += op.new_size;
  }
  return n;
}

bool should_use_patch(const PatchPlan& plan) {
  auto full = estimate_full_changed_bytes(plan);
  if (full == 0) {
    return true;
  }
  return static_cast<double>(estimate_patch_bytes(plan)) <= kChainVsFullRatio * static_cast<double>(full);
}

void convert_hdiff_to_replace(PatchPlan& plan) {
  for (auto& op : plan.ops) {
    if (op.type == OpType::Hdiff) {
      op.type = OpType::Replace;
      op.delta_rel.clear();
      op.delta_size = 0;
    }
  }
}

}  // namespace updater
