# CDN protocol

Static files only. Serve `{cdn_root}` with nginx, S3, or CloudFront.

```
{cdn}/{channel}/{platform}/
  latest.json
  versions/{version}/manifest.json
  files/{blake3[0:2]}/{blake3}
  patches/{from}__{to}/patch.json
  patches/{from}__{to}/deltas/{index}.hdiff
```

`latest.json`, `manifest.json`, and `patch.json` carry an Ed25519 `sig` over the canonical JSON **without** the `sig` field (object keys sorted, compact dump).

File bytes are addressed by BLAKE3-256. The client never trusts the CDN except through those hashes and signatures.

Platform names: `Win64` `Linux` `Mac` `Android` `IOS`.
