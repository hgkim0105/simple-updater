# Unreal integration

1. Boot map = patcher UI. Do **not** mount content paks yet.
2. `base_dir` = `FPaths::ProjectContentDir() / "Paks"`
3. `patch_dir` = a writable overlay, e.g. `FPaths::ProjectSavedDir() / "Paks"` or a project `Patches/` folder
4. Link `libupdater` and call the C API:

```c
UpdaterConfig cfg = {
  .base_dir = TCHAR_TO_UTF8(*baseDir),
  .patch_dir = TCHAR_TO_UTF8(*patchDir),
  .cdn_base = "https://cdn.example.com/live/Win64",
  .public_key_hex = "/* 32-byte ed25519 hex baked into the binary */",
  .platform = "Win64",
};
Updater* u = updater_create(&cfg);
updater_run(u, ProgressThunk, this);
const char** paths = nullptr;
int n = 0;
updater_mount_list(u, &paths, &n);
```

5. Mount **only** `mount_list` entries, preferring `patch_dir` over `base_dir`.
6. If `updater_needs_restart()` is set, a target file was locked; restart the process.
7. PC and mobile use the same flow. Native binaries come from the store/installer, not this updater.

Android: `src/android/jni.cpp` (`com.simpleupdater.Updater`).
iOS: `src/ios/UpdaterBridge.h` / `.mm`.
