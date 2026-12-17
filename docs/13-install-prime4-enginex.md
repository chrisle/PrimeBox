# 13 — Instalacja PrimeBox na Denon Prime 4 z EngineX-OS Dual OS Switch (PL)

Ten poradnik jest przeznaczony dla **Denon Prime 4 (1st Gen, `JC11`)**, na którym masz już zainstalowane:
1. Firmware **EngineX-OS `test-482-prime4`** (`PRIME4-5.4.0.3-EngineX-OS-Denon-PRIME-4-JC11-Update.img`),
2. Włączonego moda **`dual-os-switch-1.0.0.tar.gz`** w Web Console (`http://<IP_KONSOLI>:8080`).

---

## Ważna informacja o plikach binarnych przed startem

W katalogu `deploy/prime4-enginex/` w tym repozytorium znajduje się już **gotowa struktura docelowa i wszystkie skrypty** wymagane przez `dual-os-switch` (`rkb/launch.sh`, `stop.sh`, `meta.json`, `profile`, `assets/fix-dev.sh`, `assets/usb-watch.sh`, `install-on-deck.sh`).

Ze względów licencyjnych (`NOTICE.md`) oraz technicznych (środowisko chmurowe działa na `x86_64`, bez kompilatora skrośnego ARM32 soft-float i bez Twojego pliku firmware Pioneer) **nie możemy** zapakować w repozytorium:
* zastrzeżonych plików **Pioneer/AlphaTheta XDJ-RX3 v1.20** (`rbp-audio`, `/data/rbx3-run/`),
* skompilowanych na ARM32 bibliotek `knobshim2.so`, `audioshim.so`, `fbshim-tsc.so`, `libdirectfb_fbdev-rot16.so`.

Wszystkie te brakujące pliki budujesz **jedną komendą** na komputerze z Ubuntu Linux i automatycznie uzupełniasz folder `deploy/prime4-enginex/`.

---

## Krok 1 — Przygotowanie firmware XDJ-RX3 v1.20 (jednorazowo)

1. Pobierz oficjalny plik aktualizacji **XDJ-RX3 v1.20** (`.UPD`) ze strony Pioneer DJ / AlphaTheta.
2. Zapisz klucz odszyfrowujący w `keys/aes256.key` (szczegóły w `docs/01-firmware-extraction.md`).

---

## Krok 2 — Kompilacja kompletnego pakietu na zdalnym Ubuntu VPS (`root`)

Zaloguj się przez SSH na swój **Ubuntu VPS jako `root`**. W katalogu projektu wykonaj po kolei:

```bash
# 1. Jednorazowa instalacja brakujących narzędzi ARM32/Rust/DirectFB/7z:
sudo ./scripts/build-enginex-prime4.sh --install-deps

# 2. Pobranie oficjalnego firmware XDJ-RX3 v1.20 (AlphaTheta):
./tools/get-firmware.sh extracted/
```

Następnie umieść plik klucza `aes256.key` (pozyskany zgodnie z `keys/README.md` z archiwum GPL AlphaTheta) pod ścieżką `keys/aes256.key` na VPS.

Odszyfruj firmware i złóż pełny chroot `XDJRX3-rootfs` (wraz z obowiązkowymi folderami `root/gui` i `root/pdj`):

