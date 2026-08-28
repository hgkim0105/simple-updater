#include "pack_ops.hpp"

#include <fstream>
#include <map>

#include "nlohmann/json.hpp"

#include "apply.hpp"
#include "content_roots.hpp"
#include "hdiff.hpp"
#include "inventory.hpp"
#include "manifest.hpp"
#include "patch_format.hpp"
#include "planner.hpp"

namespace updater {
namespace {

Result<std::string> slurp(const std::filesystem::path& path) {
  std::ifstream in(path);
  if (!in) {
    return Result<std::string>::Err("failed to read " + path.string());
  }
  return Result<std::string>::Ok(std::string((std::istreambuf_iterator<char>(in)),
                                             std::istreambuf_iterator<char>()));
}

Status write_text(const std::filesystem::path& path, std::string_view text) {
  std::filesystem::create_directories(path.parent_path());
  std::ofstream out(path);
  if (!out) return Status::Err("failed to write " + path.string());
  out << text;
  return Status::Ok();
}

}  // namespace

Result<DiffOutput> write_diff_package(const std::filesystem::path& old_dir,
                                      const std::filesystem::path& new_dir,
                                      const std::filesystem::path& old_manifest_path,
                                      const std::filesystem::path& new_manifest_path,
                                      const std::filesystem::path& out_dir) {
  auto old_text = slurp(old_manifest_path);
  if (!old_text) return Result<DiffOutput>::Err(old_text.error);
  auto new_text = slurp(new_manifest_path);
  if (!new_text) return Result<DiffOutput>::Err(new_text.error);
  auto old_m = manifest_from_json(*old_text);
  if (!old_m) return Result<DiffOutput>::Err(old_m.error);
  auto new_m = manifest_from_json(*new_text);
  if (!new_m) return Result<DiffOutput>::Err(new_m.error);

  Inventory old_inv;
  old_inv.files = old_m->files;
  auto plan = plan_patch(old_inv, *new_m);
  plan.from = old_m->version;

  ApplyAssets assets;  // unused here
  (void)assets;

  std::map<std::string, std::string> delta_rel;
  std::size_t delta_i = 0;
  std::error_code ec;
  std::filesystem::create_directories(out_dir / "deltas", ec);
  std::filesystem::create_directories(out_dir / "files", ec);

  DiffOutput summary;
  summary.op_count = plan.ops.size();

  for (auto& op : plan.ops) {
    if (op.type == OpType::Hdiff) {
      auto d = diff_files(old_dir / op.path, new_dir / op.path);
      if (!d) return Result<DiffOutput>::Err(d.error);
      if (d->use_replace) {
        op.type = OpType::Replace;
      } else {
        auto rel = "deltas/" + std::to_string(delta_i++) + ".hdiff";
        auto dest = out_dir / rel;
        std::ofstream out(dest, std::ios::binary);
        out.write(reinterpret_cast<const char*>(d->delta.data()),
                  static_cast<std::streamsize>(d->delta.size()));
        if (!out) return Result<DiffOutput>::Err("failed to write " + dest.string());
        delta_rel[op.path] = rel;
        ++summary.hdiff_count;
      }
    }
    if (op.type == OpType::Replace || op.type == OpType::Add) {
      auto src = new_dir / op.path;
      auto dest = out_dir / "files" / to_hex(op.new_blake3);
      std::filesystem::copy_file(src, dest, std::filesystem::copy_options::overwrite_existing, ec);
      if (ec) {
        return Result<DiffOutput>::Err("copy full file failed: " + src.string());
      }
    }
  }

  auto json = patch_plan_to_json(plan, delta_rel);
  auto st = write_text(out_dir / "patch.json", json);
  if (!st) return Result<DiffOutput>::Err(st.error);
  return Result<DiffOutput>::Ok(summary);
}

Status verify_tree(const std::filesystem::path& dir, const std::filesystem::path& manifest_path) {
  auto text = slurp(manifest_path);
  if (!text) return Status::Err(text.error);
  auto m = manifest_from_json(*text);
  if (!m) return Status::Err(m.error);
  auto inv = scan_tree(dir, default_ignore_patterns());
  if (!inv) return Status::Err(inv.error);
  std::map<std::string, FileEntry> have;
  for (const auto& f : inv->files) have[f.path] = f;
  for (const auto& f : m->files) {
    auto it = have.find(f.path);
    if (it == have.end()) {
      return Status::Err("missing " + f.path);
    }
    if (it->second.blake3 != f.blake3) {
      return Status::Err("hash mismatch " + f.path);
    }
  }
  return Status::Ok();
}

Status verify_effective(const std::filesystem::path& base_dir,
                        const std::filesystem::path& patch_dir,
                        const std::filesystem::path& manifest_path) {
  auto text = slurp(manifest_path);
  if (!text) return Status::Err(text.error);
  auto m = manifest_from_json(*text);
  if (!m) return Status::Err(m.error);
  ContentRoots roots(base_dir, patch_dir);
  auto inv = roots.scan_effective(default_ignore_patterns());
  if (!inv) return Status::Err(inv.error);
  std::map<std::string, FileEntry> have;
  for (const auto& f : inv->files) have[f.path] = f;
  for (const auto& f : m->files) {
    auto it = have.find(f.path);
    if (it == have.end()) {
      return Status::Err("missing " + f.path);
    }
    if (it->second.blake3 != f.blake3) {
      return Status::Err("hash mismatch " + f.path);
    }
  }
  return Status::Ok();
}

Status apply_package(const std::filesystem::path& base_dir,
                     const std::filesystem::path& patch_dir,
                     const std::filesystem::path& package_dir) {
  auto text = slurp(package_dir / "patch.json");
  if (!text) return Status::Err(text.error);
  auto plan = patch_plan_from_json(*text);
  if (!plan) return Status::Err(plan.error);

  nlohmann::json j;
  try {
    j = nlohmann::json::parse(*text);
  } catch (const nlohmann::json::exception& ex) {
    return Status::Err(ex.what());
  }

  ApplyAssets assets;
  for (const auto& item : j["ops"]) {
    auto path = item.value("path", "");
    auto type = item.value("op", "");
    if (type == "hdiff") {
      assets.deltas[path] = package_dir / item.value("delta", "");
    }
    if (type == "replace" || type == "add") {
      auto hex = item.contains("new_blake3") ? item.value("new_blake3", "") : item.value("blake3", "");
      assets.full_files[path] = package_dir / "files" / hex;
    }
  }

  ContentRoots roots(base_dir, patch_dir);
  auto r = apply_plan(roots, *plan, assets);
  if (!r) return Status::Err(r.error);
  return Status::Ok();
}

}  // namespace updater
