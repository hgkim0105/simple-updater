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
};

struct PatchPlan {
  std::string from;
  std::string to;
  std::string platform;
  std::vector<PatchOp> ops;
};

PatchPlan plan_patch(const Inventory& old_inv, const Manifest& newer);

const char* op_type_name(OpType t);

}  // namespace updater
