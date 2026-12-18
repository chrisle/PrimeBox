# PLAN

## Layout
- `mods/dual-os-switch/` — mod sources (binaries rebuilt, not committed).
  - `src/dual-os-switch/{main.go,feature.go,models.go,feature_test.go,go.mod}`
  - `Panel.qml`, `DayModeEnable.qml`, `HardwareCheck.qml`, `start.sh`, `mod.json`, `README.md`, `MAINTAINING.md`, `LICENSE`
- `scripts/build-dual-os-switch.sh` — static armv7/arm64 cross-build + deterministic tarball.
- `scripts/build-dualboot-prime4.sh` — main Ubuntu builder.
- `scripts/shims/dualboot_mixer.h` — shared mixer header.
- `src/data/dualbootData.ts` — workbench data.
- `dual-os-switch-1.1.0.tar.gz` — release artifact at repo root.
- Runtime: `scripts/device/enginex-rkb/{launch.sh,meta.json}`, `deploy/prime4-enginex/rkb/{launch.sh,meta.json}`.

## Dependencies
Go stdlib only. No new npm/Go modules.

## Commands
- Unit: `cd mods/dual-os-switch/src/dual-os-switch && go vet ./... && go test -race -count=1 ./...`
- Mod build: `./scripts/build-dual-os-switch.sh`
- Runtime smoke: `sh tests/test-launch-model.sh`
- Shell syntax: `sh -n scripts/device/enginex-rkb/launch.sh`; `bash -n scripts/build-dualboot-prime4.sh scripts/build-enginex-prime4.sh`
- Rename check: recursive case-insensitive search for the previous project name over the worktree, excluding `.git/`.
