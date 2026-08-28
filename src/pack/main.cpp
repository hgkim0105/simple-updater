#include <fstream>
#include <iostream>
#include <string>

#include <CLI/CLI.hpp>

#include "inventory.hpp"
#include "io.hpp"
#include "pack_ops.hpp"
#include "sign.hpp"

int main(int argc, char** argv) {
  CLI::App app{"Unreal content pack/diff tool"};
  app.require_subcommand(1);

  auto* inventory_cmd = app.add_subcommand("inventory", "Hash a content directory into a manifest JSON");
  std::string dir;
  std::string out_path;
  std::string version;
  std::string platform;
  std::string channel = "live";
  inventory_cmd->add_option("dir", dir, "Content directory")->required();
  inventory_cmd->add_option("-o,--output", out_path, "Output JSON path")->required();
  inventory_cmd->add_option("--version", version, "Content version");
  inventory_cmd->add_option("--platform", platform, "Win64 / Linux / Mac / Android / IOS");
  inventory_cmd->add_option("--channel", channel, "Channel name");
  std::string inventory_key;
  inventory_cmd->add_option("--key", inventory_key, "Ed25519 seed key to sign the manifest");

  auto* keygen_cmd = app.add_subcommand("keygen", "Write a new Ed25519 seed key");
  std::string key_out;
  keygen_cmd->add_option("-o,--output", key_out, "Seed key path")->required();

  auto* publish_cmd = app.add_subcommand("publish", "Publish a signed static CDN tree");
  std::string cdn_root;
  std::string pub_channel = "live";
  std::string pub_platform;
  std::string pub_manifest;
  std::string pub_files;
  std::string pub_patch;
  std::string pub_key;
  publish_cmd->add_option("--cdn-root", cdn_root)->required();
  publish_cmd->add_option("--channel", pub_channel);
  publish_cmd->add_option("--platform", pub_platform)->required();
  publish_cmd->add_option("--manifest", pub_manifest)->required();
  publish_cmd->add_option("--files-from", pub_files)->required();
  publish_cmd->add_option("--patch-src", pub_patch, "Optional local patch package");
  publish_cmd->add_option("--key", pub_key)->required();

  auto* diff_cmd = app.add_subcommand("diff", "Build a local patch package between two content trees");
  std::string old_dir;
  std::string new_dir;
  std::string old_manifest;
  std::string new_manifest;
  std::string diff_out;
  diff_cmd->add_option("--old-dir", old_dir)->required();
  diff_cmd->add_option("--new-dir", new_dir)->required();
  diff_cmd->add_option("--old-manifest", old_manifest)->required();
  diff_cmd->add_option("--new-manifest", new_manifest)->required();
  diff_cmd->add_option("--out-dir", diff_out)->required();

  auto* verify_cmd = app.add_subcommand("verify", "Verify a content tree against a manifest");
  std::string verify_dir;
  std::string verify_manifest;
  std::string verify_base;
  verify_cmd->add_option("dir", verify_dir, "Patch dir or single tree")->required();
  verify_cmd->add_option("--manifest", verify_manifest)->required();
  verify_cmd->add_option("--base-dir", verify_base, "Optional read-only base");

  auto* apply_cmd = app.add_subcommand("apply", "Apply a local patch package onto an overlay");
  std::string apply_base;
  std::string apply_patch;
  std::string apply_src;
  apply_cmd->add_option("--base-dir", apply_base)->required();
  apply_cmd->add_option("--patch-dir", apply_patch)->required();
  apply_cmd->add_option("--patch-src", apply_src, "Directory containing patch.json")->required();

  CLI11_PARSE(app, argc, argv);

  if (inventory_cmd->parsed()) {
    auto inv = updater::scan_tree(dir, updater::default_ignore_patterns());
    if (!inv) {
      std::cerr << inv.error << "\n";
      return 1;
    }
    auto json = updater::inventory_to_json(*inv, version, platform, channel);
    std::ofstream out(out_path);
    if (!out) {
      std::cerr << "failed to write " << out_path << "\n";
      return 1;
    }
    if (!inventory_key.empty()) {
      auto kp = updater::load_keypair(inventory_key);
      if (!kp) {
        std::cerr << kp.error << "\n";
        return 1;
      }
      auto signed_json = updater::sign_json(json, *kp);
      if (!signed_json) {
        std::cerr << signed_json.error << "\n";
        return 1;
      }
      json = *signed_json;
    }
    out << json;
    std::cerr << "wrote " << inv->files.size() << " files to " << out_path << "\n";
    return 0;
  }

  if (keygen_cmd->parsed()) {
    auto kp = updater::generate_keypair();
    if (!kp) {
      std::cerr << kp.error << "\n";
      return 1;
    }
    auto st = updater::save_seed(key_out, *kp);
    if (!st) {
      std::cerr << st.error << "\n";
      return 1;
    }
    std::cout << updater::public_key_hex(*kp) << "\n";
    return 0;
  }

  if (publish_cmd->parsed()) {
    updater::PublishSpec spec;
    spec.cdn_root = cdn_root;
    spec.channel = pub_channel;
    spec.platform = pub_platform;
    spec.manifest_path = pub_manifest;
    spec.files_from = pub_files;
    spec.patch_package = pub_patch;
    spec.key_path = pub_key;
    auto st = updater::publish_cdn(spec);
    if (!st) {
      std::cerr << st.error << "\n";
      return 1;
    }
    std::cerr << "published " << spec.channel << "/" << spec.platform << "\n";
    return 0;
  }

  if (diff_cmd->parsed()) {
    auto r = updater::write_diff_package(old_dir, new_dir, old_manifest, new_manifest, diff_out);
    if (!r) {
      std::cerr << r.error << "\n";
      return 1;
    }
    std::cerr << "wrote patch with " << r->op_count << " ops (" << r->hdiff_count << " hdiff)\n";
    return 0;
  }

  if (verify_cmd->parsed()) {
    updater::Status st;
    if (verify_base.empty()) {
      st = updater::verify_tree(verify_dir, verify_manifest);
    } else {
      st = updater::verify_effective(verify_base, verify_dir, verify_manifest);
    }
    if (!st) {
      std::cerr << st.error << "\n";
      return 1;
    }
    std::cerr << "ok\n";
    return 0;
  }

  if (apply_cmd->parsed()) {
    auto st = updater::apply_package(apply_base, apply_patch, apply_src);
    if (!st) {
      std::cerr << st.error << "\n";
      return 1;
    }
    std::cerr << "applied\n";
    return 0;
  }

  return 1;
}
