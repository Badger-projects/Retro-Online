# Frequently asked questions (FAQ)

## Where do the ROMs go?

Each system has its own folder under `roms/` at the root of the SD card (`sdmc:/roms/`). Create the folder if it does not exist and copy your own backup copies there.

| System | Recommended folder | Accepted extensions | Notes |
| --- | --- | --- | --- |
| Game Boy / Color | `roms/gb`, `roms/gbc` | `.gb`, `.gbc`, `.dmg` | Game Boy Color is detected from the header |
| NES / Famicom | `roms/nes` | `.nes`, `.unf` | Must have an iNES or UNIF header |
| SNES | `roms/snes` | `.sfc`, `.smc`, `.fig`, `.swc` | Extensionless files inside `roms/snes` are also accepted |
| Game Boy Advance | `roms/gba` | `.gba` | HLE BIOS; no external BIOS needed |
| Mega Drive | `roms/megadrive`, `roms/genesis`, `roms/md` | `.md`, `.gen`, `.smd`, `.bin` | Inside `roms/saturn`, `.bin` files belong to their `.cue` sheets |
| Master System | `roms/sms`, `roms/mastersystem` | `.sms` | |
| Game Gear | `roms/gg`, `roms/gamegear` | `.gg` | |
| Virtual Boy | `roms/vb`, `roms/virtualboy` | `.vb`, `.vboy` | |
| Nintendo 64 | `roms/n64` | `.n64`, `.z64`, `.v64` | Big-endian, byte-swapped and word-swapped formats; up to 4 players |
| Saturn | `roms/saturn`, `roms/segasaturn` | `.chd`, `.cue`, `.iso`, `.mds`, `.ccd`, `.m3u` | A `.cue` needs its `.bin` files in the same folder |
| Game & Watch | `roms/gw`, `roms/gameandwatch` | `.mgw` | |
| Pokémon Mini | `roms/pokemini`, `roms/min` | `.min` | |
| GameCube | `roms/gc`, `roms/gamecube`, `roms/ngc` | `.iso`, `.gcm`, `.rvz`, `.wia`, `.ciso`, `.gcz` | Dolphin NX launcher; see below |

Filenames may include tags such as `(USA)` or `[T-En ...]`: Retro Online strips them to show a clean title. Two systems can have games with the same base name without conflicts; the library separates them by console.

## How do I copy ROMs to the SD card?

Three options:

1. **Card reader**: copy the folders straight to the SD root and put the card back in the console.
2. **Retro Online MTP server**: on the console, Settings → System → enable **MTP server (USB)** and connect the USB cable to the PC. The console appears as *Nintendo Switch 2* or *Nintendo Switch*; copy files into `SD Card/roms/...` and eject the device before unplugging. The full SD root is visible, including `Nintendo/Album` for screenshots. While MTP is connected, automatic sleep is disabled by default (**Settings → System → Keep awake with MTP**, yes); it is restored when you unplug the cable, disable the option or exit the app.
3. **Retro Online FTP server**: in Settings → System enable **FTP server** and connect the PC to the same network. The address is shown on screen (`ftp://IP:5000`); use an FTP client (FileZilla, WinSCP or the `ftp` command) with no username or password.

The library is scanned at startup. If you add ROMs while the app is open, close and reopen Retro Online, or enter and leave Settings while FTP/MTP are active. With an empty library, press `A` to rescan. No core restart or ROM conversion is needed.

## Where do covers go?

In `sdmc:/switch/retro-online/covers/<system>/<rom-base-name>.png`. For example, `roms/nes/Tetris (USA).nes` uses `covers/nes/Tetris (USA).png`. Folder keys are: `gb`, `gbc`, `nes`, `snes`, `gba`, `md`, `vb`, `n64`, `sms`, `gg`, `sat`, `gw`, `pmini` and `gc`. Recommended size: 360×360 square PNG.

The `tools/scrape-covers.ps1` (or `tools/scrape_covers.py`) script downloads covers from libretro-thumbnails and optimises them. It requires Python 3 and Pillow (`python -m pip install --user pillow`). Useful options:

