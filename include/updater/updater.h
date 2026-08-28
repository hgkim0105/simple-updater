#ifndef UPDATER_UPDATER_H
#define UPDATER_UPDATER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define UPDATER_VERSION "0.1.0"

typedef struct Updater Updater;

typedef struct UpdaterConfig {
  const char* base_dir;
  const char* patch_dir;
  const char* cdn_base;
  const char* public_key_hex;
  const char* platform;
} UpdaterConfig;

typedef void (*UpdaterProgress)(void* user, const char* phase, uint64_t done, uint64_t total);

typedef struct UpdaterCheckResult {
  char current[64];
  char latest[64];
  int needs_update;
} UpdaterCheckResult;

Updater* updater_create(const UpdaterConfig* config);
int updater_check(Updater* u, UpdaterCheckResult* out);
int updater_run(Updater* u, UpdaterProgress progress, void* user);
int updater_mount_list(Updater* u, const char*** paths, int* count);
int updater_needs_restart(Updater* u);
const char* updater_last_error(Updater* u);
void updater_destroy(Updater* u);

#ifdef __cplusplus
}
#endif

#endif
