# ACH Sync

**ACH Sync** is the standalone PC companion for **Retro Online**'s offline
RetroAchievements mode. It scans the ROM library (normally stored on the
Switch SD card, read over MTP on Windows, or a local folder), resolves each
game on RetroAchievements and fills the `ra_cache` folder used by Retro Online,
so the console can play with achievements **without internet access**. It can
also upload unlocks earned offline the next time the console's SD card is
reachable (over USB MTP on Windows or a mounted SD card). The interface and
logs are available in **Spanish and English**.

Current version: **1.0.0**

> **User guides with screenshots:** [English `GUIDE.md`](GUIDE.md) · [Guía en
> español `GUIA.md`](GUIA.md) (both included in the Windows and Linux release
> packages).

## Screenshots

| Main window (Spanish) | Main window (English) |
| --- | --- |
| ![ACH Sync main window in Spanish](screenshots/01-principal-es.png) | ![ACH Sync main window in English](screenshots/02-principal-en.png) |

![Set up RetroAchievements on the Switch dialog](screenshots/03-configurar-cuenta-es.png)

*Screenshots use demo data (`DemoPlayer`, `D:\roms`).*

## Features

- Scans a `roms` folder (same layout as Retro Online: `gb`, `gbc`, `nes`,
  `snes`, `gba`, `md`/`genesis`/`megadrive`, `sms`, `gg`, `vb`, `n64`,
  `pokemini`/`min`) and computes the exact RetroAchievements hashes used by
  rcheevos in Retro Online.
- **ROMs on the Switch (MTP)**: on Windows the ROM source defaults to the
  console's `SD Card/roms`; supported ROMs are mirrored incrementally to a
  local temp folder (only new or changed files) so they can be hashed, without
  needing the SD card mounted or copying ROMs manually from the console.
- Supported systems: Game Boy, Game Boy Color, NES/Famicom, SNES/Super
  Famicom, Game Boy Advance, Mega Drive/Genesis, Master System, Game Gear,
  Virtual Boy, Nintendo 64 and Pokémon Mini.
- Downloads `login.json`, `sets_<hash>.json` and `session_<hash>.json` for
  every recognized game, incrementally: cached games are skipped.
- Remembers hashes RetroAchievements does not recognize in
  `ach_sync_state.json` and can retry them later.
- Throttles requests (`--delay`, default 0.5 s) and retries with backoff on
  HTTP 429/5xx.
- Small Tkinter GUI (Windows and Linux) with **ES/EN** language switch
  (defaults to the Windows/OS language, remembered in `config.json`), plus a
  full CLI with `--lang es|en`.
- Synchronizes offline unlocks back to RetroAchievements and refreshes the
  cached session (so the console shows the unlocks as earned on the account).
  **Sincronizar desbloqueos** skips cached games with no pending local unlocks
  (no API calls for them); `sync --all` forces a refresh of every cached game.
- On Windows, optional MTP mode: pulls the cache from the Switch, scans and
  downloads missing games, then uploads only new/changed files while Retro
  Online is open on the console.

## Using the app (Windows)

1. Extract `ach-sync-v1.0.0-windows.zip` anywhere and run **ACH Sync.exe**.
   Its interface uses the Retro Online palette (dark panels with red accents).
2. Connect the console by USB and open Retro Online on the Switch. ACH Sync
   detects the console automatically via MTP, shows its state in the top bar
   and selects both **ROMs en la Switch (MTP)** and the MTP cache mode by
   default. Use the **ES / EN** buttons in the top-right corner to switch the
   interface language at any time. If you prefer a local PC folder, select
   **Carpeta local de ROMs** (a local `sd/roms` next to the app is detected
   automatically).
3. Keep Retro Online open so ACH Sync can push the cache and read ROMs from
   the SD. Press **Detectar Switch** at any time to refresh the detection.
   Reading ROMs over MTP only works with supported systems (GameCube, Saturn
   and Game & Watch folders are ignored).