```powershell
# Fill in missing covers for the ROMs on the SD card
powershell -ExecutionPolicy Bypass -File tools\scrape-covers.ps1

# Re-download everything
powershell -ExecutionPolicy Bypass -File tools\scrape-covers.ps1 -Force

# Use in-game snapshots instead of box art
powershell -ExecutionPolicy Bypass -File tools\scrape-covers.ps1 -Prefer snap
```

If there is no cover, the library draws its own illustration for the system. GameCube covers (`covers/gc/`) can be added manually.

## Where are saves, states and settings stored?

Everything lives in `sdmc:/switch/retro-online/`:

| Path | Contents |
| --- | --- |
| `config.ini` | Global settings and per-console profiles |
| `saves/<rom>.sav` | Battery save |
| `saves/<rom>.rtc` | Real-time clock (GB/GBC, SNES…) |
| `states/<rom>.slot0..3` | Manual suspend points (4) |
| `states/<rom>.auto` | Automatic suspend point |
| `states/<rom>.resume` | Automatic resume state |
| `states/<rom>.thumb*` | State thumbnails |
| `covers/<system>/<rom>.png` | Covers |
| `favorites.txt` | Favourites (one base name per line) |
| `recent.txt` | Recently played games |
| `lang/*.json` | Extra or custom translations |
| `retro-online.log` | Diagnostic log (rotated to `.old`) |

To back up your data, copy the whole `switch/retro-online/` folder (except the NRO if you are reinstalling it). GameCube/Dolphin NX saves live in `switch/dolphin/` and are managed by Dolphin.

## GameCube: setting up Dolphin NX

GameCube is not emulated inside Retro Online: the library uses it as a launcher for **Dolphin NX**.

1. Install Dolphin NX on the SD card:
   - Switch 2: `sdmc:/switch/dolphin/dolphin-nx2.nro` (release 1.2.5 or newer).
   - Switch 1: `sdmc:/switch/dolphin/dolphin.nro`.
2. Copy your discs to `sdmc:/roms/gc/` (`.iso`, `.gcm`, `.rvz`, `.wia`, `.ciso` or `.gcz`). `.gcq` files from other applications are not standard ISOs and are not accepted.
3. Launch **Retro Online from hbmenu with full memory** (not applet mode). Use kaiHEN on Switch 2; on Switch 1 use hbmenu's full application mode.
4. In the library press `Y` → **GameCube** → choose the game → `A`. Retro Online saves the recent entry and starts Dolphin NX directly with that disc.
5. Controllers, memory card, states, resolution and video settings are configured inside Dolphin NX. Leaving Dolphin returns to hbmenu.

If pressing `A` shows *"Dolphin NX is not installed"*, check the NRO path. If it shows *"Open Retro Online from hbmenu to launch Dolphin NX"*, the app was not started with hbmenu's chain-load environment; close it and open it again from hbmenu. If Dolphin shows an applet-mode warning, launch it with full memory.

## Multiplayer: Game Link, LDN and netplay

### Game Boy / Game Boy Color (Gambatte)

- **Network (TCP)**: in Settings → Connection choose **Server** on one console (it creates the connection) or **Client** on the other and enter the server's IP. Both use the same port (56400 by default). Open a Game Link-compatible game on both.
- **Local wireless (LDN, no router)**: choose **Local · create room** on one console and **Local · search room** on the other. Room status appears in Settings → Connection.

### Game Boy Advance (mGBA)

In Settings → Connection choose **Server** or **Client** and enter the server IP/port. Local LDN modes are for Game Boy/Color only.

### 2-player netplay (NES, SNES, Mega Drive, Master System, Game Gear and Saturn)

1. Both consoles must have **the same ROM** (same system, size and hash) and be on the same network or have the port reachable.
2. On the host console: Settings → Connection → **Server** (player 1). Note its local IP, shown on the same screen.
3. On the other console: Settings → Connection → **Client** (player 2) and enter the host IP. The port must match (56400 by default).
4. Open the game on both. The host waits and the guest connects; once the handshake finishes, the synchronised session starts.
5. The host's save is authoritative: if the battery saves differ, it is sent to the guest on connect.
6. `ZL+ZR` pauses for both players. `B` cancels the wait before connecting. If one side leaves, the other returns to the library with a notification.

