# 12 — Denon Prime 4 (JC11) support

DualBoot Engine Prime4 supports **Denon DJ Prime 4 (1st generation, codename `JC11`)** alongside Denon Prime GO (`JP11`) using automatic runtime hardware detection via `/sys/firmware/devicetree/base/inmusic,product-code` (or the `DUALBOOT_DEVICE=JC11` override).

## 1. Hardware comparison: Prime GO (`JP11`) vs Prime 4 (`JC11`)

| Subsystem | Prime GO (`JP11`) | Prime 4 (`JC11`, 1st Gen) |
|---|---|---|
| SoC / Kernel | Rockchip RK3288, Linux 6.1 PREEMPT_RT | Rockchip RK3288, Linux PREEMPT_RT (`JC11`) |
| Display | 7″ `800×1280` portrait (`DFB_ROTATE=left`) | 10.1″ MIPI-DSI (`urt,umo-p080md-t`), rotated via DT `inmusic,panel-rotation` / `DFB_ROTATE` |
| Touchscreen | ILI2117 `/dev/input/event0` `[0..2047]` | Dynamic `/dev/input/event*` probe + `EVIOCGABS` min/max query + DT rotation matrix |
| Audio | Internal `JP11` 4-ch codec (`hw:1,0`, `S24_LE`) | XMOS USB Audio (`PRIME 4 Audio` via `/proc/asound/cards`), multi-channel `S24_LE`/`S32_LE`/`S16_LE` |
| Control surface | `16:0` ("PRIME GO Control Surface") | Dynamic ALSA sequencer scan (`PRIME 4` / `Control Surface` / `Mixer`) + SysEx handshake |
| Storage | Rear USB-A (`usb3`/`usb4`) | 4 USB-A ports, external SD card slot (`sd-mux`), optional internal 2.5″ SATA-USB bay (`jms578`) |

## 2. Prime 4 (`JC11`) MIDI & SysEx protocol

All channels below are **0-based** in ALSA sequencer (`knobshim2.c` auto-selects this layout when `DUALBOOT_DEVICE=JC11` or `inmusic,product-code == "JC11"`):

| Logical block | Channel (0-based) | Key mappings & notes |
|---|---|---|
| Mixer Decks 1–4 | `0..3` | `CC 3` Gain/Trim, `CC 4/6/8` EQ High/Mid/Low, `CC 11` Sweep Color FX, `CC 14` Line Fader, `Note 1` FX1 Assign (`CH1`/`CH2`/`MST` toggle), `Note 13` PFL, `Note 15` Crossfader Assign |
| Deck 1 / Left (layer 1/3) | `4` | `Note 8` Sync, `Note 9` Cue, `Note 10` Play, `Note 1` Censor, `Note 14` Slicer→BeatJump, `Note 28` Shift, `Note 34` KeyLock, `Note 36` Slip, `Note 37/38` Loop In/Out, `CC 0x37/0x4D` Jog (`JOG_PPR=512`), `CC 0x1F/0x4B` Pitch |
| Deck 2 / Right (layer 2/4) | `5` | Mirrors Deck 1 mapping on channel `5` |
| FX1 Strip (Beat FX) | `6` | `CC 1` FX Type (`SHIFT+CC 1` resyncs OLED), `CC 2` Time (`Note 7` Tap, `Note 8` Reset→MST), `CC 3` Route (`CH 1`/`CH 2`/`MST`/`MIC`), `CC 4` Wet/Dry, `Note 6` Beat FX On/Off, `Note 9/10` Beat −/+ |
| FX2 Strip (Color FX & Monitor) | `7` | `CC 1` Color FX Mode (all 6 RX3 modes incl. `SPACE` & `CRUSH`), `Note 6` Color FX On/Off, `CC 2` Time, `Note 7` FX Quantize, `Note 8` Reset→Filter, `CC 3` Route, `CC 4` Wet/Dry, `Note 9/10` Beat −/+ |
| Global / Browser | `15` | `CC 5` / `Note 6` Browse encoder/push, `Note 3/4/7` Back/Fwd/View, `Note 1/2` Load 1/2, `Note 12..15` Sweep FX (`FILTER`/`ECHO`/`SWEEP`/`NOISE`), `CC 9` Cue Mix, `CC 10` Cue Gain, `Note 11` Split Cue, `CC 14` Crossfader |

### Startup, Steady LED & Dynamic 8-OLED SysEx (`knobshim2.c`)

* **Init control surface**: `F0 00 02 0B 7F 08 60 00 04 04 01 01 03 F7`
* **Mixer LED enable**: `F0 00 02 0B 00 08 65 00 01 01 F7`
* **Normal USB/Controller mode**: `F0 00 02 0B 00 08 63 00 01 00 F7`
* **RGB Button/Pad feedback**: `F0 00 02 0B 7F 08 03 00 05 <zone> <ctrl> <R> <G> <B> F7`
* **FX OLED Clear**: `F0 00 02 0B 00 08 08 00 04 <screen 0..7> 03 01 00 F7`
* **FX OLED ASCII Text**: `F0 00 02 0B 00 08 08 00 <4+len> <screen 0..7> <size=02> <align=01> <pos=00> <ASCII...> F7`
* **FX OLED Bar Meter**: `F0 00 02 0B 00 08 09 00 09 <screen 0..7> 7F 00 01 01 00 03 <start 0..127> <end 0..127> F7`

