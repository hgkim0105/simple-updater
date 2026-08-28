#include "client.hpp"

#include "apply.hpp"
#include "content_roots.hpp"
#include "hash.hpp"
#include "inventory.hpp"
#include "io.hpp"
#include "manifest.hpp"
#include "nlohmann/json.hpp"
#include "pack_ops.hpp"
#include "patch_format.hpp"
#include "planner.hpp"
#include "sign.hpp"

namespace updater {
namespace {

std::filesystem::path local_json_path(const ClientConfig& cfg) {
  return cfg.patch_dir / ".updater" / "local.json";
}

std::string read_local_version(const ClientConfig& cfg) {
  auto text = slurp_text(local_json_path(cfg));
  if (!text) return {};
  auto j = nlohmann::json::parse(*text, nullptr, false);
  if (j.is_discarded()) return {};
  return j.value("version", "");
}

Status write_local_version(const ClientConfig& cfg, const std::string& version) {
  nlohmann::json j = {{"version", version}, {"platform", cfg.platform}};
  return write_text(local_json_path(cfg), j.dump(2) + "\n");
}

Status maybe_verify(std::string_view json, const ClientConfig& cfg) {
  if (cfg.public_key_hex.empty()) {
    return Status::Ok();
  }
  auto pub = parse_public_key_hex(cfg.public_key_hex);
  if (!pub) return Status::Err(pub.error);
  return verify_json(json, *pub);
}

Result<nlohmann::json> fetch_latest(const ClientConfig& cfg, Downloader& dl) {
  auto text = dl.get_text(join_url(cfg.cdn_base, "latest.json"));
  if (!text) return Result<nlohmann::json>::Err(text.error);
  auto st = maybe_verify(*text, cfg);
  if (!st) return Result<nlohmann::json>::Err(st.error);
  auto j = nlohmann::json::parse(*text, nullptr, false);
  if (j.is_discarded()) return Result<nlohmann::json>::Err("invalid latest.json");
  return Result<nlohmann::json>::Ok(std::move(j));
}

Result<Manifest> fetch_manifest(const ClientConfig& cfg, Downloader& dl, const std::string& rel) {
  auto text = dl.get_text(join_url(cfg.cdn_base, rel));
  if (!text) return Result<Manifest>::Err(text.error);
  auto st = maybe_verify(*text, cfg);
  if (!st) return Result<Manifest>::Err(st.error);
  return manifest_from_json(*text);
}

Status download_cas(Downloader& dl,
                    const ClientConfig& cfg,
                    const FileEntry& file,
                    const std::filesystem::path& dest,
                    ClientProgress progress) {
  auto url = join_url(cfg.cdn_base, cas_rel(to_hex(file.blake3)));
  auto st = dl.get_file(url, dest, true, [&](std::uint64_t d, std::uint64_t t) {
    if (progress) progress("download", d, t);
  });
  if (!st) return st;
  auto digest = hash_file(dest);
  if (!digest) return Status::Err(digest.error);
  if (*digest != file.blake3) {
    return Status::Err("hash mismatch after download: " + file.path);
  }
  return Status::Ok();
}

}  // namespace

Result<CheckResult> client_check(const ClientConfig& cfg, Downloader& dl) {
  CheckResult out;
  out.current = read_local_version(cfg);
  auto latest = fetch_latest(cfg, dl);
  if (!latest) return Result<CheckResult>::Err(latest.error);
  out.latest = latest->value("version", "");
  out.needs_update = out.current != out.latest;
  if (!out.needs_update && !out.latest.empty()) {
    auto man_rel = latest->value("manifest", "versions/" + out.latest + "/manifest.json");
    auto man = fetch_manifest(cfg, dl, man_rel);
    if (!man) return Result<CheckResult>::Err(man.error);
    ContentRoots roots(cfg.base_dir, cfg.patch_dir);
    auto inv = roots.scan_effective(default_ignore_patterns());
    if (inv) {
      Inventory want;
      want.files = man->files;
      auto plan = plan_patch(*inv, *man);
      for (const auto& op : plan.ops) {
        if (op.type != OpType::Keep) {
          out.needs_update = true;
          break;
        }
      }
    } else {
      out.needs_update = true;
    }
  }
  return Result<CheckResult>::Ok(std::move(out));
}

Result<RunResult> client_run(const ClientConfig& cfg, Downloader& dl, ClientProgress progress) {
  if (progress) progress("check", 0, 1);
  auto latest = fetch_latest(cfg, dl);
  if (!latest) return Result<RunResult>::Err(latest.error);
  auto latest_ver = latest->value("version", "");
  auto man_rel = latest->value("manifest", "versions/" + latest_ver + "/manifest.json");
  auto man = fetch_manifest(cfg, dl, man_rel);
  if (!man) return Result<RunResult>::Err(man.error);
  if (progress) progress("check", 1, 1);

  ContentRoots roots(cfg.base_dir, cfg.patch_dir);
  auto inv = roots.scan_effective(default_ignore_patterns());
  if (!inv) {
    inv = Result<Inventory>::Ok(Inventory{});
  }
  auto plan = plan_patch(*inv, *man);
  bool already = true;
  for (const auto& op : plan.ops) {
    if (op.type != OpType::Keep) {
      already = false;
      break;
    }
  }
  RunResult out;
  if (!already) {
    auto current = read_local_version(cfg);
    bool used_patch = false;
    PatchPlan patch_plan;
    if (!current.empty() && current != latest_ver) {
      auto patch_rel = std::string("patches/") + current + "__" + latest_ver + "/patch.json";
      auto ptext = dl.get_text(join_url(cfg.cdn_base, patch_rel));
      if (ptext) {
        auto vst = maybe_verify(*ptext, cfg);
        if (vst) {
          auto parsed = patch_plan_from_json(*ptext);
          if (parsed && should_use_patch(*parsed)) {
            patch_plan = *parsed;
            used_patch = true;
          }
        }
      }
    }

    auto tmp = cfg.patch_dir / ".updater" / "dl";
    ApplyAssets assets;
    if (used_patch) {
      plan = patch_plan;
      for (const auto& op : plan.ops) {
        if (op.type == OpType::Hdiff) {
          auto dest = tmp / "deltas" / op.path;
          auto url = join_url(cfg.cdn_base, std::string("patches/") + plan.from + "__" + plan.to + "/" +
                                                op.delta_rel);
          auto st = dl.get_file(url, dest, true, [&](std::uint64_t d, std::uint64_t t) {
            if (progress) progress("download", d, t);
          });
          if (!st) return Result<RunResult>::Err(st.error);
          assets.deltas[op.path] = dest;
        } else if (op.type == OpType::Replace || op.type == OpType::Add) {
          FileEntry fe;
          fe.path = op.path;
          fe.blake3 = op.new_blake3;
          fe.size = op.new_size;
          auto dest = tmp / "files" / to_hex(op.new_blake3);
          auto st = download_cas(dl, cfg, fe, dest, progress);
          if (!st) return Result<RunResult>::Err(st.error);
          assets.full_files[op.path] = dest;
        }
      }
    } else {
      convert_hdiff_to_replace(plan);
      for (const auto& op : plan.ops) {
        if (op.type == OpType::Replace || op.type == OpType::Add) {
          FileEntry fe;
          fe.path = op.path;
          fe.blake3 = op.new_blake3;
          fe.size = op.new_size;
          auto dest = tmp / "files" / to_hex(op.new_blake3);
          auto st = download_cas(dl, cfg, fe, dest, progress);
          if (!st) return Result<RunResult>::Err(st.error);
          assets.full_files[op.path] = dest;
        }
      }
    }

    if (progress) progress("apply", 0, 1);
    auto applied = apply_plan(roots, plan, assets);
    if (!applied) {
      out.needs_restart = applied.error.find("locked") != std::string::npos;
      return Result<RunResult>::Err(applied.error);
    }
    out.needs_restart = applied->needs_restart;
    if (progress) progress("apply", 1, 1);
  }

  if (progress) progress("verify", 0, 1);
  auto man_tmp = cfg.patch_dir / ".updater" / "latest.manifest.json";
  auto wst = write_text(man_tmp, manifest_to_json(*man));
  if (!wst) return Result<RunResult>::Err(wst.error);
  auto vst = verify_effective(cfg.base_dir, cfg.patch_dir, man_tmp);
  if (!vst) return Result<RunResult>::Err(vst.error);
  auto lst = write_local_version(cfg, latest_ver);
  if (!lst) return Result<RunResult>::Err(lst.error);
  if (progress) progress("verify", 1, 1);

  for (const auto& f : man->files) {
    out.mount_list.push_back(f.path);
  }
  return Result<RunResult>::Ok(std::move(out));
}

}  // namespace updater
