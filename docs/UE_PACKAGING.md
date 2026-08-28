# Unreal packaging for small binary deltas

- Keep Pak / IoStore **order stable** (`PakOrder`, IoStore ordering). Reordering a pak makes the delta almost as large as the file.
- Split frequently changing content into its own pakchunk.
- Ship a small boot pak with the patcher UI. Everything else is overlay content.
- Shader bytecode changes often; keep it in separate files when you can.
- Runtime binaries (`*.exe`, `Binaries/`) are ignored by `updater-pack inventory`. Update those through the store or installer.
- Consoles are out of scope; use the platform patch pipeline.
