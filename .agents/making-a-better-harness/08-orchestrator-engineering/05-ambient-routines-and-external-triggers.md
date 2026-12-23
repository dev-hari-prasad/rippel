# 08.5 — Ambient Routines, CI Triggers & Remote Steering

Aside's developer stories highlight two workflows beyond interactive chat: **scheduled Routines** (e.g., checking rollout dashboards every 30 min) and **remote triggers** (driving an always-on Mac mini browser from Discord/Slack/CI).

---

## 1. Scheduled Browser Routines (Low-Noise Monitoring)

Because `orchestrator/` is a persistent daemon decoupled from `agent-ui/`, adding a lightweight cron/interval runner unlocks:
- **Post-deploy rollout watch:** Open Datadog/Sentry/Grafana in a silent `1440x900` Ripple Container every 15–30 min, check error-rate thresholds via `Ripplewright`, and **stay silent unless a threshold trips**.
- **Long CI watcher:** Watch a slow GitHub Actions run, extract the first failing step + diff against the last green run, and prepare a PR comment draft awaiting user review.
- **Docs / Staging smoke test:** Run a saved `SKILL.md` QA script on `staging` after every deploy and attach screenshots to a local report.

---

## 2. External Event Triggers (Webhooks & Messaging Bridges)

- **GitHub / Linear Webhook Listener (Local or Tailscale):** Incoming failed-CI webhook wakes a background `orchestrator/` thread, opens the PR's checks tab in Ripple Browser, collects evidence, and surfaces a ready-to-review diagnosis card in `agent-ui/`.
- **Messaging Bridge (Slack / Discord / Telegram):** Allow optional remote steering (e.g., approving a `Final confirm` gate or triggering a Routine from mobile while your desktop Ripple Browser keeps your real signed-in sessions warm — just like the Aside Mac mini Discord setup).
- **Security rule for remote triggers:** Never expose `orchestrator/` on public `0.0.0.0` without authentication; bind to `127.0.0.1` / Tailscale and keep Tier-3 destructive actions gated by signed approval tokens.
