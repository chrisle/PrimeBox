# DECISIONS

1. **Hard break, no aliases.** Per the user, the previous project name must not appear in code at all, so the old environment-variable prefix, script/file names, `meta.json` target value and QML/helper strings are renamed with no fallback. Installs created before this change must use `DUALBOOT_*` variables and `target: "dualboot"`; the 1.0.0 archive is removed and 1.1.0 replaces it.
2. **`target: "dualboot"`** is added to the helper's allow-list (unknown targets still normalize to `rkb`). The runtime name comes from `meta.json`, so the UI shows "DualBoot Engine Prime4".
3. **Env names:** `DUALBOOT_MODEL`, `DUALBOOT_DEVICE`, `DUALBOOT_AUTOIP`, `DUALBOOT_MODEL_RESOLVE_ONLY`; mixer C symbols `dualboot_mixer_*` and magic `"DBM1"` (both sides are built together, so the format change is atomic).
4. **File renames:** the builder is now `scripts/build-dualboot-prime4.sh`, the mixer header `scripts/shims/dualboot_mixer.h`, and the workbench data module `src/data/dualbootData.ts`.
5. **Model selection via tmpfs file `/run/enginex/rkb-model`** (unchanged design): the read-only EngineX core cannot be modified, so the choice is handed to our own `launch.sh`, which boots `/data/rbx3-run` (RX3) or `/data/xz-run` (XZ).
6. **Attribution:** the LICENSE copyright holder is now "DualBoot Engine Prime4 contributors"; upstream provenance remains in git history.
7. **Obsolete artifacts removed:** the 1.0.0 mod archive and an orphaned uploaded build log that referenced the old checkout path. Nothing linked to them.