Tips: use a stable local network (router or hotspot); the initial delay is 1 frame and only grows if the network needs it. For single-player use, set **Connection mode = Off** before launching one of these systems, or the app will wait for the other player. Netplay is not available for GB/GBC/GBA/Virtual Boy/N64/Game & Watch/Pokémon Mini/GameCube.

## How do I connect two, three or four controllers?

Pair the controllers in the Switch controller menu before opening Retro Online. The first controller detected by the app is controller 1 (UI and player 1), the next ones are players 2-4. They are detected automatically even if connected while the app is open.

Four-player games work with 3-4 pads connected:
- **N64**: all four controller ports are enabled natively.
- **NES**: Four Score is enabled automatically for players 1-4.
- **SNES**: Multitap is enabled on port 1 (players 1-4); port 2 mirrors player 2 for standard two-player games.
- **Mega Drive**: Teamplayer is enabled automatically when 3-4 pads are connected (use it for Teamplayer-compatible games; 4-Way Play-only titles are not selected automatically yet).
- **Master System**: Master Tap is enabled automatically when 3-4 pads are connected.

Game Gear and Virtual Boy are single-player local. On Game Boy/Color multiplayer works through Game Link. For GameCube, configure controllers inside Dolphin NX.

## How do I use RetroAchievements?

1. RetroAchievements' Connect API (used by rcheevos and Retro Online) needs the **Connect API token** returned by a login with username and password, not the Web API key shown on the account settings page. The easiest way is the separate **ACH Sync** project ([Badger-projects/ACH-Sync](https://github.com/Badger-projects/ACH-Sync)): in the GUI choose your `ra_cache` folder and press **RA account...**, or from an ACH Sync checkout run
   ```text
   python ach_sync.py login --dir "E:\ruta\ra_cache"
   ```
   It asks for your RetroAchievements username and password (the password is hidden and never stored), logs in once and writes `ra_account.txt` next to `ra_cache`. (`login` also accepts `--username` and `--out RUTA`.) You can also reuse a Connect API token saved by another rcheevos frontend, or place a `ra_account.txt` with:
   ```text
   usuario=YourUsername
   token=YourConnectApiToken
   ```
2. Copy `ra_account.txt` to `sdmc:/switch/retro-online/ra_account.txt` or the SD root as `sdmc:/ra_account.txt` (via MTP, FTP or card reader). Start Retro Online (or press **Settings → RetroAchievements → Import from ra_account.txt**); it fills the username/token and enables RetroAchievements automatically. `ra_token.txt` with a single token line also works when the username is already set.
   You can still type them in **Settings → RetroAchievements** with the on-screen keyboard or edit `config.ini` under `[retroachievements]`.
3. Start a supported game. The **Status** row shows **Connected: your name** and **Game progress** shows unlocked/total achievements. Press `ZL+ZR` and choose **Achievements** to see the full list, or open it from Settings → RetroAchievements → **View achievements**.

Supported systems: Game Boy/Color, NES/Famicom, SNES/Super Famicom, Game Boy Advance, Mega Drive/Genesis, Master System, Game Gear, Virtual Boy, Nintendo 64 and Pokémon Mini. Sega Saturn, Game & Watch and GameCube (Dolphin NX) are not identified yet. Identified games are matched by the ROM hash and core memory map; ROM hacks or modified dumps may not match.

**Hardcore mode** (Settings → RetroAchievements → **Hardcore mode**) disables suspend points, rewind and automatic resume while active; enabling it during a game resets the system, and unlocks are sent as hardcore. Softcore unlocks remain tracked separately. **Unofficial achievements** toggles unofficial achievements.

**Why does "Warning: Unknown Emulator" (hardcore unlocks cannot be earned) appear, and why are unlocks softcore?** RetroAchievements treats clients whose User-Agent it has not registered as unknown: it adds a zero-point server notice (achievement ID 101000001) and automatically downgrades unlock requests to softcore. This is a RetroAchievements policy, not an app setting; even with **Hardcore mode = Yes**, an unregistered client only earns softcore and the two modes cannot be converted retroactively. Retro Online hides these server notices from the achievement list and toasts (they still appear in the log as `ra: aviso del servidor:`). To register the client, send a DM to RAdmin on RetroAchievements with the exact User-Agent `RetroOnline/1.1.0 (Nintendo Switch) rcheevos/12.5`; casual registration removes the notice, while hardcore credit requires RetroAchievements' separate hardcore verification.