4. **Initial account setup:** press **Setup cuenta Switch**, enter your
   RetroAchievements username and password (or an existing Connect API token).
   The password is only used to obtain the Connect API token and is never
   stored. ACH Sync copies `ra_account.txt` to the Switch; when Retro Online is
   closed (hbmenu MTP), it also updates `config.ini` to enable
   RetroAchievements with that account. If Retro Online is open, it copies
   `ra_account.txt` and asks you to press **Settings → RetroAchievements →
   Import from ra_account.txt** once.
5. Press **Preparar logros de la biblioteca**. ACH Sync pulls `ra_cache`,
   mirrors the supported ROMs from the Switch SD over MTP (only new/changed
   files, the first run takes a moment), scans them, downloads missing game
   data and uploads only new/changed cache files. **Escanear ROMs** only reads
   and hashes the ROMs, without network or cache changes.
6. Play offline on the console. Later press **Sincronizar desbloqueos** to
   upload offline unlocks and refresh the cached session (Retro Online must be
   open for the MTP push).

Without MTP (or on Linux), select **Carpeta ra_cache local / SD montada** and
point it at the `switch/retro-online/ra_cache` folder on a mounted SD card (or
at a local `ra_cache` folder). A `ra_account.txt` with a valid Connect API
token must be next to `ra_cache`; in local mode the **Cuenta RA...** button can
obtain it once from your RetroAchievements username and password (only the
returned token is stored, never the password).

## Command line

Run from the extracted folder (Windows `python` or Linux `python3`). On Linux
install `python3-tk` for the GUI (`sudo apt install python3-tk` on Debian/Ubuntu).

```text
python ach_sync.py gui
python ach_sync.py scan --roms "E:\roms"
python ach_sync.py seed-all --roms "E:\roms" --dir "E:\switch\retro-online\ra_cache"
python ach_sync.py seed-all --roms "E:\roms" --dir "E:\ra_cache" --delay 0.5
python ach_sync.py sync  --dir "E:\switch\retro-online\ra_cache"
python ach_sync.py status --dir "E:\switch\retro-online\ra_cache"
python ach_sync.py reset --dir "E:\switch\retro-online\ra_cache" --game <hash>
python ach_sync.py login --dir "E:\ra_cache" --username YourUser
```

`seed-all` options: `--systems gb,gbc,nes,snes,gba,md,sms,gg,vb,n64,pmini`,
`--limit N`, `--refresh` (re-download cached games), `--retry-unmatched`,
`--dry-run`, `--account PATH`.

## How the cache is built

1. Hashing is done locally (no network): MD5 of the ROM with the same header
   handling as rcheevos (`iNES`/`FDS` 16-byte header for NES, 512-byte copier
   header for SNES, N64 byte-swapping to big-endian).
2. Each unique hash is sent to the RetroAchievements Connect API
   (`achievementsets` with the hash). Unknown hashes are remembered.
3. Recognized games get a `startsession` call and the raw responses are written
   to `sets_<hash>.json` and `session_<hash>.json`.
4. Retro Online reads those files from `sdmc:/switch/retro-online/ra_cache/`.

ROM hacks or modified dumps without a RetroAchievements database entry are
reported as unmatched; Saturn, Game & Watch and GameCube are not part of the
supported systems.

## Building from source

Windows (requires Python 3 with Tkinter and PyInstaller):

```powershell
py -m pip install pyinstaller
.\build_windows.ps1
```

Linux (source distribution; no build step needed):

```sh
python3 ach_sync.py gui
```

## Files

- `ach_sync.py` — GUI, CLI, library scanner/hasher and bulk seeder.
- `ach_core.py` — Credential handling, Connect API client, cache writer,
  pending unlock queue and session refresh.
- `ach_i18n.py` — Spanish/English interface strings and log-line translation.
- `mtp_sync.ps1` — Windows MTP helper (pull/push `ra_cache` with a hash
  manifest so unchanged files are skipped; `pull-roms` mirrors the supported
  SD ROM folders incrementally for local hashing).
- `assets/` — application icons.

## Credits

Uses the RetroAchievements Connect API and hashing rules from
[rcheevos](https://github.com/RetroAchievements/rcheevos) (see Retro Online's
credits). No ROMs, BIOS files or game data are included.
