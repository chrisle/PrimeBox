# 13 — Instalacja DualBoot Engine Prime4 na Denon Prime 4 z EngineX-OS Dual Boot Switch 1.1.0 (PL)

Ten poradnik jest przeznaczony dla **Denon Prime 4 (1st Gen, `JC11`)**, na którym masz już zainstalowane:
1. Firmware **EngineX-OS `test-482-prime4`** (`PRIME4-5.4.0.3-EngineX-OS-Denon-PRIME-4-JC11-Update.img`),
2. Włączonego moda **`dual-os-switch-1.1.0.tar.gz`** w Web Console (`http://<IP_KONSOLI>:8080`) — obsługuje wybór **EngineX OS / XDJ-RX3 / XDJ-XZ**.

---

## Ważna informacja o plikach binarnych przed startem

W katalogu `deploy/prime4-enginex/` w tym repozytorium znajduje się już **gotowa struktura docelowa i wszystkie skrypty** wymagane przez `dual-os-switch` (`rkb/launch.sh`, `stop.sh`, `meta.json`, `profile`, `assets/fix-dev.sh`, `assets/usb-watch.sh`, `install-on-deck.sh`). `rkb/meta.json` zgłasza dwa modele (`XDJ-RX3` → `rx3`, `XDJ-XZ` → `xz`), więc wtyczka 1.1.0 pokaże oba wybory.

Ze względów licencyjnych (`NOTICE.md`) oraz technicznych (środowisko chmurowe działa na `x86_64`, bez kompilatora skrośnego ARM32 soft-float i bez Twojego pliku firmware Pioneer) **nie możemy** zapakować w repozytorium:
* zastrzeżonych plików **Pioneer/AlphaTheta XDJ-RX3 v1.20** (`rbp-audio`, `/data/rbx3-run/`),
* skompilowanych na ARM32 bibliotek `knobshim2.so`, `audioshim.so`, `fbshim-tsc.so`, `libdirectfb_fbdev-rot16.so`.

Wszystkie te brakujące pliki budujesz **jedną komendą** na komputerze z Ubuntu Linux i automatycznie uzupełniasz folder `deploy/prime4-enginex/`.

---

## Krok 1 — Przygotowanie firmware XDJ-RX3 v1.20 i klucza (automatycznie na VPS)

Skrypt `./tools/get-firmware.sh extracted/` wykonuje całą procedurę na zdalnym serwerze Ubuntu automatycznie:
1. Pobiera oficjalny plik aktualizacji **XDJ-RX3 v1.20** (`XDJ-RX3_v120.zip` → `extracted/XDJRX3.UPD`).
2. Pobiera oficjalne archiwa GPL (`pioneerdj_xdj_rx3.tar.bz2.00` oraz `.01`), wyciąga i weryfikuje klucz **`keys/aes256.key`** (jeśli już masz `keys/aes256.key`, pomija pobieranie archiwów GPL).
3. Odszyfrowuje obraz `XDJRX3.iso`, rozpakowuje `rootfs.cramfs` (w czystym Pythonie przez `tools/uncramfs.py`, bez `mount -o loop` ani Dockera!) oraz `gui.tar.gz` i `pdj.tar.gz`.
4. Kompiluje wszystkie shimy ARM32 (`knobshim2.so`, `audioshim.so`, `fbshim-tsc.so`, `crashcatch.so`), łata `rbp-audio`, buduje `libdirectfb_fbdev-rot16.so` i pakuje oba gotowe archiwa do `deploy/prime4-enginex/`.

---

## Krok 2 — Kompilacja kompletnego pakietu na zdalnym Ubuntu VPS (`root`)

Zaloguj się przez SSH na swój **Ubuntu VPS jako `root`**. W katalogu projektu wykonaj:

```bash
# Jedna komenda — pobiera brakujące paczki, firmware, klucz, rozpakowuje rootfs i buduje oba archiwa:
./tools/get-firmware.sh extracted/
```

*(Jeśli chcesz najpierw zainstalować same zależności lub przekazać własny `keys/aes256.key`, uruchom wcześniej `sudo ./scripts/build-enginex-prime4.sh --install-deps` lub umieść klucz w `keys/aes256.key`.)*

Po zakończeniu skryptu w katalogu `deploy/prime4-enginex/` czekają dokładnie **2 gotowe archiwa do pobrania na swój komputer** (np. przez `scp`, WinSCP lub FileZilla):
* `deploy/prime4-enginex/prime4-enginex-rkb.tar.gz` (skrypty Dual Boot Switch + skompilowane `*.so` + `rbp-audio`/`rbp-audio-rx3`/`rbp-audio-xz` + `libdirectfb_fbdev-rot16.so`),
* `deploy/prime4-enginex/rbx3-run.tar.gz` (gotowy chroot `/data/rbx3-run/` z `gui/` i `pdj/` — model XDJ-RX3),
* `deploy/prime4-enginex/xz-run.tar.gz` (gotowy chroot `/data/xz-run/` — model XDJ-XZ; opcjonalny, wymagany tylko jeśli wybierasz XDJ-XZ).

