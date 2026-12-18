# Dual Boot Switch (`dual-os-switch` 1.1.0)

Official EngineX OS Mod (`#482`) for switching between **EngineX OS** and a user-installed alternate DJ runtime (for example, one set up independently by following the **DualBoot Engine Prime4** project) from **Control Center**, the **Web Console**, or an optional **boot-time choice**, with strict contract validation and automatic fallback to EngineX OS.

Version **1.1.0** adds **player-model selection**: when the installed runtime advertises several emulated players (for example **XDJ-RX3** and **XDJ-XZ**), every switch surface offers one entry per model, so the deck boots the runtime in the mode you picked.

> **Strict boundary:** This Mod ships **no** third-party firmware, vendor binaries, patched executables, decryption tools, or keys. It only validates and launches a runtime that you installed yourself under `/data/enginex/rkb/`.

## What It Provides

- **Control Center tile (`DayModeEnable.qml`):** Adds a **Dual Boot** tile beside **Day Mode** in Control Center. Tapping it opens an in-place menu with **EngineX** plus one entry per player model offered by the runtime (**XDJ-RX3**, **XDJ-XZ**, …) and a confirmation prompt before stopping Engine playback and launching the alternate runtime.
- **Web Console control (`/api/rkb-switch`):** While this Mod is enabled (or an alternate runtime is active), shows a **Dual OS Switch** row in the Web Console System card to switch, configure the boot choice, or **Return to Engine OS** over LAN while the alternate runtime owns the deck screen.
- **Optional boot-time choice:** Off by default (`EngineX`). Optionally select:
  - **`Ask at boot (10s)`**: shows a once-per-boot 10-second prompt when EngineX starts, offering **EngineX OS** and every advertised player model; it defaults safely back to EngineX OS if untouched.
  - **`Boot alternate`**: launches the validated runtime once per boot after a 5-second cancellable grace delay, guarded by a per-boot tmpfs marker so a crash or exit never boot-loops. The remembered **boot model** (`bootModel`) is applied when the runtime still offers it.
- **Guaranteed return & recovery:** Uses `enginex-rkb.service` (`Restart=no`, `OnFailure=engine.service`, `ExecStopPost=-/usr/local/bin/enginex-rkb-switch cleanup`) and bounded `stop.sh` execution (8 s timeout) so any crash, validation failure, clean exit, or power cycle returns the deck cleanly to EngineX OS without touching bootloader, kernel, `sshd`, or `connman`.
- **Clean disable:** Disabling or uninstalling this Mod stops the loopback helper (`127.0.0.1:17847`), removes the QML overlays, and hides the Web Console row — leaving no trace.

## Runtime Contract (`/data/enginex/rkb/`)

Place your own runtime entry points in a root-owned, non-symlink, non-group/world-writable directory `/data/enginex/rkb` (`chmod 0755`, `chown 0:0`):

| File | Required | Permissions / Rules | Purpose |
| --- | --- | --- | --- |
| `/data/enginex/rkb/launch.sh` | **Yes** | `0755`, root-owned, regular file, **not a symlink** | Foreground launcher `exec`'d by `enginex-rkb-switch run` inside `enginex-rkb.service`. Must stay in the foreground for the session and exit cleanly on `SIGTERM` or a hardware exit shortcut. |
| `/data/enginex/rkb/stop.sh` | Optional | `0755`, root-owned, regular file, **not a symlink** | Best-effort pre-stop cleanup hook invoked by `enginex-rkb-switch stop` with a bounded 8 s timeout (`SIGTERM` -> `SIGKILL`) before `systemctl stop enginex-rkb.service`. |
| `/data/enginex/rkb/meta.json` | Optional | `0644`, regular file, `<= 4096 B` | Display metadata: `{"target":"dualboot"\|"cdj3000"\|"xdj-az"\|"xdj-rx3"\|"rkb","name":"Display Name","models":[{"id":"rx3","name":"XDJ-RX3"},{"id":"xz","name":"XDJ-XZ"}]}`. Unknown targets normalize to `"rkb"`; display names are sanitized and truncated at 48 UTF-8 characters. `models` is optional (1.1.0+); ids `rx3` and `xz` are accepted, unknown ids and duplicates are dropped. |
| `/data/enginex/rkb/profile` | Optional | `0644`, `KEY=VALUE` lines | Optional `EnvironmentFile` loaded by `enginex-rkb.service`. Cannot override `PATH`, unit names, runtime paths, or `ENGINEX_RKB_MANAGED=1`. |

