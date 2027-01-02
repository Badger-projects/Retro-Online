# ACH Sync — User Guide

**Language:** [Español](GUIA.md) · English

**ACH Sync** is the PC companion for **Retro Online**'s offline
RetroAchievements mode. It prepares the achievement cache for your whole ROM
library on the PC, copies it to the Switch over USB (MTP), and later uploads
unlocks earned offline. **The console never needs internet access**: only the
PC does.

Current version: **1.0.0** · Interface available in **Spanish and English**
(**ES / EN** buttons in the top-right corner).

> Screenshots in this guide use demo data (`DemoPlayer`, `D:\roms`). They do
> not contain ROMs, tokens or real account data.

## Screenshots

### Main window (Spanish)

![ACH Sync main window in Spanish: Switch connected, ROMs on the Switch over MTP and library preparation log](screenshots/01-principal-es.png)

### Main window (English)

![ACH Sync main window in English: Switch connected over MTP and library prepare/sync log](screenshots/02-principal-en.png)

### Set up the account on the Switch

![Set up RetroAchievements on the Switch dialog with username and password or Connect API token option](screenshots/03-configurar-cuenta-es.png)

## What you need

- A **Windows 10/11** PC (MTP mode) or **Linux** (local mode with a mounted SD
  card; MTP is only available on Windows).
- A USB data cable and the Switch running **Retro Online**. The hbmenu MTP app
  also works for the initial account setup while Retro Online is closed.
- Internet access **on the PC only** to query RetroAchievements.
- A RetroAchievements account and its **Connect API Token** (the app obtains
  it once with your username and password; the password is never stored).

Nothing needs to be installed on the console, and you do not need to copy ROMs
to the PC by hand or have Windows Explorer see the Switch as a drive.

## First-time setup (Windows)

1. Download `ach-sync-v1.0.0-windows.zip`, extract it anywhere and run
   **ACH Sync.exe**.
2. Connect the Switch by USB and open **Retro Online** on the console. ACH Sync
   detects it automatically over MTP every few seconds; the top bar shows the
   state (`Switch connected · Retro Online open`) and the detected
   RetroAchievements account. After plugging in the cable, press **Detect
   Switch** if needed.
3. Pick the language with the **ES / EN** buttons in the top-right corner. The
   app starts in the system language and remembers your choice.
4. **Account setup (first time only):** press **Set up Switch account**
   (**Configurar cuenta Switch** in Spanish), enter your RetroAchievements
   username and password (or paste an existing Connect API Token) and press
   **Send to the Switch**.
   - The password is only used to obtain the token and is **never stored**.
   - `ra_account.txt` is copied to the console.
   - If Retro Online is open, press once on the console **Settings →
     RetroAchievements → Import from ra_account.txt** (Spanish: **Ajustes →
     RetroAchievements → Importar desde ra_account.txt**).
   - If Retro Online is closed (hbmenu MTP), ACH Sync also updates `config.ini`
     so the account is enabled automatically.
5. **ROM source:** on Windows, **ROMs on the Switch (MTP)** is selected by
   default. ACH Sync reads the supported ROM folders from the console's SD card
   over MTP and keeps a local temporary copy to compute their hashes; on later
   runs only new or changed files are read. You do not need to use the Windows
   file picker with the Switch or copy ROMs to the PC.
   - If you prefer a PC folder, select **Local ROM folder** and choose a folder
     with the same layout as Retro Online (`gb`, `gbc`, `nes`, `snes`, `gba`,
     `md`, `sms`, `gg`, `vb`, `n64`, `pokemini`...).
   - Supported systems: Game Boy, Game Boy Color, NES/Famicom, SNES/Super
     Famicom, Game Boy Advance, Mega Drive/Genesis, Master System, Game Gear,
     Virtual Boy, Nintendo 64 and Pokémon Mini. GameCube, Saturn and Game & Watch
     folders are ignored.
6. With **Switch cache over MTP** selected (default), press **Prepare library
   achievements** (**Preparar logros de la biblioteca** in Spanish). ACH Sync:
   1. checks the Switch cache over MTP and downloads only missing or changed
      files;
   2. reads ROMs from the SD card over MTP (only new or changed files);
   3. computes the same hashes as Retro Online/rcheevos;
   4. queries RetroAchievements for each recognized game and downloads its set
      and session (`sets_<hash>.json`, `session_<hash>.json`);
   5. uploads only new or changed cache files back to the console.

   The bottom log and status bar show live progress. The first run with the
   whole library may take a few minutes; later runs are much faster. Games
   RetroAchievements does not recognize (ROM hacks, modified dumps, etc.) are
   skipped and remembered so they are not queried again.
7. You can now play **offline** on the Switch. When finished, eject the Switch
   safely in Windows before unplugging the cable.

## Daily use

- **Sync unlocks** (**Sincronizar desbloqueos**): with Retro Online open and
  the cable connected, press this button. ACH Sync checks the cache over MTP,
  uploads pending items from `pending.txt` and local unlocks, refreshes the
  session for affected games and copies the updated cache to the console.
  Cached games with no pending unlocks are **skipped automatically** without
  calling RetroAchievements; the log reports how many were skipped. If an
  achievement is already unlocked on the account, it is not uploaded again.
- **Scan ROMs** (**Escanear ROMs**): only reads and hashes ROMs without
  contacting RetroAchievements or modifying the cache. Useful to check that
  the console sees your ROMs.
