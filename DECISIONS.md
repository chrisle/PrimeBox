# DECISIONS

1. **Rename covers user-facing text only.** `PRIMEBOX_*` env vars, script file names, meta.json `target: "primebox"` and on-deck paths stay as they are. Renaming them would break existing deck installs and the 1.0.0 helper's target allow-list. Rationale: lowest risk, still fully visible to users.
2. **Upstream attribution kept.** LICENSE/NOTICE lines crediting "PrimeBox contributors" stay, because the MIT license requires the notice. New name added as the project name.
3. **Model selection via tmpfs file `/run/enginex/rkb-model`.** The core `enginex-rkb-switch` and `enginex-rkb.service` live on the read-only EngineX rootfs, and the mod cannot change them. A tmpfs file read by our own `launch.sh` passes the choice without touching core. It is cleared on reboot, so a power cycle never sticks to a stale choice beyond `bootModel`.
4. **Model ids `rx3` and `xz`** match the existing `PRIMEBOX_MODEL` values in launch.sh/usb-watch.sh/fix-dev.sh.
5. **Short display name `DualBoot Engine Prime4`** where the helper truncates at 48 runes or tiles are narrow.
6. **Mod sources tracked under `mods/dual-os-switch/`, binaries not tracked.** Binaries are rebuilt reproducibly by `scripts/build-dual-os-switch.sh` and shipped only inside the tarball.
7. **1.0.0 archive kept** for rollback; 1.1.0 added beside it.
