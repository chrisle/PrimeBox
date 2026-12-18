# PLAN

## Layout
- `mods/dual-os-switch/` — mod sources (imported from 1.0.0 archive, binaries excluded from git).
  - `src/dual-os-switch/{main.go,feature.go,models.go,feature_test.go,go.mod}`
  - `Panel.qml`, `DayModeEnable.qml`, `HardwareCheck.qml`, `start.sh`, `mod.json`, `README.md`, `MAINTAINING.md`, `LICENSE`
- `scripts/build-dual-os-switch.sh` — cross-compiles armv7 + arm64 (CGO_ENABLED=0, -trimpath, -ldflags=-s -w) and packs a deterministic tarball (sorted, mtime 0, owner 0:0, gzip -n).
- `dual-os-switch-1.1.0.tar.gz` — built artifact at repo root (tracked, like 1.0.0).
- Runtime: `scripts/device/enginex-rkb/{launch.sh,meta.json}`, `deploy/prime4-enginex/rkb/{launch.sh,meta.json}`.

## Dependencies
Go stdlib only. No new npm/Go modules.

## Commands
- Unit: `cd mods/dual-os-switch/src/dual-os-switch && go vet ./... && go test -race -count=1 ./...`
- Build mod: `./scripts/build-dual-os-switch.sh`
- Shell syntax: `sh -n scripts/device/enginex-rkb/launch.sh deploy/prime4-enginex/rkb/launch.sh scripts/build-dual-os-switch.sh`
- Archive check: `tar -tzf dual-os-switch-1.1.0.tar.gz && tar -xOzf dual-os-switch-1.1.0.tar.gz mod.json`
