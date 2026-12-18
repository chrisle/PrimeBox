=============================================================================
DualBoot Engine Prime4 (Denon Prime 4 JC11) — Paczka dla EngineX Dual Boot Switch 1.1.0
=============================================================================

Ten folder ma dokładnie taką strukturę, jakiej wymaga mod EngineX OS
`dual-os-switch-1.1.0.tar.gz` (test-482-prime4). Wtyczka 1.1.0 pozwala wybrać
pomiędzy EngineX OS / XDJ-RX3 / XDJ-XZ (modele z `rkb/meta.json`).

Co już jest gotowe w tym folderze (`rkb/`):
  - rkb/launch.sh          (główny skrypt startowy dla enginex-rkb.service)
  - rkb/stop.sh            (czyszczenie przed powrotem do Engine OS)
  - rkb/meta.json          ({"target": "dualboot", "name": "DualBoot Engine Prime4",
                             "models": [{"id":"rx3","name":"XDJ-RX3"},{"id":"xz","name":"XDJ-XZ"}]})
  - rkb/profile            (zmienne środowiskowe: JC11, DFB_CONVERT_32=1, JOG_PPR=512)
  - rkb/assets/fix-dev.sh
  - rkb/assets/usb-watch.sh
  - install-on-deck.sh     (skrypt kopiujący i nadający uprawnienia 0:0 / 0755)

Czego NIE WOLNO dystrybuować w repozytorium i co musisz wygenerować lokalnie
na komputerze z Ubuntu przed skopiowaniem na konsolę:
  1. W folderze `rkb/assets/` muszą znaleźć się skompilowane na ARM32 soft-float:
       - knobshim2.so
       - audioshim.so
       - fbshim-tsc.so
       - libdirectfb_fbdev-rot16.so
       - rbp-audio / rbp-audio-rx3 / rbp-audio-xz
  2. Osobno na konsolę muszą trafić rozpakowane rootfsy (Pioneer/AlphaTheta):
       - `/data/rbx3-run/` — XDJ-RX3 v1.20 (model XDJ-RX3),
       - `/data/xz-run/`   — XDJ-XZ v1.26 (model XDJ-XZ, opcjonalny).

Jak uzupełnić ten folder jedną komendą na Ubuntu Linux:
  1) Jednorazowo jako root:
       sudo ./scripts/build-enginex-prime4.sh --install-deps
  2) Zbudowanie wszystkich binariów prosto do tego folderu:
       ./scripts/build-enginex-prime4.sh --upd=/sciezka/do/XDJ-RX3_v120.UPD --key=keys/aes256.key

Jak wgrać na Denon Prime 4 po zbudowaniu:
  1) Wgraj rootfs XDJ-RX3 do `/data/rbx3-run/` (i opcjonalnie XDJ-XZ do `/data/xz-run/`):
       rsync -aX extracted/XDJRX3-rootfs/ root@<IP_PRIME4>:/data/rbx3-run/
       rsync -aX extracted/XDJXZ-rootfs/  root@<IP_PRIME4>:/data/xz-run/
  2) Wgraj ten folder do `/data/enginex/rkb/` i zweryfikuj:
       sh deploy/prime4-enginex/install-on-deck.sh root@<IP_PRIME4>

Pełna instrukcja krok po kroku znajduje się w pliku:
  docs/13-install-prime4-enginex.md
