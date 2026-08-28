# simple-updater

Binary diff updater for Unreal Engine game **content** (pak / IoStore / shaders).
The game process starts, `libupdater` applies patches into a writable overlay, then the game mounts those files. Runtime binaries (exe/dll/apk/ipa) are not patched.

Offline pack/apply (Phases 1–4) is implemented. CDN/HTTP, signing, and the in-game C API are next.

## Build

```bash
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

## Pack a content patch

```bash
./build/updater-pack inventory /path/to/v1 -o v1.json --version 1.0.0 --platform Win64
./build/updater-pack inventory /path/to/v2 -o v2.json --version 1.1.0 --platform Win64

./build/updater-pack diff \
  --old-dir /path/to/v1 --new-dir /path/to/v2 \
  --old-manifest v1.json --new-manifest v2.json \
  --out-dir dist/patches/1.0.0__1.1.0

./build/updater-pack apply \
  --base-dir /path/to/v1 \
  --patch-dir /path/to/Saved/Paks \
  --patch-src dist/patches/1.0.0__1.1.0

./build/updater-pack verify /path/to/Saved/Paks \
  --manifest v2.json --base-dir /path/to/v1
```

`inventory` ignores `*.exe`, `Binaries/`, `Saved/Logs/`, and other runtime/noise paths.
The base tree is never modified; new/changed files land in `--patch-dir`.