**Unlock popup and screenshots**: unlocks show a minimal square card in the top-right corner with the achievement title and points. With **Settings → RetroAchievements → Screenshot on unlock** enabled (default), the card also shows a thumbnail of the game frame at unlock (with a small star badge) and saves a 1280x720 screenshot to the Switch Album (`Nintendo/Album`, via `caps:su`). If the album service fails, PNG captures are written to `sdmc:/switch/retro-online/screenshots/`. Turn the setting off to keep the star-only card and avoid writing screenshots.

**Resetting a game locally**: open the achievement list (Pause → Achievements, or Settings → RetroAchievements → View achievements) and press `Y` → **Reset achievements**. It clears local unlocks, the progress snapshot and pending uploads for the current game and writes an empty cached session so you can earn them again offline (useful for testing or replaying). This does **not** change your RetroAchievements account; to re-earn them on your account, reset that game's progress on the RetroAchievements website (game page → progress percentage/medal → Manage Progress → reset), then press **Sync unlocks** in ACH Sync (or run `python ach_sync.py sync --dir <ra_cache>` from an ACH Sync checkout) to refresh the local cache. The ACH Sync `reset` command performs the same local reset from the PC.

**Offline use**: the first time you open a game with internet, Retro Online caches the account login, game achievement data and your unlocked list in `sdmc:/switch/retro-online/ra_cache/`. If there is no connection later, it logs in and loads the game from that cache, shows the achievements already unlocked on your account (plus ones earned locally), and shows **Offline** in Settings. Unlocks earned while offline are written to local files and retried/uploaded automatically when the connection returns, even after restarting the app. A game needs one online load (or a PC-seeded cache) before it can load offline. Check **Settings → System → View log** for `ra:` lines if something does not connect.

