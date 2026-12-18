# PROGRESS

## Done
- [x] Rename project to "DualBoot Engine Prime4 - EngineX / XDJ-RX3 / XDJ-XZ"
- [x] Full identifier rename: `DUALBOOT_*` env vars, `build-dualboot-prime4.sh`, `dualboot_mixer.h`, `dualbootData.ts`, `target: "dualboot"`, log prefixes
- [x] dual-os-switch 1.1.0 (models rx3/xz, start{model}, bootModel, /run/enginex/rkb-model)
- [x] QML surfaces: Panel, Control Center menu, boot prompt (EngineX / XDJ-RX3 / XDJ-XZ)
- [x] Reproducible archive build script + archive
- [x] Removed legacy 1.0.0 archive and orphaned uploaded build log (old checkout paths)
- [x] Tests and docs updated

## Last Verification
- `go vet ./... && go test -race -count=1 ./...`: exit 0
- `./scripts/build-dual-os-switch.sh`: exit 0, version 1.1.0, 17 entries, rebuild hash identical (2a8a9c7b…0515a)
- Archive text and both ARM binaries: zero occurrences of the old name
- `sh tests/test-launch-model.sh`: exit 0 (9 checks)
- `sh -n` / `bash -n` on all modified scripts: exit 0
- Recursive case-insensitive search for the old name: only the `.git` worktree pointer path remains (repository directory name, outside tracked content)

## Next Atomic Step
None — task complete.

## Blockers
None
