# CLAUDE.md

## What this repo is
RNET Bridge: an Olimex ESP32-POE-ISO + MOD-RS232 device that plugs into a Russound RNET controller's RS-232 port (target:
CAA6.6). It exposes the controller over a WebSocket/JSON API, alongside a Home Assistant custom integration
(`rnet_bridge`) that turns each zone into a media player plus tone/config entities.

## Where truth lives

| Question | Authority |
|---|---|
| What does it do today? | Code and tests |
| What is the firmware/integration API? | `docs/protocol.md` (a contract) |
| How does the real hardware behave? | `docs/rnet-notes.md`, then `docs/reference/russound-rnet-protocol.md` with its errata |
| How is it wired? | `docs/hardware.md` |
| Why was it done this way? | `docs/adr/` |
| What do the words mean? | `GLOSSARY.md` |
| What comes next? | GitHub issues |

If the code and the API contract disagree, that is a bug, and neither wins automatically: find out which one is wrong.

## How work flows
- **Every PR is based on one or more issues and closes them.** Work on a branch needs no new issue while it stays within
  the scope of an issue already being worked. For a tiny change with no issue, open a short one yourself.
- New work goes through `/grill-with-docs`, then `/to-spec` and `/to-tickets` if it is large, then `/implement` (one
  issue) or `/implement-spec` (a parent issue with sub-issues), then the PR. Raw bug reports and requests go through
  `/triage`.
- A "spec" is a GitHub issue written by `/to-spec`, never a file in the repo.
- Build only what the issue asks for. An issue labelled `idea` is parked: work on it only once it is `planned`.

## Layout
- `firmware/` — PlatformIO, Arduino framework, board `esp32-poe-iso`
  - `lib/rnet/` — pure C++ protocol code (codec, messages, engine, zone model). **No Arduino headers here.**
  - `lib/bridge/` — pure C++ network-side logic (API JSON, network fallback policy). Also no Arduino headers.
- `custom_components/rnet_bridge/` — HA integration (Python, asyncio)
- `hardware/enclosure/` — 3D-printable case (OpenSCAD) and viewer `manifest.json`; see its README
- `tools/` — `fake_bridge.py` (simulated bridge), `rnet_cli.py` (terminal client), `soak_monitor.py`
- `tests/` — pytest for the integration
- `docs/reference/` — Russound's protocol PDF (it contains errors) and its Markdown transcription, with errata callouts
  (Appendix A)

## Commands
What CI runs. For flashing, the serial monitor and Windows setup, see `docs/dev-setup.md`. On Windows, `pytest` runs only
in Docker, with the commands given there.

```bash
# Firmware
cd firmware
pio test -e native                   # host unit tests
pio run -e esp32                     # device firmware
pio run -e esp32-console             # bring-up console (src/console/)

# Integration
pytest tests/
ruff check . && ruff format --check .
mypy custom_components/rnet_bridge tools
# HACS and hassfest validation run only in GitHub Actions (validate.yml); check them after pushing
```

`platformio.ini` also has `esp32-ledtest`, the status LED and user button test (`src/ledtest/`). CI doesn't build it.
`python tools/fake_bridge.py --port 8080` stands in for a bridge when there is no hardware.

## Golden rules
1. **`docs/protocol.md` is a contract.** Any change to the WebSocket/HTTP API updates the firmware, the
   integration, `fake_bridge.py`, and the doc in the same change. Breaking changes bump `proto`.
2. **Trust hardware over the PDF.** The Russound PDF has known errors, marked in the transcription. Hardware-verified facts
   go in `docs/rnet-notes.md`. `firmware/test/vectors.h` is the original of the test vectors: never change one to make code
   pass. Fix the code.
3. **Don't guess an unresolved protocol detail.** Make it a single named constant, and ask the human to verify it on
   hardware. Claude cannot reach the device.
