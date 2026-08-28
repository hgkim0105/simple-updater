#include "pack_ops.hpp"

#include <fstream>
#include <map>

#include "nlohmann/json.hpp"

#include "apply.hpp"
#include "content_roots.hpp"
#include "hdiff.hpp"
#include "inventory.hpp"
#include "io.hpp"
#include "manifest.hpp"
#include "patch_format.hpp"
#include "planner.hpp"
#include "sign.hpp"

namespace updater {

Result<DiffOutput> write_diff_package(const std::filesystem::path& old_dir,
                                      const std::filesystem::path& new_dir,
                                      const std::filesystem::path& old_manifest_path,
                                      const std::filesystem::path& new_manifest_path,
                                      const std::filesystem::path& out_dir) {
  auto old_text = slurp_text(old_manifest_path);
  if (!old_text) return Result<DiffOutput>::Err(old_text.error);
  auto new_text = slurp_text(new_manifest_path);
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
        op.delta_rel = rel;
        op.delta_size = d->delta.size();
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
  auto text = slurp_text(manifest_path);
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
  auto text = slurp_text(manifest_path);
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
  auto text = slurp_text(package_dir / "patch.json");
  if (!text) return Status::Err(text.error);
  auto plan = patch_plan_from_json(*text);
  if (!plan) return Status::Err(plan.error);

  ApplyAssets assets;
  for (const auto& op : plan->ops) {
    if (op.type == OpType::Hdiff) {
      assets.deltas[op.path] = package_dir / op.delta_rel;
    }
    if (op.type == OpType::Replace || op.type == OpType::Add) {
      assets.full_files[op.path] = package_dir / "files" / to_hex(op.new_blake3);
    }
  }

  ContentRoots roots(base_dir, patch_dir);
  auto r = apply_plan(roots, *plan, assets);
  if (!r) return Status::Err(r.error);
  return Status::Ok();
}

Status publish_cdn(const PublishSpec& spec) {
  auto kp = load_keypair(spec.key_path);
  if (!kp) return Status::Err(kp.error);
  auto man_text = slurp_text(spec.manifest_path);
  if (!man_text) return Status::Err(man_text.error);
  auto man = manifest_from_json(*man_text);
  if (!man) return Status::Err(man.error);

  auto root = spec.cdn_root / spec.channel / spec.platform;
  auto signed_man = sign_json(*man_text, *kp);
  if (!signed_man) return Status::Err(signed_man.error);
  auto st = write_text(root / "versions" / man->version / "manifest.json", *signed_man);
  if (!st) return st;

  std::error_code ec;
  for (const auto& f : man->files) {
    auto src = spec.files_from / f.path;
    auto dest = root / cas_rel(to_hex(f.blake3));
    std::filesystem::create_directories(dest.parent_path(), ec);
    std::filesystem::copy_file(src, dest, std::filesystem::copy_options::overwrite_existing, ec);
    if (ec) {
      return Status::Err("publish copy failed: " + src.string() + " -> " + dest.string());
    }
  }

  nlohmann::json latest = {
      {"channel", spec.channel},
      {"platform", spec.platform},
      {"version", man->version},
      {"min_updater", "0.1.0"},
      {"manifest", "versions/" + man->version + "/manifest.json"},
  };
  auto signed_latest = sign_json(latest.dump(), *kp);
  if (!signed_latest) return Status::Err(signed_latest.error);
  st = write_text(root / "latest.json", *signed_latest);
  if (!st) return st;

  if (!spec.patch_package.empty()) {
    auto ptext = slurp_text(spec.patch_package / "patch.json");
    if (!ptext) return Status::Err(ptext.error);
    auto plan = patch_plan_from_json(*ptext);
    if (!plan) return Status::Err(plan.error);
    auto dest_patch = root / "patches" / (plan->from + "__" + plan->to);
    auto signed_patch = sign_json(*ptext, *kp);
    if (!signed_patch) return Status::Err(signed_patch.error);
    st = write_text(dest_patch / "patch.json", *signed_patch);
    if (!st) return st;
    if (std::filesystem::exists(spec.patch_package / "deltas")) {
      std::filesystem::copy(spec.patch_package / "deltas", dest_patch / "deltas",
                            std::filesystem::copy_options::overwrite_existing |
                                std::filesystem::copy_options::recursive,
                            ec);
      if (ec) return Status::Err("copy deltas failed: " + ec.message());
    }
  }
  return Status::Ok();
}

}  // namespace updater
