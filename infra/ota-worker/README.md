# Private OTA channel (wave 10a code, not deployed)

R2 bucket `lab-eink-ota` behind a Worker. Routes (GET only, bearer token required): `/manifest.json`, `/manifest.sig`, `/fw/<name>.bin` (Range supported for resume). Everything else is 404, no listing. The Worker stores only the SHA-256 of the token (`OTA_TOKEN_SHA256`). Firmware verifies an ECDSA P-256 signature over the exact manifest bytes, so a stolen token cannot push a bad image.

Tool choice: this directory has `wrangler.toml`, so use **wrangler** here (owner rule: `cf` CLI only when the project has no Wrangler config).

Test (no network): `cd infra/ota-worker && npm test`

## Deploy (wave 10b, owner approval first; do not run before)
1. `sh hq/ota_keygen.sh` (key to `~/.config/lab-eink-reader/ota-signing.pem`, public key into `main/ota_vi/ota_pubkey.h`), then `sh hq/build.sh` so the image carries the key.
2. `cd infra/ota-worker && npx wrangler r2 bucket create lab-eink-ota`
3. Make a token: `openssl rand -hex 32` (keep it, never commit). Store its hash only: `printf %s "<token>" | shasum -a 256 | cut -d' ' -f1 | npx wrangler secret put OTA_TOKEN_SHA256`
4. `npx wrangler deploy`. The account has no workers.dev subdomain, so the Worker is served only on the custom domain `https://ota-eink.cuongn.com` (wrangler.toml `routes`, DNS + certificate created by wrangler).
5. Publish: `sh hq/ota_publish.sh --notes "Nội dung; ngăn bằng dấu chấm phẩy"` then re-run with `--yes` (uploads image, manifest, signature with `wrangler r2 object put --remote`).
6. On the TF card write `/.readpico/ota.txt` with two lines `url=https://ota-eink.cuongn.com` and `token=<token>`; on the device: Cài đặt > Cập nhật hệ thống > Nhập kênh (the file is deleted after import).
