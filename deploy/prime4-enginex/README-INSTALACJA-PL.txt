=============================================================================
PrimeBox (Denon Prime 4 JC11) — Paczka dla EngineX Dual OS Switch
=============================================================================

Ten folder ma dokładnie taką strukturę, jakiej wymaga mod EngineX OS
`dual-os-switch-1.0.0.tar.gz` (test-482-prime4).

Co już jest gotowe w tym folderze (`rkb/`):
  - rkb/launch.sh          (główny skrypt startowy dla enginex-rkb.service)
  - rkb/stop.sh            (czyszczenie przed powrotem do Engine OS)
  - rkb/meta.json          ({"target": "primebox", "name": "PrimeBox (Prime 4)"})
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
       - rbp-audio
  2. Osobno na konsolę do `/data/rbx3-run/` musi trafić rozpakowany rootfs
     XDJ-RX3 v1.20 (Pioneer/AlphaTheta).

Jak uzupełnić ten folder jedną komendą na Ubuntu Linux:
  1) Jednorazowo jako root:
       sudo ./scripts/build-enginex-prime4.sh --install-deps
  2) Zbudowanie wszystkich binariów prosto do tego folderu:
       ./scripts/build-enginex-prime4.sh --upd=/sciezka/do/XDJ-RX3_v120.UPD --key=keys/aes256.key

Jak wgrać na Denon Prime 4 po zbudowaniu:
  1) Wgraj rootfs XDJ-RX3 do `/data/rbx3-run/` na konsoli:
       rsync -aX extracted/XDJRX3-rootfs/ root@<IP_PRIME4>:/data/rbx3-run/
  2) Wgraj ten folder do `/data/enginex/rkb/` i zweryfikuj:
       sh deploy/prime4-enginex/install-on-deck.sh root@<IP_PRIME4>

Pełna instrukcja krok po kroku znajduje się w pliku:
  docs/13-install-prime4-enginex.md