#### Logical 8-OLED Screen Layout (EngineX-inspired UX, without QPainter)
Unlike EngineX-OS (which renders QML `AK01_DISPLAY` `0x08 0x0B` bitmaps from patched Engine OS), `knobshim2.c` drives the MCU's built-in text (`0x08 0x08`) and meter (`0x08 0x09`) SysEx primitives at 25 Hz max rate with diff-only redraws and 10-minute idle burn-in protection:

* **FX1 (`oled[0..3]` — Dedicated Beat FX)**: `oled[0]` Beat FX Name + slot gauge, `oled[1]` Time % / `TAP!` + meter, `oled[2]` Routing target (`TO: MST` / `CH 1` / `CH 2` / `MIC`), `oled[3]` Beat fraction + ON/OFF + Wet/Dry meter.
* **FX2 (`oled[4..7]` — Color FX Studio + Live Monitors)**: `oled[4]` Active Color FX (`CFX:FILTER..CRUSH` / `OFF`), `oled[5]` Ch 1 Sweep knob bipolar meter + Quantize (`Q`), `oled[6]` Ch 2 Sweep knob bipolar meter, `oled[7]` Compact Beat FX summary (`MST 1/1 *`) + Wet/Dry meter.

## 3. Environment overrides

* `DUALBOOT_DEVICE=JC11` — force Prime 4 mapping (auto-detected from devicetree)
* `PRIME4_MIXER_CH1=0`, `PRIME4_MIXER_CH2=1` — select which of the 4 mixer channels (0..3) drive RX3 Deck 1 / Deck 2
* `PRIME4_OLED_IDLE_S=600` — seconds of MIDI inactivity before blanking all 8 OLEDs for burn-in protection (`0` disables)
* `AUDIOSHIM_DEV=hw:X,0`, `AUDIOSHIM_CHANS=4|8|10`, `AUDIOSHIM_MASTER_CH=0`, `AUDIOSHIM_HP_CH=2` — override ALSA card/channel layout
* `DFB_ROTATE=left|right|180|none`, `DFB_CONVERT_32=1` — DirectFB rotation and RGB565→RGB32 conversion
* `TOUCH_DEV=/dev/input/eventX`, `TOUCH_ROTATE=0|90|180|270` — override touchscreen evdev node or rotation

## 4. One-command Ubuntu build script

Run once as `root` on Ubuntu to check existing tools, install only missing packages, and cache Rust crates / DirectFB 1.4.16 source for isolated/offline builds:

```bash
sudo ./scripts/build-dualboot-prime4.sh --install-deps
```

Then run in a standard or isolated environment (no root needed):

```bash
./scripts/build-dualboot-prime4.sh --target=prime4
```

Optional flags: `--rx3=/path/to/XDJRX3-rootfs`, `--upd=/path/to/XDJ-RX3.UPD`, `--directfb-src=/path/to/DirectFB`, `--check`. Output is packaged into `deploy/prime4/`.

## 5. EngineX OS `test-482-prime4` & `dual-os-switch-1.1.0`

DualBoot Engine Prime4 includes a dedicated builder compatible with EngineX OS [`test-482-prime4`](https://github.com/Cd1s/EngineX-OS/releases/tag/test-482-prime4) (`PRIME4-5.4.0.3-EngineX-OS-Denon-PRIME-4-JC11-Update.img` + `dual-os-switch-1.1.0.tar.gz`):

```bash
# 1. One-time root setup (optional --fetch-enginex downloads & SHA256-verifies EngineX .img & mod):
sudo ./scripts/build-enginex-prime4.sh --install-deps [--fetch-enginex]

# 2. Isolated / non-root build:
./scripts/build-enginex-prime4.sh
```

This produces `deploy/prime4-enginex/` with the exact `/data/enginex/rkb/` runtime contract required by `dual-os-helper`:

* `launch.sh` (`0755`, root-owned, non-symlink regular file) — stays in the foreground, respects `ENGINEX_RKB_MANAGED=1`, leaves `stream-sync.service` active so Web Console `:8080` **Return to Engine OS** remains available, and handles `SIGTERM` cleanly.
* `stop.sh` (`0755`, root-owned, non-symlink regular file) — graceful <8s shutdown hook restoring `edisksd.service`.
* `meta.json` (`0644`, `{"target": "dualboot", "name": "DualBoot Engine Prime4", "models": [{"id":"rx3","name":"XDJ-RX3"},{"id":"xz","name":"XDJ-XZ"}]}`) & `profile` (`0644`, systemd `EnvironmentFile`). The optional `models` list is what makes 1.1.0 offer **EngineX / XDJ-RX3 / XDJ-XZ**; the chosen id is handed to `launch.sh` as `/run/enginex/rkb-model`.
* `prime4-enginex-rkb.tar.gz` — reproducible root-owned tarball ready to unpack into `/data/enginex/rkb/`.

Pełny poradnik wdrożenia na konsolę krok po kroku (PL): [`13-install-prime4-enginex.md`](13-install-prime4-enginex.md).


