#include <iostream>
#include <string>

#include <CLI/CLI.hpp>

#include "updater/updater.h"

int main(int argc, char** argv) {
  CLI::App app{"simple-updater development host"};
  std::string base_dir;
  std::string patch_dir;
  std::string cdn;
  std::string pubkey;
  std::string platform = "Win64";
  app.add_option("--base-dir", base_dir);
  app.add_option("--patch-dir", patch_dir)->required();
  app.add_option("--cdn", cdn)->required();
  app.add_option("--public-key", pubkey);
  app.add_option("--platform", platform);
  CLI11_PARSE(app, argc, argv);

  UpdaterConfig cfg{};
  cfg.base_dir = base_dir.empty() ? nullptr : base_dir.c_str();
  cfg.patch_dir = patch_dir.c_str();
  cfg.cdn_base = cdn.c_str();
  cfg.public_key_hex = pubkey.empty() ? nullptr : pubkey.c_str();
  cfg.platform = platform.c_str();

  auto* u = updater_create(&cfg);
  if (!u) {
    std::cerr << "updater_create failed\n";
    return 1;
  }
  int rc = updater_run(u, [](void*, const char* phase, uint64_t done, uint64_t total) {
    std::cerr << phase << " " << done << "/" << total << "\n";
  }, nullptr);
  if (rc != 0) {
    std::cerr << updater_last_error(u) << "\n";
    if (updater_needs_restart(u)) {
      std::cerr << "needs_restart\n";
    }
    updater_destroy(u);
    return 1;
  }
  const char** paths = nullptr;
  int count = 0;
  updater_mount_list(u, &paths, &count);
  for (int i = 0; i < count; ++i) {
    std::cout << paths[i] << "\n";
  }
  updater_destroy(u);
  return 0;
}
