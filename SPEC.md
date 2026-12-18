# SPEC — Rename to "DualBoot Engine Prime4 - EngineX / XDJ-RX3 / XDJ-XZ" + dual-os-switch 1.1.0

## Source request (PL)
Zmień nazwę projektu na "DualBoot Engine Prime4 - EngineX / XDJ-RX3 / XDJ-XZ" i zaktualizuj wtyczkę dual-os-switch-1.0.0 do wersji 1.1.0, aby wspierała wybór między EngineX / XDJ-RX3 / XDJ-XZ.

## Goal A — project rename
- Display name: `DualBoot Engine Prime4 - EngineX / XDJ-RX3 / XDJ-XZ`.
- Short form where space is limited (QML tiles, meta.json name ≤ 48 runes, log prefixes): `DualBoot Engine Prime4`.
- npm package slug: `dualboot-engine-prime4`.
- Scope: user-facing text only (README, TUTORIAL, docs/, index.html, metadata.json, package.json name, src/App.tsx, server.ts log line, deploy/ + scripts/device meta.json names and installer messages).
- Out of scope (compatibility): env vars `PRIMEBOX_*`, file names (`build-primebox.sh`, `primebox_mixer.h`), meta.json `target: "primebox"`, on-deck paths, upstream attribution in LICENSE/NOTICE, the captured log under public/assets/aistudio.

## Goal B — dual-os-switch 1.1.0
Functional requirements:
1. `mod.json` version `1.1.0`; archive `dual-os-switch-1.1.0.tar.gz` with the same layout as 1.0.0 (bin/, src/, QML, start.sh, mod.json, README, MAINTAINING, LICENSE).
2. `meta.json` may list models: `"models":[{"id":"rx3","name":"XDJ-RX3"},{"id":"xz","name":"XDJ-XZ"}]`. Allowed ids: `rx3`, `xz`. Unknown ids are dropped; duplicates removed; names sanitized like `name`.
3. `GET /status` adds `models` (array), `selectedModel` (string, "" if none) and `bootModel`.
4. `POST /action {"action":"start","model":"rx3|xz"}` validates the model against the advertised list, atomically writes `/run/enginex/rkb-model` (0644, content = id + newline), then runs `enginex-rkb-switch start`. An unknown model returns 400. Omitting `model` keeps 1.0.0 behaviour (no file written, the runtime decides).
5. `set_boot_mode` accepts an optional `model`; `bootMode=runtime` + `bootModel` boots that model. The value persists in config.json.
6. `claim_boot_prompt` response adds `models`, so the boot prompt can offer EngineX / XDJ-RX3 / XDJ-XZ.
7. QML: Panel, the Control Center tile and the boot prompt show one button per model plus EngineX. A runtime without `models` behaves exactly like 1.0.0.
8. Backward compatible: a 1.0.0 client and 1.0.0 meta.json work unchanged.

Runtime side:
9. `launch.sh` reads `/run/enginex/rkb-model` (regular non-symlink file, value `rx3|xz`) when `PRIMEBOX_MODEL=auto`; the env var still wins when set explicitly.
10. `meta.json` in scripts/device/enginex-rkb and deploy/prime4-enginex/rkb advertises both models.

## Acceptance criteria
- `cd mods/dual-os-switch/src/dual-os-switch && go vet ./... && go test -race ./...` exits 0, with tests covering requirements 2–6 and 8.
- `GOOS=linux GOARCH=arm GOARM=7 CGO_ENABLED=0` and `GOARCH=arm64` builds exit 0 and produce static ELF binaries.
- `scripts/build-dual-os-switch.sh` produces `dual-os-switch-1.1.0.tar.gz`; `tar -tzf` lists the 12 entries; `mod.json` inside reports `1.1.0`.
- `sh -n` passes on all modified shell scripts.
- `grep -rn 'PrimeBox Workbench' index.html metadata.json src server.ts` returns nothing.
