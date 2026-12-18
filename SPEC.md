# SPEC — Full rename to "DualBoot Engine Prime4 - EngineX / XDJ-RX3 / XDJ-XZ" + dual-os-switch 1.1.0

## Source request (PL)
Zmień nazwę projektu na "DualBoot Engine Prime4 - EngineX / XDJ-RX3 / XDJ-XZ" i zaktualizuj wtyczkę do 1.1.0 (wybór EngineX / XDJ-RX3 / XDJ-XZ). Dodatkowo: poprzednia nazwa projektu nie może występować nigdzie w kodzie — obowiązuje wyłącznie nowa nazwa.

## Goal A — full rename
No occurrence of the previous project name (any letter case) may remain in tracked files: code, scripts, docs, identifiers, file names or license. Required mappings:
- old `PRIME…`-prefixed environment variables → `DUALBOOT_*` (`DUALBOOT_MODEL`, `DUALBOOT_DEVICE`, `DUALBOOT_AUTOIP`, `DUALBOOT_MODEL_RESOLVE_ONLY`, mixer symbols).
- `scripts/build-dualboot-prime4.sh` (renamed from the old builder name).
- `scripts/shims/dualboot_mixer.h`; `dualboot_mixer_state`; mixer magic `"DBM1"`.
- `src/data/dualbootData.ts`.
- `target: "dualboot"` (helper allow-list, meta.json, docs, validation).
- Log prefixes `[dualboot*]`, package/localStorage keys `dualboot…`.
- Display name: `DualBoot Engine Prime4 - EngineX / XDJ-RX3 / XDJ-XZ`; short form `DualBoot Engine Prime4`.
- Remove the legacy 1.0.0 archive (old branding inside binaries) and the orphaned uploaded build log under `public/assets/`.
- No backward aliases for the old name (explicit user requirement).

## Goal B — dual-os-switch 1.1.0
1. `mod.json` version `1.1.0`; reproducible archive `dual-os-switch-1.1.0.tar.gz`, same layout as before.
2. `meta.json` may list models `rx3` (XDJ-RX3) and `xz` (XDJ-XZ); unknown ids/duplicates dropped, names sanitized.
3. `GET /status` adds `models`, `selectedModel`, `bootModel`.
4. `POST /action {"action":"start","model":"rx3|xz"}` validates against the advertised list, atomically writes `/run/enginex/rkb-model` (0644), then runs `enginex-rkb-switch start`; unknown model → 400.
5. `set_boot_mode` accepts `model`; persists `bootModel`; `claim_boot_prompt` returns models.
6. QML (Panel, Control Center tile, boot prompt) offers EngineX / XDJ-RX3 / XDJ-XZ.
7. `launch.sh` reads `/run/enginex/rkb-model` when `DUALBOOT_MODEL=auto`; explicit env wins.

## Acceptance criteria
- A case-insensitive recursive search for the previous project name over the worktree (excluding `.git/`) returns nothing.
- `cd mods/dual-os-switch/src/dual-os-switch && go vet ./... && go test -race ./...` exits 0.
- `./scripts/build-dual-os-switch.sh` exits 0; archive reports version `1.1.0`; rebuild hash identical.
- `sh tests/test-launch-model.sh` exits 0.
- `sh -n` / `bash -n` pass on all modified scripts.
