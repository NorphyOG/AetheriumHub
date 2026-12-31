/**
 * Aetherium Hub — Opt-In Anonymous Error Report Collector (Cloudflare Worker)
 *
 * Accepts POST /report with sanitized JSON payloads from AetheriumHub v3.10.0+,
 * performs defense-in-depth PII stripping, and creates a labeled GitHub Issue
 * using the Worker secret `GITHUB_TOKEN` (never stored in the DLL or repo).
 */

const MAX_BODY_BYTES = 4096;

function sanitizeText(raw) {
  if (typeof raw !== "string") return "";
  return raw
    .replace(/[A-Za-z]:[\\/][Uu]sers[\\/][^\\/\s"'`]+/g, "<USER>")
    .replace(/[A-Za-z]:[\\/]/g, "<PATH>/")
    .replace(/[\x00-\x1F\x7F]/g, " ")
    .slice(0, 512)
    .trim();
}

function jsonResponse(body, status = 200) {
  return new Response(JSON.stringify(body), {
    status,
    headers: { "Content-Type": "application/json; charset=utf-8" },
  });
}

export default {
  async fetch(request, env) {
    const url = new URL(request.url);
    if (request.method === "GET" && url.pathname === "/health") {
      return jsonResponse({ ok: true, service: "aetheriumhub-error-collector" });
    }
    if (request.method !== "POST" || url.pathname !== "/report") {
      return jsonResponse({ error: "Not found" }, 404);
    }

    const contentType = (request.headers.get("content-type") || "").toLowerCase();
    if (!contentType.includes("application/json")) {
      return jsonResponse({ error: "Expected application/json" }, 415);
    }

    const rawBody = await request.text();
    if (rawBody.length === 0 || rawBody.length > MAX_BODY_BYTES) {
      return jsonResponse({ error: "Invalid payload size" }, 413);
    }

    let data;
    try {
      data = JSON.parse(rawBody);
    } catch {
      return jsonResponse({ error: "Invalid JSON" }, 400);
    }

    if (!data || data.piiStripped !== true || typeof data.pluginVersion !== "string") {
      return jsonResponse({ error: "Rejected unverified payload" }, 400);
    }

    const report = {
      pluginVersion: sanitizeText(data.pluginVersion).slice(0, 32),
      runtimeVersion: sanitizeText(String(data.runtimeVersion || "")).slice(0, 24),
      skseVersion: sanitizeText(String(data.skseVersion || "")).slice(0, 24),
      smfVersion: Number.isFinite(Number(data.smfVersion)) ? Number(data.smfVersion) : 0,
      modCount: Number.isFinite(Number(data.modCount)) ? Math.max(0, Math.floor(Number(data.modCount))) : 0,
      raceMenuHookActive: Boolean(data.raceMenuHookActive),
      category: sanitizeText(data.category || "unknown").slice(0, 64),
      message: sanitizeText(data.message || ""),
      piiStripped: true,
    };

    const repo = env.GITHUB_REPO || "NorphyOG/AetheriumHub";
    if (!env.GITHUB_TOKEN) {
      return jsonResponse({ ok: true, dryRun: true, message: "GITHUB_TOKEN not set" }, 200);
    }

    const title = `[Auto-Report] v${report.pluginVersion} (${report.category})`;
    const body = [
      "Opt-in anonymized error report submitted by Aetherium Hub (PII stripped client- and server-side).",
      "",
      "```json",
      JSON.stringify(report, null, 2),
      "```",
    ].join("\n");

    const ghRes = await fetch(`https://api.github.com/repos/${repo}/issues`, {
      method: "POST",
      headers: {
        Authorization: `Bearer ${env.GITHUB_TOKEN}`,
        Accept: "application/vnd.github+json",
        "Content-Type": "application/json",
        "User-Agent": "aetheriumhub-error-collector/1.0",
      },
      body: JSON.stringify({
        title,
        body,
        labels: ["auto-report"],
      }),
    });

    if (!ghRes.ok) {
      return jsonResponse({ error: "Upstream issue creation failed", status: ghRes.status }, 502);
    }

    return jsonResponse({ ok: true }, 201);
  },
};
