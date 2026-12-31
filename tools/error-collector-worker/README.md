# Aetherium Hub — Anonymous Error Collector (Cloudflare Worker)

Optional, zero-cost HTTPS collector for **opt-in** anonymized error reports from `Aetherium Hub v3.10.0+`.

- Accepts `POST /report` (max 4 KB JSON, requires `piiStripped: true`).
- Strips Windows usernames and drive prefixes server-side as defense-in-depth.
- Opens a labeled `auto-report` GitHub Issue on `NorphyOG/AetheriumHub` using a Worker secret (`GITHUB_TOKEN` — never stored in the DLL or repository).
- Returns `200 OK` dry-run response if `GITHUB_TOKEN` is not configured yet.

## Deploy (3 commands)

```bash
cd tools/error-collector-worker
npx wrangler login
npx wrangler secret put GITHUB_TOKEN   # Fine-grained PAT with Issues: Read & write on NorphyOG/AetheriumHub
npx wrangler deploy
```

## Enable in `AetheriumHub.ini`

Once deployed, set your Worker URL in `Data/SKSE/Plugins/AetheriumHub.ini`:

```ini
[Diagnostics]
SendAnonymousErrorReports = true
ErrorReportEndpoint = https://aetheriumhub-error-collector.<your-subdomain>.workers.dev/report
```

Players remain **opted out (`false`) by default** unless they explicitly enable error reporting in `F1 → Theme & Hook` or `AetheriumHub.ini`.
