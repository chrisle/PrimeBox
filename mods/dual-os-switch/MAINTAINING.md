# Maintaining `dual-os-switch`

This guide is for maintainers taking over the **Dual OS Switch** official Mod (starting with `@Djpd66` from issue `#482`). It documents the architecture, strict boundaries, runtime contract, test workflows, known issues, and the best places to start contributing.

## 1. Boundary Rules (Must Always Hold)

1. **No proprietary vendor material:** Never commit third-party firmware images, vendor binaries, patched executables, firmware decryption tools, or cryptographic keys to EngineX OS or this Mod.
2. **Respect upstream licenses:** External projects without a license file (such as [PrimeBox](https://github.com/chrisle/PrimeBox)) may be linked as references for users, but **never** copy code from them into this repository.
3. **Never alter boot partitions or critical services:** Never modify `/boot`, the kernel, device trees, `sshd.service`, `connman.service`, or `multi-user.target.wants/` to enable an alternate OS at boot. Power loss must always leave the deck bootable into EngineX OS.
4. **No Python on the deck:** Engine OS ships no Python interpreter (`#208`). The Mod helper must remain a static Go binary (`CGO_ENABLED=0`, `armv7` + `arm64`) started by BusyBox-compatible `start.sh`.

## 2. Architecture

```text
  Control Center Tile (DayModeEnable.qml)   Boot Prompt (HardwareCheck.qml)   Mod Hub (Panel.qml)
                     \                              |                              /
                      +--------------> http://127.0.0.1:17847 <-------------------+
                                       (dual-os-helper, static Go)
                                            ^               |
            Web Console (:8080)             |               | validates & execs
            GET/POST /api/rkb-switch -------+               v
            (pkg/webui/rkb_switch.go;         /usr/local/bin/enginex-rkb-switch
             hidden when Mod disabled)          (POSIX/BusyBox, INVOCATION_ID locked)
                                                            |
                                                            v
                                                   enginex-rkb.service
                                            (OnFailure=engine.service, Restart=no,
                                             ExecStopPost=cleanup, WantedBy= empty)
                                                            |
                                                            v
                                                /data/enginex/rkb/launch.sh
                                              (user-installed alternate runtime)
```

### Core EngineX vs. Mod Responsibilities

- **Minimal core EngineX pieces (kept inert, hidden, and off by default):**
  - `rootfs-overlay/etc/systemd/system/enginex-rkb.service`: static unit on the read-only rootfs (a Mod under `/data/mods/` cannot write to `/etc/systemd/system/`). Never enabled (`WantedBy=` empty). Guarantees `OnFailure=engine.service` and `ExecStopPost=-/usr/local/bin/enginex-rkb-switch cleanup`.
  - `rootfs-overlay/usr/local/bin/enginex-rkb-switch`: rootfs POSIX/BusyBox launcher with `INVOCATION_ID` path locking so `EnvironmentFile=-/data/enginex/rkb/profile` cannot hijack paths or `PATH`.
  - `pkg/webui/ui_settings.go`: 4-line guard in `Server.restartEngine()` skipping `engine.service` restarts while `/run/enginex/rkb-active` exists.
  - `pkg/webui/rkb_switch.go` + hidden `rkbSwitchRow` in `pkg/webui/index.html`: authenticated Web Console bridge (`GET/POST /api/rkb-switch`) that stays completely hidden unless `dual-os-switch` is enabled (or `/run/enginex/rkb-active` exists, preserving emergency **Return to Engine OS** even if the helper stops).
- **Mod files (`docs/mods/src/dual-os-switch/`):**
  - `main.go`, `feature.go` & `models.go`: static loopback HTTP helper (`127.0.0.1:17847`) with `Host`/`Origin` CSRF guards, Go-side runtime validation + diagnostics, switch start/stop delegation, optional boot-choice state (`config.json` in `$ENGINEX_MOD_STATE/dual-os-switch/`) and 1.1.0 player-model selection (`models` in `meta.json`, `/run/enginex/rkb-model` handoff).
  - `DayModeEnable.qml`: Control Center **Dual OS** tile next to **Day Mode** with confirmation dialog.
  - `HardwareCheck.qml`: preserves stock `HardwareCheck` (instantiated unconditionally at boot in `EmbeddedMain.qml` across all 16 models) and runs a single-shot startup `claim_boot_prompt` check for the optional 10-second `Ask at boot` overlay.
  - `Panel.qml`: Mod Hub panel showing validation status, Switch/Return actions, and Boot Choice selector.
  - `start.sh` & `mod.json`: BusyBox lifecycle script picking `bin/dual-os-helper-armv7` or `bin/dual-os-helper-arm64`.

## 3. Runtime Contract (`/data/enginex/rkb/`)

1. `/data/enginex/rkb` must be a regular directory (not a symlink), owned by `root:root` (`UID 0`), not group- or world-writable (`0755` or `0700`).
2. `/data/enginex/rkb/launch.sh` must be a regular executable file (`0755`), not a symlink, owned by `root`, not group- or world-writable, and resolving inside `/data/enginex/rkb` via `readlink -f`.
3. `/data/enginex/rkb/stop.sh` (optional) follows the same ownership/mode/non-symlink rules and is executed best-effort with an 8 s bounded timeout (`SIGTERM` -> `SIGKILL`) before `systemctl stop enginex-rkb.service`.
4. `/data/enginex/rkb/meta.json` (optional, regular non-symlink file, first `4096` bytes read):
   ```json
   {"target": "primebox", "name": "DualBoot Engine Prime4"}
   ```
   Allowed `target` values: `primebox`, `cdj3000`, `xdj-az`, `xdj-rx3`, `rkb` (unknown values normalize to `rkb`). `name` is stripped of control characters/quotes/backslashes and truncated cleanly to 48 UTF-8 runes.
5. `ENGINEX_RKB_MANAGED=1` is forced by `enginex-rkb-switch run` before `exec`ing `launch.sh`. Managed runtimes should leave `stream-sync.service` running and let `enginex-rkb.service` restore `engine.service` on exit.
6. `meta.json` may additionally advertise emulated player models:
   ```json
   {"target": "primebox", "name": "DualBoot Engine Prime4",
    "models": [{"id": "rx3", "name": "XDJ-RX3"}, {"id": "xz", "name": "XDJ-XZ"}]}
   ```
   Accepted ids are `rx3` and `xz`; unknown ids and duplicates are dropped, names are sanitized like `name`, and a malformed `models` value is ignored without affecting `target`/`name`.
7. Before `enginex-rkb-switch start`, `dual-os-helper` atomically writes the selected id to `/run/enginex/rkb-model` (regular file, `0644`, one line). The file is removed after a stop or a failed start. Runtimes that read it (DualBoot Engine Prime4 `launch.sh` with `PRIMEBOX_MODEL=auto`) boot the matching player mode; runtimes that ignore it behave exactly as in 1.0.0.

### 1.1.0 protocol additions (backward compatible)

- `GET /status` also returns `models` (always an array), `selectedModel` and `bootModel`.
- `POST /action {"action":"start","model":"rx3"}` — a model not advertised by the installed runtime is rejected with `400`; omitting `model` keeps 1.0.0 behaviour.
- `POST /action {"action":"set_boot_mode","bootMode":"runtime","model":"xz"}` — remembers `bootModel` in `config.json`; `claim_boot_prompt` also returns `models`/`bootModel` so the boot overlay can offer every model.

### Optional Future Extension: Passing Playing Track & Position (Not Built Yet)

Seamless live-audio crossfade across two OS runtimes sharing one ALSA device is not feasible without an external mixer/capture layer, but **re-cueing the active track at the same position** in the target runtime can be added cheaply without breaking this contract:

1. Before posting `{"action": "start"}`, the QML side reads `/Engine/Deck1/Track/TrackUri` (or `/FilePath`), `/Engine/Deck1/Track/PlayheadPosition`, `/Engine/Deck1/Play`, and `/Engine/Deck1/CurrentBPM` and passes them as optional fields in the `start` JSON payload.
2. `dual-os-helper` writes a small tmpfs handoff file `/run/enginex/rkb-handoff.json` (`0644`, atomic temp + rename) containing `{"trackPath": "...", "positionMs": 123456, "bpm": 128.0, "wasPlaying": true, "timestampUnix": ...}` and removes it on `cleanup`.
3. `enginex-rkb-switch run` exports `ENGINEX_RKB_HANDOFF=/run/enginex/rkb-handoff.json` if the regular non-symlink file exists.
4. Any cooperating runtime's `launch.sh` can ignore it or read it on startup to load and seek to `positionMs`.

## 4. Building & Testing

Run all Go builds, unit tests, and ARM sandboxes on an ARM Linux build host (never compile on macOS or on a DJ deck):

```sh
# 1. Hermetic shell & systemd unit guard tests (includes INVOCATION_ID lock)
bash tests/test_rkb_switch.sh

# 2. Go unit tests for the Mod helper (models, marker handoff, boot model, CSRF-free logic)
cd mods/dual-os-switch/src/dual-os-switch && go vet ./... && go test -race -count=1 ./... && cd -
go test -race -count=1 -run 'TestRKBSwitch|TestMods|TestConsoleIsFullyTranslated' ./pkg/webui/...
go test -race -count=1 ./pkg/mods/...

# 3. Rebuild the deterministic 1.1.0 Mod archive in this repository
./scripts/build-dual-os-switch.sh
# Upstream EngineX release tooling (when working inside the EngineX tree):
python3 tools/mods/build_official_mods.py --only dual-os-switch
python3 tools/mods/build_official_mods.py --only dual-os-switch --check
python3 -B docs/mods/test_mods.py
node docs/mods/test_inspector_parity.cjs

# 4. Chroot lifecycle test on a real unpacked rootfs (no Python in PATH)
sh tools/mods/test_mods_chroot.sh /path/to/unpacked-rootfs armv7

# 5. Rootfs audit on an unpacked Gen-1 image
python3 tools/az01-packer/rootfs_audit.py /path/to/unpacked-rootfs --overlay rootfs-overlay
```

### Real-Engine `JP07` Sandbox Proof

Boot unmodified `SC5000` (`JP07`) Engine 5.4.0 in a mount/PID namespace with `dual-os-switch` installed under `/data/mods/dual-os-switch`, a mock `systemctl` simulating `engine.service` + `enginex-rkb.service`, and verify all four scenarios:

1. **Valid stub runtime:** Control Center `DayModeEnable.qml` shows `Dual OS` (`Stub Runtime`), switch starts the stub (`ENGINEX_RKB_MANAGED=1`, `/run/enginex/rkb-active` created, `engine.service` stopped), and **Return to Engine OS** runs `stop.sh`, stops the stub, clears `/run/enginex/rkb-active`, and restarts `engine.service`.
2. **Crashing stub runtime:** `launch.sh` exits non-zero; `enginex-rkb.service` triggers `cleanup` + `engine.service` fallback and removes `/run/enginex/rkb-active`.
3. **Bad `launch.sh` refused:** Symlink or group-writable `launch.sh` is rejected by both `dual-os-helper` (`400`) and `enginex-rkb-switch validate` (`exit 1`) without touching `engine.service`.
4. **Mod disabled:** Stopping/disabling `dual-os-switch` stops `127.0.0.1:17847`, restores stock `DayModeEnable.qml` and `HardwareCheck.qml`, and hides `rkbSwitchRow` in `/api/rkb-switch` (`modEnabled: false`, `installed: false`, `active: false`).

### Real-Deck Testing Checklist

Always test on a spare deck with SSH enabled and a verified backup before gig use:
- Confirm Control Center tile scales cleanly (`CC_FIT_EDITS`) and does not overlap other tiles.
- Confirm switching stops Engine audio cleanly (no loud pop), launches your runtime, and Web Console `:8080` stays reachable to **Return to Engine OS**.
- Confirm killing the runtime process triggers automatic fallback to `engine.service`.
- Confirm `Ask at boot (10s)` auto-dismisses into EngineX when untouched.
- Confirm disabling the Mod restores stock Control Center and hides Web Console controls.

## 5. Known Issues & Where to Start

Current open issues (see `README.md` for full symptom details):
1. **Audio A/B dual-layer output routing (highest priority):** Dual-layer players still need reliable separation and routing of Layer A and Layer B outputs across `44.1 kHz` / `96 kHz` DAC configurations in user-installed runtimes.
2. **Display smoothness and thermals:** Scrolling waveform cadence on ~59.34 Hz panels and sustained CPU temperatures under playback need real-hardware measurement and tuning.
3. **All-in-one board support:** Verify switching, audio device handoff, and return behavior on PRIME GO (`JP11`), PRIME 4 (`JC11`), and Gen-2 / AZ04 units (note: on Gen-2/AZ04 where the vendor rootfs does not include `rootfs-overlay/etc/systemd/system/enginex-rkb.service`, packaging `enginex-rkb.service` + `enginex-rkb-switch` into the data bundle bootstrap or transient unit management is a clean next task).
4. **Hardware exit shortcut & optional track-position handoff:** Stabilize physical shortcut detection during playback and optionally implement the `/run/enginex/rkb-handoff.json` contract described in §3.
