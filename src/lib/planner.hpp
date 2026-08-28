#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "hash.hpp"
#include "inventory.hpp"
#include "manifest.hpp"

namespace updater {

enum class OpType { Keep, Hdiff, Replace, Add, Delete };

struct PatchOp {
  OpType type = OpType::Keep;
  std::string path;
  Blake3 old_blake3{};
  Blake3 new_blake3{};
  std::uint64_t old_size = 0;
  std::uint64_t new_size = 0;
  std::uint64_t delta_size = 0;
  std::string delta_rel;
};

struct PatchPlan {
  std::string from;
  std::string to;
  std::string platform;
  std::vector<PatchOp> ops;
};

PatchPlan plan_patch(const Inventory& old_inv, const Manifest& newer);

const char* op_type_name(OpType t);

std::uint64_t estimate_patch_bytes(const PatchPlan& plan);
std::uint64_t estimate_full_changed_bytes(const PatchPlan& plan);
bool should_use_patch(const PatchPlan& plan);

void convert_hdiff_to_replace(PatchPlan& plan);

}  // namespace updater