- **Stop** (**Detener**): cancels the current operation. If a download or
  preparation is interrupted, repeating it resumes where it left off.

### Buttons and options

| Element | Purpose |
| --- | --- |
| **Detect Switch** | Forces an immediate MTP detection. |
| **ROMs on the Switch (MTP)** | Reads ROMs from the console SD card (default on Windows). |
| **Local ROM folder** | Uses a ROM folder on the PC or a mounted SD card. |
| **Switch cache over MTP** | Works directly with the console's `ra_cache` (Retro Online must be open to push changes). |
| **Local ra_cache folder / mounted SD** | Uses a local or mounted SD `ra_cache` folder (Linux or no-MTP mode). |
| **Include Nintendo 64** | Includes (checked) or excludes the `n64` folder when reading and preparing the library. |
| **Retry unrecognized ROMs** | Re-checks hashes RetroAchievements did not recognize before. |
| **Re-download already cached games** | Forces downloading sets/sessions even if they already exist in the cache. |
| **Prepare library achievements** | Downloads missing sets/sessions and updates the cache. |
| **Sync unlocks** | Uploads offline unlocks and refreshes only affected games. |
| **Scan ROMs** | Analyzes ROMs and shows hashes and per-system counts, without network. |
| **Set up Switch account** | Copies `ra_account.txt` to the console and, if closed, updates `config.ini`. |
| **RA account...** | In local mode, obtains/validates the Connect API Token and saves it next to `ra_cache`. |

## Where data is stored

- **On the Switch:** `sdmc:/switch/retro-online/ra_cache/` (achievement cache)
  and `ra_account.txt` / `config.ini` in `sdmc:/switch/retro-online/`. Offline
  unlocks live in `unlocks_<hash>.txt` and `pending.txt`.
- **On the PC:** the temporary working copy is in `%TEMP%\ach-sync`
  (`ra_cache`, `switch_roms`, `ra_cache_manifest.json`). It can be deleted when
  no operation is running; the next run downloads what it needs again.
- **Preferences:** `%APPDATA%\ach-sync\config.json` on Windows
  (`~/.config/ach-sync/config.json` on Linux). It stores folders, mode, options
  and language; **it never stores passwords or tokens**.

## Local mode and Linux

On Linux (or Windows without MTP), select **Local ra_cache folder / mounted
SD** and **Local ROM folder**. Point to the `ra_cache` folder (for example on
a mounted SD card) and press **RA account...** the first time to obtain the
token. On Linux install Tkinter (`sudo apt install python3-tk` on
Debian/Ubuntu) and run `./ach_sync.sh` or `python3 ach_sync.py gui`.

There is also a command-line interface (`--lang es|en` is supported):

```text
python ach_sync.py gui
python ach_sync.py scan --roms "D:\roms"
python ach_sync.py seed-all --roms "D:\roms" --dir "D:\ra_cache" --delay 0.5
python ach_sync.py sync --dir "D:\ra_cache"
python ach_sync.py sync --all --dir "D:\ra_cache"
python ach_sync.py status --dir "D:\ra_cache"
python ach_sync.py reset --dir "D:\ra_cache" --game <hash>
python ach_sync.py login --dir "D:\ra_cache" --username YourUser
```

`sync` only contacts games with pending unlocks; use `sync --all` only if you
want to refresh the whole cache.

## Troubleshooting

- **"Retro Online is closed on the console":** open Retro Online on the Switch
  and wait for the library before pushing the cache or syncing unlocks. The
  hbmenu MTP app also works for account setup.
- **"Switch not detected over MTP":** check that the cable supports data, the
  console is unlocked, Retro Online (or the MTP app) is open, and Windows has
  finished setting up the device. Try another USB port and press **Detect
  Switch**.
- **Windows Explorer cannot pick a folder inside the Switch:** that is normal;
  MTP is not exposed as a drive. You do not need it: leave **ROMs on the Switch
  (MTP)** selected and ACH Sync reads the SD card itself.
- **"RetroAchievements busy (HTTP 429)" or "Login failed: HTTP 429":** this is
  RetroAchievements' temporary request rate limit, not a problem with your
  account or token. The app retries a few times; if it persists, wait a few
  minutes and try again without hammering the button.
- **"RetroAchievements rejected the credentials":** check the username and
  Connect API Token. The Connect API Token is not the website Web API Key;
  press **Set up Switch account** again or use the `login` command to obtain a
  new one.
- **Missing games or unrecognized ROMs:** RetroAchievements may not know that
  hash (ROM hack, patched translation, modified dump), or the system may not be
  supported (GameCube, Saturn and Game & Watch are excluded). Tick **Retry
  unrecognized ROMs** if you want to test them again.
- **First preparation is slow:** it is copying ROMs from the SD card over MTP
  and hashing them; watch the log and status bar. Later runs only process new
  or changed files.
- **Sync unlocks seems to do nothing:** when no games have pending unlocks it
  finishes quickly and reports `skipped without pending unlocks`. That is
  expected.

## Credits and notes

ACH Sync uses the RetroAchievements Connect API and the rcheevos hashing rules
(the same ones used by Retro Online). It includes no ROMs, BIOS files or game
data. See `README.md` and `CHANGELOG.md` for technical details and the change
history.
