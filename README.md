# simple-updater

Binary diff updater for Unreal Engine game **content** (pak / IoStore / shaders).
The game process starts, `libupdater` applies patches into a writable overlay, then the game mounts those files. Runtime binaries (exe/dll/apk/ipa) are not patched.

Offline pack/apply, signed static CDN publish, HTTP resume, and the in-game C API are implemented.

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

```bash
./build/updater-pack keygen -o seed.key          # prints the public key
./build/updater-pack publish --cdn-root ./cdn --channel live --platform Win64 \
  --manifest v2.json --files-from /path/to/v2 --patch-src dist/patches/1.0.0__1.1.0 \
  --key seed.key

./build/updater-host --base-dir /path/to/v1 --patch-dir Saved/Paks \
  --cdn http://127.0.0.1:8000/live/Win64 --public-key <hex> --platform Win64
```

`inventory` ignores `*.exe`, `Binaries/`, `Saved/Logs/`, and other runtime/noise paths.
The base tree is never modified; new/changed files land in `--patch-dir`.

See `docs/PROTOCOL.md`, `docs/UE_PACKAGING.md`, and `docs/UE_INTEGRATION.md`.