---

## Krok 3 — Wgranie na konsolę Prime 4 (z komputera lokalnego)

Na partycji `/data` konsoli Prime 4 muszą znaleźć się **dwa katalogi**:

| Folder docelowy na Prime 4 | Źródło | Wymagane reguły (`dual-os-switch`) |
|---|---|---|
| `/data/enginex/rkb/` | zawartość `prime4-enginex-rkb.tar.gz` | właściciel `0:0`, **zwykłe pliki (zero symlinków)**, `launch.sh` i `stop.sh` = `0755`, `meta.json` i `profile` = `0644` |
| `/data/rbx3-run/` | zawartość `rbx3-run.tar.gz` | model **XDJ-RX3**; zawiera `/lib/ld-linux.so.3`, `/usr/bin/edb_streamd`, `/usr/lib/directfb-1.4-6/`, `/root/gui/`, `/root/pdj/` |
| `/data/xz-run/` | zawartość `xz-run.tar.gz` | model **XDJ-XZ**; wymagany tylko dla wyboru XDJ-XZ, analogiczna struktura |

### Wariant A — Wgranie przez sieć (SSH / SCP) z komputera w LAN

1. Włącz **SSH** w EngineX Web Console (`http://<IP_KONSOLI>:8080`).
2. Wyślij oba pobrane archiwa z komputera na konsolę:
   ```bash
   scp prime4-enginex-rkb.tar.gz rbx3-run.tar.gz root@<IP_KONSOLI>:/data/
   ```
3. Zaloguj się na konsolę (`ssh root@<IP_KONSOLI>`), rozpakuj oba archiwa i zweryfikuj kontrakt:
   ```sh
   mkdir -p /data/rbx3-run /data/enginex/rkb
   tar -xzpf /data/rbx3-run.tar.gz -C /data/rbx3-run
   tar -xzpf /data/prime4-enginex-rkb.tar.gz -C /data/enginex/rkb
   chown -R 0:0 /data/enginex/rkb /data/rbx3-run
   rm -f /data/rbx3-run.tar.gz /data/prime4-enginex-rkb.tar.gz
   enginex-rkb-switch validate
   ```

### Wariant B — Wgranie przez pendrive USB

1. Skopiuj `prime4-enginex-rkb.tar.gz` oraz `rbx3-run.tar.gz` na pendrive'a FAT32/exFAT.
2. Włóż pendrive do portu USB w Prime 4, połącz się przez SSH (`ssh root@<IP_KONSOLI>`) i uruchom (podmień `/media/USB` na ścieżkę pendrive'a):
   ```sh
   mkdir -p /data/rbx3-run /data/enginex/rkb
   tar -xzpf /media/USB/rbx3-run.tar.gz -C /data/rbx3-run
   tar -xzpf /media/USB/prime4-enginex-rkb.tar.gz -C /data/enginex/rkb
   chown -R 0:0 /data/enginex/rkb /data/rbx3-run
   enginex-rkb-switch validate
   ```

Poprawny wynik `enginex-rkb-switch validate` oznacza, że **Dual Boot Switch 1.1.0** widzi poprawny runtime DualBoot Engine Prime4.

---

## Krok 4 — Uruchomienie DualBoot Engine Prime4 i powrót do Engine OS

1. **Wybór modelu i start**: otwórz **Control Center** na ekranie Prime 4 i naciśnij kafelek **Dual Boot** — pojawi się menu **EngineX / XDJ-RX3 / XDJ-XZ**. Wybierz model i potwierdź; wtyczka zapisze wybór w `/run/enginex/rkb-model`, a `launch.sh` uruchomi odpowiedni chroot (`/data/rbx3-run` dla RX3, `/data/xz-run` dla XZ). W Web Console (`http://<IP_KONSOLI>:8080`, karta System) dostępny jest ten sam wybór oraz **Return to Engine OS**.
2. **Bootowanie z zapamiętanym modelem**: w panelu Mod Hub ustaw **Boot alternate** i wskaż model — po restarcie konsola uruchomi ten model (jeśli runtime nadal go oferuje).
3. **Podgląd logów (opcjonalnie przez SSH)**:
   * `/data/rbp-p.log` — główny log `rbp`
   * `/tmp/knobshim.log` — mapowanie MIDI i wyświetlacze FX OLED
   * `/tmp/audioshim.log` — karta XMOS `PRIME 4 Audio`
   * `/data/usbwatch.log` — wykrywanie pendrive'ów/SD/SATA
4. **Bezpieczny powrót do EngineX OS**:
   * W Web Console `http://<IP_KONSOLI>:8080` kliknij **Return to Engine OS** (działa przez sieć również wtedy, gdy na ekranie konsoli działa DualBoot Engine Prime4).
   * W razie problemu zwykły restart zasilania konsoli zawsze wraca do EngineX OS (chyba że jawnie włączyłeś opcję `Boot alternate`).