4. **Firmware stays config-free** apart from network settings. Zone and source names and enablement live only in the HA integration.
5. **Never block in the firmware main loop.** No `delay()` in protocol paths. State machines plus `millis()`.
6. **The integration does no optimistic state.** Entities reflect `zone_state` pushed by the bridge.
7. **Keep the repo HACS-valid at all times**, so it installs as a custom repository:
   - `custom_components/` holds exactly one folder, `rnet_bridge/`, with every file the integration needs at runtime.
   - `manifest.json` has at least `domain`, `name`, `codeowners`, `documentation`, `issue_tracker` and `version`, ordered
     `domain`, `name`, then alphabetically. `requirements` stays empty (ADR 0005).
   - `hacs.json` is at the repo root. Its `homeassistant` is the oldest release CI tests (`integration-minimum`).
   - `brand/icon.png` (256×256) and `brand/icon@2x.png` (512×512) are inside the integration folder. They are original
     artwork: never use Russound's logo or trademarks.
   - The GitHub repo is public with a description and topics, a README with HACS install steps, and a `LICENSE`.
   - A version bump changes `manifest.json` `version` and `kFirmwareVersion` in `firmware/include/config.h` together, and
     the release tag matches them exactly (`v0.1.0` ↔ `0.1.0`).
   - A release is a published GitHub Release, not just a tag, made once HACS and hassfest validation pass. Its notes state
     the API `proto` version. `release.yml` attaches the files.
8. API zone/source numbers are **1-based**. RNET wire values are **0-based**. Convert only at the firmware's message layer.

## Conventions
- C++: C++17, `snake_case` files, classes `PascalCase`, no exceptions, avoid heap allocation in the RX/TX path,
  fixed-size buffers with bounds checks. Every protocol builder/parser gets a native unit test.
- Python: follow Home Assistant developer guidelines — fully async, type hints everywhere, `has_entity_name`,
  translated entity names and errors, `entity_category` for config/diagnostic entities, no blocking I/O.
  Ruff for lint/format. Aim for the practices of Home Assistant's "silver" quality scale.
- Record a decision in `docs/adr/` when it is hard to reverse, surprising without context, and a real trade-off. When such
  a decision changes, update its ADR or supersede it. A smaller reason goes in a comment beside the code it explains.
- Small, focused commits. Conventional commit prefixes (`feat(firmware):`, `fix(integration):`, `docs:`, `test:`).

## Git workflow (mandatory)
- **Never commit to, push to, merge into, or rebase `main` directly.** All changes reach `main` only through a pull request.
- **Before starting any new work, create a new branch from an up-to-date `main`.** Check `git branch --show-current` first.
  If you are on `main`, run `git switch main && git pull && git switch -c <branch>` before editing anything.
- **One branch per major piece of work.** Group related changes on a single branch instead of making many tiny branches.
  A branch covers one issue, or a parent issue with its sub-issues.
  - Branch names: `<type>/<short-description>`, e.g. `feat/status-led`, `fix/ack-handshake`, `docs/rnet-notes`.
  - Small follow-ups that belong to work still open on an existing branch go on that branch, not a new one.
- When the work is ready, push the branch and open a PR to `main` (`gh pr create`). The PR description includes:
  a summary, the issues it closes (`Closes #12`, one keyword per issue), test results, and any hardware verification still
  required from the human.
- Never merge your own PR, force-push to `main`, or delete `main`'s history. The human reviews and merges.
- If you notice uncommitted changes on `main`, stop and ask the human how to handle them. Don't commit them there.

## Hardware notes
Read `docs/hardware.md` before touching pins, the UART, Ethernet or the cable. The traps:
- Ethernet owns GPIO12, 17, 18, 19, 21, 22, 23, 25, 26 and 27, and GPIO16 isn't available. UART1 is GPIO4 (TX) and GPIO36
  (RX, input-only).
- The cable to the controller must be a male-to-male **null-modem** one.
- The controller's port supports one client only.

## Agent skills

### Issue tracker

Issues live in GitHub Issues on `sirmeili/rnet-bridge`, through the `gh` CLI. See `docs/agents/issue-tracker.md`.

### Triage labels

The five default labels (`needs-triage`, `needs-info`, `ready-for-agent`, `ready-for-human`, `wontfix`), plus `planned` and `idea`. Triage skips `idea`. See `docs/agents/triage-labels.md`.

### Domain docs

Single-context: `GLOSSARY.md` and `docs/adr/` at the repo root. See `docs/agents/domain.md`.

### Pre-PR checks

Once per PR, after the test, lint and build commands in "Commands" pass and before opening the PR, run the `meiskills-agentic-engineering:test-integrity` and `meiskills-agentic-engineering:red-check` skills with `gate`. Under `/implement-spec`, run them once on the integration branch, never per ticket. If one fails, fix the test, or report each failure to the user before opening the PR.

- Mutation testing: see `docs/agents/mutation-testing.md`
