# DualBoot Engine Prime4 - EngineX / XDJ-RX3 / XDJ-XZ

**Run the Pioneer DJ XDJ-RX3 *rekordbox* standalone player on a Denon DJ Prime GO (`JP11`) or Denon DJ Prime 4 1st Gen (`JC11`).**

DualBoot Engine Prime4 documents and reproduces how the ARM32 `rekordbox` player application
(`rbp`) extracted from **XDJ-RX3 firmware v1.20** is made to run, natively and
fully usable, on **Denon DJ Prime GO / Prime 4** (Rockchip RK3288) hardware that
ships with Denon's Engine OS.

Everything works: the touchscreen, all buttons / knobs / faders / jog wheels,
FX OLEDs (Prime 4), external USB / SD rekordbox libraries, scrolling waveforms,
and real multi-channel audio out of the master and headphone outputs.

> DualBoot Engine Prime4 is an **interoperability / preservation** project. It contains **no
> Pioneer/AlphaTheta firmware, no `rbp` binary, no Denon software and no
> rekordbox content.** You supply your own firmware; the tooling in this repo
> extracts and patches it. See [NOTICE.md](NOTICE.md).

---

## Status

| Subsystem | State | Doc |
|---|---|---|
| Firmware (`.UPD`) extraction | ✅ Working | [docs/01](docs/01-firmware-extraction.md) |
| Display / rotation (800×1280 portrait fb or 1280×800 → RGB32) | ✅ Working | [docs/03](docs/03-display.md) |
| Touchscreen (evdev → tsc2007 auto-probe + rotation) | ✅ Working | [docs/04](docs/04-touchscreen.md) |
| Buttons / knobs / faders / jog (Prime GO & Prime 4 JC11) | ✅ Working | [docs/05](docs/05-controls.md) |
| USB stick / SD + rekordbox DB (`export.pdb`) | ✅ Working | [docs/06](docs/06-usb.md) |
| Audio (44.1 kHz, master + headphones, multi-ch ALSA / XMOS) | ✅ Working | [docs/07](docs/07-audio.md) |
| Beat FX + Sound Color FX | ✅ Working | [docs/08](docs/08-effects.md) |
| Boot launcher integration | ✅ Working | [docs/09](docs/09-runtime-launcher.md) |
| Denon Prime 4 (1st Gen, `JC11`) & Ubuntu build script | ✅ Added | [docs/12](docs/12-prime4.md) |
| EngineX Dual Boot Switch mod 1.1.0 (EngineX / XDJ-RX3 / XDJ-XZ choice) | ✅ Added | [docs/13](docs/13-install-prime4-enginex.md) |

The authoritative "how it works" is the documentation in [`docs/`](docs/).
It describes the one working design — not the dead ends along the way.

---

## The idea in one diagram

```
                    XDJ-RX3 firmware v1.20 (.UPD)
                              │
       ┌──────────────────────┴───────────────────────┐
       │ 1. decrypt (AES-256-CBC / cryptoloop)         │  tools/rx3dec
       │ 2. extract pdj/rbp  (ARM32, soft-float)       │
       │ 3. apply interoperability patches             │  tools/patch-rbp
       └──────────────────────┬───────────────────────┘
                              │  rbp-audio
                              ▼
Denon Prime GO/4 ──  soft-float glibc-2.13 chroot  ──  rbp
        │                    ( /data/rbx3-run )
        │
        ├── display   : rebuilt DirectFB fbdev module (RGB565→RGB32 + rotation)
        ├── touch     : fbshim-tsc.so  (evdev auto-probe → RX3 tsc2007 protocol)
        ├── controls  : knobshim2.so   (Prime GO / Prime 4 JC11 MIDI + SysEx → rbp)
        ├── audio     : audioshim.so   (JUCE/ALSA → JP11 / XMOS USB multi-ch audio)
        ├── usb/sd    : usb-watch.sh + native DeviceSQL import
        └── daemons   : edb_streamd, systemd launcher entry
```