### Player model selection (`/run/enginex/rkb-model`)

When you pick a model, `dual-os-helper` atomically writes the chosen id (`rx3` or `xz`, one line, `0644`) to `/run/enginex/rkb-model` (tmpfs, cleared on reboot) immediately before it calls `enginex-rkb-switch start`. The runtime's own `launch.sh` reads that file (the **DualBoot Engine Prime4** launcher does so when `DUALBOOT_MODEL=auto`) and boots the matching player mode. No file is written when a runtime advertises no models, so 1.0.0-style runtimes keep their old behaviour. `enginex-rkb-switch stop` never touches the file; the helper removes it after a stop or a failed start.

When supervised by `enginex-rkb.service`, `ENGINEX_RKB_MANAGED=1` is exported: keep `stream-sync.service` running so Web Console **Return to Engine OS** remains available, and let `enginex-rkb.service` handle restoring `engine.service` on exit.

## Changelog

- **1.1.0** — player-model selection (`models` in `meta.json`, `{"action":"start","model":"rx3"|"xz"}`, `bootModel` in `config.json`, `/run/enginex/rkb-model` handoff); Control Center menu, Mod Hub panel and boot prompt list EngineX plus every advertised model; project renamed to **DualBoot Engine Prime4 – EngineX / XDJ-RX3 / XDJ-XZ**.
- **1.0.0** — initial public Mod.

## Known Issues

These open problems apply to running alternate Pioneer-style DJ runtimes on Engine OS hardware and are **not** solved by this switcher Mod:

- **Audio A/B dual-layer output routing is unresolved:** On dual-layer players (such as SC5000 / SC6000), cleanly separating and routing Layer A and Layer B stereo outputs alongside rate negotiation (`44.1 kHz` vs `96 kHz`) remains unfinished; real-deck multi-channel playback quality and click-free transitions still need hardware work.
- **Display cadence and panel refresh mismatch:** Some deck panels expose a fixed ~59.34 Hz refresh mode rather than 60.00 Hz, and scrolling waveforms can look choppy or drop frames (>22 ms intervals) depending on thread count, zoom level, and display pacing; smooth physical playback has not yet been confirmed.
- **Thermal and CPU governor behavior:** Sustained alternate-runtime sessions can run hot (~77–81 °C reported during testing), especially if the CPU governor is forced to `performance`. Dynamic-clock and thread-count tuning remain unverified under long cooled runs.
- **Storage, USB/SD hotplug, and database limits:** Depending on the runtime you install, media drives may need to be attached before launch, may be mounted read-only with temporary RAM databases, and hotplug/library write-back behavior is not uniformly verified across runtimes.
- **Pro DJ Link and encrypted Link unverified:** Peer discovery, remote track loading over Ethernet, and encrypted Pro DJ Link sessions between an alternate runtime and other players have not been proven on real hardware.
- **Hardware return shortcut and physical recovery unverified:** Returning via a physical button combination (such as holding `SHIFT + VIEW`) can fail to match live runtime state during playback; always keep Web Console `:8080` (**Return to Engine OS**) or SSH access available, and note that rebooting/power-cycling always boots back into EngineX OS (unless `Boot alternate` is enabled, in which case one crash/exit falls back to EngineX without looping).
- **Playback stops on switch (no live track handoff yet):** Switching stops `engine.service` before starting the alternate runtime so display, audio, and control-surface devices are released cleanly. Seamless audio continuity and automatic track/position resume are not implemented yet (see `MAINTAINING.md` for how an optional future handoff file can be added).
- **Per-board coverage:** Most switching verification so far has targeted single-player `JP07` (SC5000) in sandbox and early hardware trials; all-in-one boards (such as PRIME GO, PRIME 4, SC LIVE 4) require board-specific runtime setup and testing.

## Maintainer Handoff

See [`MAINTAINING.md`](./MAINTAINING.md) for the full architecture, contract details, test commands (unit, hermetic guard, chroot, real-Engine `JP07` sandbox, and real deck), and starting points for contributors and maintainers (including `@Djpd66`).
