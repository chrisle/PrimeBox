# DualBoot Engine Prime4 - EngineX / XDJ-RX3 / XDJ-XZ

Run the Pioneer DJ XDJ-RX3 (v1.20) and XDJ-XZ (v1.26) standalone *rekordbox*
player on a Denon DJ Prime 4 1st Gen (`JC11`) or Prime GO (`JP11`) running
EngineX OS, and choose **EngineX OS / XDJ-RX3 / XDJ-XZ** at boot or on demand.

Everything works: touchscreen, buttons / knobs / faders / jog wheels, FX OLEDs
(Prime 4), external USB / SD rekordbox libraries, scrolling waveforms, and
multi-channel audio from the master and headphone outputs.

> **Pełny poradnik (architektura, firmware, shimy, touch, memory map, build,
> instalacja) jest w [`index.html`](index.html).** Otwórz go w przeglądarce —
> jest w pełni statyczny, bez serwera i bez zależności JS.

> Ten projekt służy interoperacyjności i preservacji. **Nie zawiera** firmware'u
> Pioneer/AlphaTheta, binarki `rbp`, oprogramowania Denon ani treści rekordbox.
> Sam dostarczasz firmware i klucz; narzędzia w repo go rozpakowują i patchują.

---

## Status

| Subsystem | State |
|---|---|
| Firmware (`.UPD`) extraction + AES decrypt | ✅ Working |
| Display / rotation (800×1280 portrait fb or 1280×800 → RGB32) | ✅ Working |
| Touchscreen (evdev ILI2117 → tsc2007 + rotation) | ✅ Working |
| Buttons / knobs / faders / jog (Prime GO & Prime 4 JC11) | ✅ Working |
| USB stick / SD + rekordbox DB (`export.pdb`) | ✅ Working |
| Audio (44.1 kHz, master + headphones, multi-ch ALSA / XMOS) | ✅ Working |
| Beat FX + Sound Color FX | ✅ Working |
| Prime 4 (1st Gen, `JC11`) support + Ubuntu build script | ✅ Working |
| EngineX Dual Boot Switch 1.1.0 (EngineX / XDJ-RX3 / XDJ-XZ) | ✅ Working |

---

## Quick start (Ubuntu)

```bash
# 1. One-time root setup (installs only missing packages, caches offline deps)
sudo ./scripts/build-dualboot-prime4.sh --install-deps

# 2. Build (extracts/patches firmware, builds shims and DirectFB)
./scripts/build-dualboot-prime4.sh --target=prime4    # or --target=primego

# 3. Package for EngineX OS / Dual Boot Switch (rkb bundle + rootfs)
./scripts/build-enginex-prime4.sh

# 4. Copy the payload to the deck and launch
scp deploy/prime4/* root@YOUR_DECK:/data/
ssh root@YOUR_DECK 'sh /data/start-rb.sh'
```

For the EngineX install path use `deploy/prime4-enginex/install-on-deck.sh`,
then pick the model in **Control Center → Dual Boot** (or the Web Console / Mod Hub).

---

## Dual Boot Switch 1.1.0

`dual-os-switch-1.1.0.tar.gz` adds a **Dual Boot** tile to Control Center, a row
in the EngineX Web Console (`:8080`) and an optional boot prompt. Each surface
offers **EngineX OS**, **XDJ-RX3** and **XDJ-XZ**:

- the choice is written to `/run/enginex/rkb-model` (tmpfs);
- `launch.sh` boots the matching chroot when `DUALBOOT_MODEL=auto`
  (`/data/rbx3-run` for RX3, `/data/xz-run` for XZ);
- `meta.json` advertises the models, e.g.
  `{"target":"dualboot","name":"DualBoot Engine Prime4","models":[{"id":"rx3","name":"XDJ-RX3"},{"id":"xz","name":"XDJ-XZ"}]}`;
- rebuilding the archive: `./scripts/build-dual-os-switch.sh`
  (static armv7 + arm64, reproducible).

---

## Repository layout

```
DualBoot Engine Prime4/
├── README.md                 this file
├── index.html                full guide (architecture, firmware, shims, install)
├── deploy/                   Prime 4 / EngineX payloads and installers
├── mods/dual-os-switch/      mod sources (Go helper + QML)
├── keys/                     place aes256.key here (gitignored)
├── scripts/                  builders + on-deck scripts
│   └── shims/                LD_PRELOAD / translation shims (C)
├── tests/                    runtime model-selection smoke test
├── tools/                    rx3dec, patch-rbp, build-directfb
└── dual-os-switch-1.1.0.tar.gz
```

---

## Verification

```bash
cd mods/dual-os-switch/src/dual-os-switch && go vet ./... && go test -race ./...
./scripts/build-dual-os-switch.sh        # reproducible tarball
sh tests/test-launch-model.sh            # model handoff smoke test
```

---

## Legal

This is an independent interoperability / preservation project, **not**
affiliated with or endorsed by Pioneer DJ, AlphaTheta, Denon DJ or inMusic.
Patching and running a vendor application on third-party hardware may violate
the vendor's EULA; firmware decryption may be restricted in your jurisdiction.
Installing this can brick your device or void its warranty — you do everything
at your own risk. Trademarks belong to their respective owners and are used in
a descriptive, nominative sense only.

Licensed MIT for this project's original code (see `LICENSE`). DirectFB diffs
stay LGPL-2.1; third-party components keep their own licenses.