**Can I use RetroAchievements without 90DNS or without connecting the Switch to the internet?** Yes. Retro Online works with a local achievement cache, so the console needs neither DNS changes nor internet access; only the PC does. Download the separate [**ACH Sync v1.0.0**](https://github.com/Badger-projects/ACH-Sync/releases/tag/v1.0.0) release on the PC, enable **Settings → System → MTP server** in Retro Online, connect the Switch by USB and press **Set up Switch account** (first time) and **Prepare library achievements** in ACH Sync; after playing offline, press **Sync unlocks** to upload pending unlocks and refresh the console cache. See the [README section](README.md#offline-retroachievements-without-90dns) and the [English](https://github.com/Badger-projects/ACH-Sync/blob/main/GUIDE.md) / [Spanish](https://github.com/Badger-projects/ACH-Sync/blob/main/GUIA.md) ACH Sync guides.

**Keeping the console offline (ACH Sync)**: the console never needs internet. The separate **ACH Sync** app ([Badger-projects/ACH-Sync](https://github.com/Badger-projects/ACH-Sync), release [`v1.0.0`](https://github.com/Badger-projects/ACH-Sync/releases/tag/v1.0.0)) pulls the cache over MTP from Retro Online (or works on a mounted SD `ra_cache` on Linux), fills it from a local ROM folder, and uploads offline unlocks. In its GUI on Windows leave **ROMs on the Switch (MTP)** and **Switch cache over MTP** selected (Retro Online open) and press **Prepare library achievements**: ACH Sync mirrors the supported ROMs from the console SD to a local temp folder incrementally to hash them, so you do not need to copy ROMs to the PC or use the file picker with an MTP device. **Sync unlocks** uploads `pending.txt`/`unlocks_*.txt`, refreshes the cached session and pushes the updated cache back; cached games without pending unlocks are skipped automatically (use `sync --all` in the CLI only if you want to refresh every cached game). The interface can be switched between Spanish and English with the **ES / EN** buttons; use **Local ROM folder** if you keep a local copy. If pushes fail, make sure Retro Online is open rather than the separate MTP app. With `host=http://127.0.0.1` under `[retroachievements]` in `config.ini`, offline cache fallback is immediate instead of waiting for a network timeout.

Single-game commands (from an ACH Sync checkout; use `python ach_sync.py` on Windows or `python3 ach_sync.py` on Linux):
```text
python ach_sync.py seed --dir "E:\ruta\ra_cache" --game 67b770405f7b87589e0342513b25fe9b
python ach_sync.py sync --dir "E:\ruta\ra_cache"
python ach_sync.py status --dir "E:\ruta\ra_cache"
```
`seed` downloads the account login, achievement set and start session for a game hash (or `--log`/`--last` from the console log) into `ra_cache`. `sync` uploads pending unlocks and refreshes sessions. On Linux, select the mounted SD `ra_cache` folder in ACH Sync; on Windows use MTP or a local cache folder.

**Whole-library setup**: ACH Sync scans a local ROM library (`E:\ruta\roms`) and prepares the cache for every game recognized by RetroAchievements (Game Boy/Color, NES, SNES, GBA, Mega Drive/Genesis, Master System, Game Gear, Virtual Boy, Nintendo 64 and Pokémon Mini). The scan is offline; only recognized hashes are queried, `achievementsets`/`startsession` are cached per game, already-cached games are skipped, and hashes RetroAchievements does not know are remembered in `ach_sync_state.json` (tick **Retry unrecognized ROMs** or use `--retry-unmatched` later). Requests are throttled (`--delay`, default 0.5 s) and retry with backoff on HTTP 429/5xx. ROM hacks or modified dumps without a RetroAchievements entry are reported as unmatched. CLI on any PC:
```text
python ach_sync.py seed-all --roms "E:\ruta\roms" --dir "E:\ruta\ra_cache" --delay 0.5
```
On Windows, run `ACH Sync.exe` from the [ACH Sync release](https://github.com/Badger-projects/ACH-Sync/releases), or run `python ach_sync.py gui` from an ACH Sync checkout. On Linux install `python3-tk` and run `python3 ach_sync.py gui`. Step-by-step guides with screenshots are in the [English guide](https://github.com/Badger-projects/ACH-Sync/blob/main/GUIDE.md) and [Spanish guide](https://github.com/Badger-projects/ACH-Sync/blob/main/GUIA.md), and inside the release packages.

## Why is a game missing from the library?

- Check that the file is in the right folder with an accepted extension (table above).
- GameCube `.iso`/`.gcm` files must carry the GameCube disc signature; an `.iso` from another system in `roms/gc` is ignored.
- NES files need a valid iNES/UNIF header.
- Close and reopen Retro Online after copying files, or enter and leave Settings while MTP/FTP are active.
- Check Settings → System → **View diagnostic log** if something fails at launch.

## How do I update Retro Online?

Copy the new NRO as `sdmc:/switch/retro-online/retro-online.nro.new` (via MTP, FTP or card reader). When Retro Online is in the library it offers to install it and restart; you can also open **Settings → System → Apply update**. On Switch the running `retro-online.nro` is locked, so the app stages the new file as `retro-online.next.nro`, chainloads it through hbmenu, copies it over `retro-online.nro` at startup and restarts into the canonical NRO. It needs hbmenu's NextLoad support (normal full-memory hbmenu launches). The old NRO is kept as `retro-online.nro.old` until the next update; temporary `.next`/`.installing` files are removed automatically.

If you are updating from an old build whose own updater still tries to rename the running NRO, install the new NRO once manually (or delete the old NRO before copying the new one while the app is closed).

## Where is the log if a game crashes?

In `sdmc:/switch/retro-online/retro-online.log`. You can open it from Settings → System → **View diagnostic log**. If the app closed unexpectedly, a yellow warning appears in the library on next launch and the log keeps the previous session's steps. Copy the file before clearing it if you need to report the issue.

## Can I add languages?

Yes. Without rebuilding: create `sdmc:/switch/retro-online/lang/fr.json` (for example) with the structure `{ "fr": { "language.name.fr": "Français", "key": "text" } }`. Missing keys fall back to Spanish. To embed a language in the NRO, add the block to `retro-online/romfs/lang/strings.json` and rebuild.

Values support `%s` and `%d` format placeholders.
