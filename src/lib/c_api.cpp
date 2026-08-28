#include "updater/updater.h"

#include <cstring>
#include <string>
#include <vector>

#include "client.hpp"

using updater::CheckResult;
using updater::ClientConfig;
using updater::CurlDownloader;
using updater::RunResult;

struct Updater {
  ClientConfig cfg;
  std::string last_error;
  std::vector<std::string> mount;
  std::vector<const char*> mount_c;
  bool needs_restart = false;
};

namespace {

void copy_buf(char* dest, std::size_t n, const std::string& s) {
  if (n == 0) return;
  std::size_t m = s.size() < n - 1 ? s.size() : n - 1;
  std::memcpy(dest, s.data(), m);
  dest[m] = 0;
}

ClientConfig from_c(const UpdaterConfig* c) {
  ClientConfig cfg;
  if (c->base_dir) cfg.base_dir = c->base_dir;
  if (c->patch_dir) cfg.patch_dir = c->patch_dir;
  if (c->cdn_base) cfg.cdn_base = c->cdn_base;
  if (c->public_key_hex) cfg.public_key_hex = c->public_key_hex;
  if (c->platform) cfg.platform = c->platform;
  return cfg;
}

}  // namespace

extern "C" {

Updater* updater_create(const UpdaterConfig* config) {
  if (!config || !config->patch_dir) {
    return nullptr;
  }
  auto* u = new Updater;
  u->cfg = from_c(config);
  return u;
}

int updater_check(Updater* u, UpdaterCheckResult* out) {
  if (!u || !out) return -1;
  CurlDownloader dl;
  auto r = updater::client_check(u->cfg, dl);
  if (!r) {
    u->last_error = r.error;
    return -1;
  }
  copy_buf(out->current, sizeof(out->current), r->current);
  copy_buf(out->latest, sizeof(out->latest), r->latest);
  out->needs_update = r->needs_update ? 1 : 0;
  return 0;
}

int updater_run(Updater* u, UpdaterProgress progress, void* user) {
  if (!u) return -1;
  CurlDownloader dl;
  auto r = updater::client_run(u->cfg, dl, [&](const char* phase, uint64_t done, uint64_t total) {
    if (progress) progress(user, phase, done, total);
  });
  if (!r) {
    u->last_error = r.error;
    u->needs_restart = r.error.find("locked") != std::string::npos;
    return -1;
  }
  u->needs_restart = r->needs_restart;
  u->mount = r->mount_list;
  u->mount_c.clear();
  u->mount_c.reserve(u->mount.size());
  for (const auto& s : u->mount) {
    u->mount_c.push_back(s.c_str());
  }
  return 0;
}

int updater_mount_list(Updater* u, const char*** paths, int* count) {
  if (!u || !paths || !count) return -1;
  *paths = u->mount_c.empty() ? nullptr : u->mount_c.data();
  *count = static_cast<int>(u->mount_c.size());
  return 0;
}

int updater_needs_restart(Updater* u) { return u && u->needs_restart ? 1 : 0; }

const char* updater_last_error(Updater* u) {
  if (!u) return "null updater";
  return u->last_error.c_str();
}

void updater_destroy(Updater* u) { delete u; }

}  // extern "C"