```bash
# 3. Zbudowanie narzędzia rx3dec i odszyfrowanie XDJ-RX3.UPD -> XDJRX3.iso:
(cd tools/rx3dec && cargo build --release)
./tools/rx3dec/target/release/rx3dec extracted/*/XDJ-RX3.UPD keys/aes256.key extracted/XDJRX3.iso
7z x -y extracted/XDJRX3.iso -oextracted/XDJRX3

# 4. Wyciągnięcie rootfs.cramfs (na standardowym VPS KVM działa mount -o loop;
#    na VPS kontenerowym bez modułu cramfs użyj wariantu docker+fusecram z docs/01-firmware-extraction.md):
mkdir -p /mnt/rx3-cramfs extracted/XDJRX3-rootfs
mount -t cramfs -o loop,ro extracted/XDJRX3/images/rootfs.cramfs /mnt/rx3-cramfs
cp -a /mnt/rx3-cramfs/. extracted/XDJRX3-rootfs/
umount /mnt/rx3-cramfs

# 5. Rozpakowanie gui (czcionki/grafika UI) oraz pdj do wnętrza rootfs:
mkdir -p extracted/XDJRX3-rootfs/root/gui extracted/XDJRX3-rootfs/root/pdj
tar -xzf extracted/XDJRX3/images/gui.tar.gz -C extracted/XDJRX3-rootfs/root/gui
tar -xzf extracted/XDJRX3/images/pdj.tar.gz -C extracted/XDJRX3-rootfs/root

# 6. Kompilacja wszystkich shimów ARM32, spatchowanego rbp-audio, DirectFB i paczki Dual OS Switch:
./scripts/build-enginex-prime4.sh --rx3=extracted/XDJRX3-rootfs

# 7. Spakowanie gotowego rootfs do drugiego archiwum na transfer z VPS:
tar --numeric-owner -czf deploy/prime4-enginex/rbx3-run.tar.gz -C extracted/XDJRX3-rootfs .
```

Po wykonaniu kroków na VPS w katalogu `deploy/prime4-enginex/` czekają dokładnie **2 gotowe archiwa do pobrania na swój komputer** (np. przez `scp`, WinSCP lub FileZilla):
* `deploy/prime4-enginex/prime4-enginex-rkb.tar.gz` (skrypty Dual OS Switch + skompilowane `*.so` + `rbp-audio` + `libdirectfb_fbdev-rot16.so`),
* `deploy/prime4-enginex/rbx3-run.tar.gz` (gotowy chroot `/data/rbx3-run/` z `gui/` i `pdj/`).

---

## Krok 3 — Wgranie na konsolę Prime 4 (z komputera lokalnego)

Na partycji `/data` konsoli Prime 4 muszą znaleźć się **dwa katalogi**:

| Folder docelowy na Prime 4 | Źródło | Wymagane reguły (`dual-os-switch`) |
|---|---|---|
| `/data/enginex/rkb/` | zawartość `prime4-enginex-rkb.tar.gz` | właściciel `0:0`, **zwykłe pliki (zero symlinków)**, `launch.sh` i `stop.sh` = `0755`, `meta.json` i `profile` = `0644` |
| `/data/rbx3-run/` | zawartość `rbx3-run.tar.gz` | zawiera `/lib/ld-linux.so.3`, `/usr/bin/edb_streamd`, `/usr/lib/directfb-1.4-6/`, `/root/gui/`, `/root/pdj/` |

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

Poprawny wynik `enginex-rkb-switch validate` oznacza, że **Dual OS Switch** widzi poprawny runtime PrimeBox.

---

## Krok 4 — Uruchomienie PrimeBox i powrót do Engine OS

1. **Start na konsoli**: otwórz **Control Center** na ekranie Prime 4 i naciśnij kafelek **Dual OS** (lub w przeglądarce `http://<IP_KONSOLI>:8080` w karcie System kliknij przełącznik przy **PrimeBox (Prime 4)**).
2. **Podgląd logów (opcjonalnie przez SSH)**:
   * `/data/rbp-p.log` — główny log `rbp`
   * `/tmp/knobshim.log` — mapowanie MIDI i wyświetlacze FX OLED
   * `/tmp/audioshim.log` — karta XMOS `PRIME 4 Audio`
   * `/data/usbwatch.log` — wykrywanie pendrive'ów/SD/SATA
3. **Bezpieczny powrót do EngineX OS**:
   * W Web Console `http://<IP_KONSOLI>:8080` kliknij **Return to Engine OS** (działa przez sieć również wtedy, gdy na ekranie konsoli działa PrimeBox).
   * W razie problemu zwykły restart zasilania konsoli zawsze wraca do EngineX OS (chyba że jawnie włączyłeś opcję `Boot alternate`).
