# lab-eink-site

Intro + Web Serial installer at https://eink.cuongn.com (wave 15). Open without password since 09/12/2026 (`SITE_PUBLIC = "1"` in wrangler.toml); set "0" and redeploy to require the password again.

- Build the files: `sh hq/build.sh` then `python3 hq/site_build.py` (writes `build/site/`).
- Deploy: `cd infra/site-worker && npx -y wrangler@4 deploy` (uploads `build/site/` as static assets).
- Password: `~/.config/lab-eink-reader/site.txt` (mode 600, never commit or print). Secret `SITE_PASS_SHA256` = sha256 of the password:
  `sed -n 's/^password=//p' ~/.config/lab-eink-reader/site.txt | tr -d '\n' | shasum -a 256 | cut -d' ' -f1 | npx -y wrangler@4 secret put SITE_PASS_SHA256`
- Test: `npm test`.