---

## Quick start (Ubuntu single-command builder)

Full instructions live in **[TUTORIAL.md](TUTORIAL.md)** and **[docs/12-prime4.md](docs/12-prime4.md)**.

```bash
# 1. One-time root setup (checks existing tools, installs only missing packages,
#    and caches offline Rust crates + DirectFB 1.4.16 source):
sudo ./scripts/build-dualboot-prime4.sh --install-deps

# 2. Build in one command (works in isolated / non-root environments):
./scripts/build-dualboot-prime4.sh --target=prime4   # or --target=primego

# 3. Copy the packaged payload to your Denon unit and launch:
scp deploy/prime4/* root@YOUR_PRIME4:/data/
ssh root@YOUR_PRIME4 'sh /data/start-rb.sh'
```

---

## Dual Boot Switch 1.1.0 (EngineX choices)

On EngineX OS the bundled mod `dual-os-switch-1.1.0.tar.gz` adds a **Dual Boot**
tile to Control Center, a row in the Web Console and an optional boot prompt.
Each surface offers **EngineX OS**, **XDJ-RX3** and **XDJ-XZ**; the choice is
written to `/run/enginex/rkb-model` and `launch.sh` boots that player mode
(`DUALBOOT_MODEL=auto`). Rebuild the archive with:

```bash
./scripts/build-dual-os-switch.sh    # -> dual-os-switch-1.1.0.tar.gz
```

---

## Repository layout

```
DualBoot Engine Prime4/
├── README.md                 you are here
├── TUTORIAL.md               step-by-step setup & first run
├── NOTICE.md                 copyright / legal notes
├── LICENSE                   MIT (our code)
├── docs/                     findings & subsystem documentation
│   └── 00-overview.md … 11-troubleshooting.md
├── keys/                     where you put the firmware key (not committed)
├── scripts/
│   ├── device/               shell scripts that run on the Prime GO
│   └── shims/                our LD_PRELOAD / translation shims (C)
└── tools/
    ├── rx3dec/               .UPD → ISO decryptor (Rust)
    ├── patch-rbp/            rbp binary patcher + patch reference
    └── build-directfb/       patched DirectFB fbdev module + diff
```

---

## What is *not* in this repo

To stay clean, DualBoot Engine Prime4 deliberately excludes:

* any `.UPD`, `.iso`, firmware image or `rbp` executable,
* Denon / Engine OS files,
* rekordbox music databases or media,
* the firmware **decryption key** (you supply `keys/aes256.key` yourself; it is
  gitignored — see [keys/README.md](keys/README.md)),
* built binaries of the shims (build them from source).

---

## Follow the project

Updates and new developments are posted on Instagram:

[![Instagram: @i.erhan.es](https://img.shields.io/badge/Instagram-%40i.erhan.es-E4405F?logo=instagram&logoColor=white)](https://instagram.com/i.erhan.es)

**[@i.erhan.es](https://instagram.com/i.erhan.es)** — questions, build help, and
progress updates.

---

## Credits

* **[nsaintot / cdj3k-emu](https://github.com/nsaintot/cdj3k-emu)** — huge
  thanks to this project: its `tools/upd-decrypt` helper showed us how Pioneer
  `.UPD` firmware images are decrypted (LUKS keyfile → losetup/cryptsetup),
  which is what put us on the path to the XDJ-RX3 cryptoloop scheme. Without
  their work this project would not exist.
* Pioneer DJ / AlphaTheta — XDJ-RX3 and the GPL source distribution that made
  this research possible.
* Denon DJ / inMusic — Prime GO hardware.
* The community reverse-engineering work on Pioneer firmware containers
  (LUKS / cryptoloop) that this project builds on.
* DirectFB, JUCE, ALSA and the many open-source components in the RX3 firmware.

See [NOTICE.md](NOTICE.md) for licensing details.
