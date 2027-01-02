# Retro Online

**Retro Online** is a multi-console frontend for **Nintendo Switch 2 (kaiHEN / hbmenu)** and **Nintendo Switch 1 (Atmosphere / hbmenu)** with its own interface inspired by classic console retro apps: cover library, per-system settings profiles, remappable controls, save states, rewind, RetroAchievements, local/online link and built-in FTP and MTP servers.

![Retro Online splash screen](docs/screenshots/splash.png)

| Library | Console selector |
| --- | --- |
| ![GameCube-filtered library](docs/screenshots/biblioteca-gamecube.png) | ![Console dropdown](docs/screenshots/selector-consola.png) |

Current version: **1.1.0**.

> **Offline console or no 90DNS?** RetroAchievements does not require internet access on the Switch. Use the separate **[ACH Sync](https://github.com/Badger-projects/ACH-Sync)** PC companion (separate repository and release) to prepare the achievement cache over USB MTP and upload offline unlocks later. See [Offline RetroAchievements without 90DNS](#offline-retroachievements-without-90dns) and the ACH Sync guides: [English](https://github.com/Badger-projects/ACH-Sync/blob/main/GUIDE.md) · [Español](https://github.com/Badger-projects/ACH-Sync/blob/main/GUIA.md).

## Supported systems

| System | Core | Extensions | SD folder | Notes |
| --- | --- | --- | --- | --- |
| Game Boy / Game Boy Color | Gambatte | `.gb` `.gbc` `.dmg` | `roms/gb`, `roms/gbc` | Battery save, RTC, save states, network and LDN Game Link |
| NES / Famicom | FCEUmm | `.nes` `.unf` | `roms/nes` | Battery save, save states, up to 4 players (Four Score), netplay |
| SNES / Super Famicom | Snes9x | `.sfc` `.smc` `.fig` `.swc` (and extensionless files in `roms/snes`) | `roms/snes` | Battery save, RTC, save states, up to 4 players (Multitap), netplay |
| Game Boy Advance | mGBA | `.gba` | `roms/gba` | Battery save, save states, network Game Link |
| Mega Drive / Genesis | Genesis Plus GX | `.md` `.gen` `.smd` `.bin` | `roms/megadrive`, `roms/genesis`, `roms/md` | Battery save, save states, up to 4 players (Teamplayer when 3-4 pads are connected), netplay |
| Master System | Genesis Plus GX | `.sms` | `roms/sms`, `roms/mastersystem` | Battery save, save states, up to 4 players (Master Tap when 3-4 pads are connected), netplay |
| Game Gear | Genesis Plus GX | `.gg` | `roms/gg`, `roms/gamegear` | Battery save, save states, netplay |
| Virtual Boy | Beetle VB | `.vb` `.vboy` | `roms/vb`, `roms/virtualboy` | Battery save, save states |
| Nintendo 64 | Mupen64Plus-Next + GLideN64 | `.n64` `.z64` `.v64` | `roms/n64` | Up to 4 players; kaiHEN JIT on Switch 2 and libnx JIT on Switch 1; battery save, save states |
| Sega Saturn | Yabause | `.chd` `.cue` `.iso` `.mds` `.ccd` `.m3u` | `roms/saturn`, `roms/segasaturn` | Battery save, save states, netplay; no rewind |
| Game & Watch | gw-libretro | `.mgw` | `roms/gw`, `roms/gameandwatch` | Battery save; no states or rewind |
| Pokémon Mini | PokeMini | `.min` | `roms/pokemini`, `roms/min` | Battery save; built-in FreeBIOS |
| GameCube | Dolphin NX (external) | `.iso` `.gcm` `.rvz` `.wia` `.ciso` `.gcz` | `roms/gc`, `roms/gamecube`, `roms/ngc` | Launched from the library; requires Dolphin NX |

Both **Switch 2** and **Switch 1** builds include every system above. On Switch 1, Nintendo 64 uses the libnx JIT API and is intended for full-memory (hbmenu title override) sessions. GameCube uses the Dolphin NX launcher (`dolphin-nx2.nro` on Switch 2, `dolphin.nro` on Switch 1).

## Features

### Library
- Automatic scanning of `roms/*` with clean titles derived from filenames (region tags and brackets stripped) and system detection by extension and header.
- Cover grid with box art or a built-in system illustration when no cover is available; covers live in `covers/<system>/<game>.png`.
- **A-Z** or **Recent** sorting, **favourites** (always pinned first), and a sidebar with **Library**, **Suspend points**, **Settings** and **Console**.
- Visual console dropdown (only systems with games are listed) and quick cycling with left/right.
- Per-console profiles remember sorting, favourites-only filter and settings.
- Touch drag with inertia and snap to the nearest row.

### Gameplay
- Fullscreen view with dotted background, integer scaling (*pixel perfect*), native aspect, 4:3 or 16:9.
- Shaders: **Sharp**, **Smooth**, **Scanlines**, **LCD grid** and **Pixel Transparency** (adjustable strength), plus optional LCD ghosting for Game Boy/Color.
- Optional FPS counter and stereo audio, resampled from each core's native rate to 48 kHz.
- **NSO-style rewind**: a snapshot every 2 s (up to 8, ~16 s) with a thumbnail; `ZL` opens the timeline, left/right previews the selected position full-screen, `A` restores and `B` cancels.
- **Fast forward** while holding `ZR` (4x, muted).
- **Pause menu** with `ZL+ZR`: Continue, Load/Create suspend point, Restart game, RetroAchievements list, Settings and Exit to library.
- **Save states**: 4 manual slots with thumbnail and date, an automatic suspend point and a resume state saved on exit. States are validated against the ROM and core before loading.
- **Battery saves** `.sav` and RTC `.rtc` flushed periodically and on exit; GameCube memory cards are handled by Dolphin NX.

### Controllers and players
- Up to 4 controllers: pad 1 drives the UI and player 1, pads 2-4 drive players 2-4. Four-player support is automatic: N64 uses its four native ports, NES enables Four Score, SNES enables the Multitap, Mega Drive enables Teamplayer and Master System enables Master Tap when 3-4 pads are connected. Game Gear and Virtual Boy are single-player local.
- Full remapping per console on the **controller diagram** or in **list** view, including Turbo, Rewind and Fast-forward actions.
- D-pad or left stick as the D-pad; analog sticks and triggers for N64.
- GameCube controllers are configured inside Dolphin NX.

### Settings
- Separate profile per console (`[console.<system>]`) plus a global **All** profile for Display, Color, Sound, Controls and Library.
- **Display**: scaling mode, shader, intensity, LCD ghosting, FPS counter.
- **Color**: 12 Game Boy palettes and GBC color correction.
- **Sound**: volume.
- **Controls**: diagram or button list, with connected controller detection.
- **Library**: sort order, favourites-only and resume on open.
- **System**: language (ES/EN), resume on open, FTP server, MTP server, keep awake with MTP, log viewer/clear, last session status and NRO update.
- **Connection**: connection mode (off, server, client, local room or search room), port 56400–56409, server IP and local IP.
- **RetroAchievements**: enable/disable, username and Connect API token, hardcore mode, unofficial achievements, screenshot on unlock, connection status/progress, achievement list and reconnect.

### RetroAchievements
- Built on **rcheevos 12.5** (`rc_client`), with achievement checks running every emulated frame and unlocks uploaded to RetroAchievements.
- **Setup**: RetroAchievements' Connect API (used by rcheevos and this app) needs the **Connect API token** returned by a login with your username and password, not the Web API key shown on [retroachievements.org/settings](https://retroachievements.org/settings). The PC helper creates it without storing your password:
  The easiest way is the separate **ACH Sync** companion project ([Badger-projects/ACH-Sync](https://github.com/Badger-projects/ACH-Sync)): press **RA account...** in the app or, from an ACH Sync checkout, run
  ```text
  python ach_sync.py login --dir <ra_cache_dir>
  ```
  It asks for your username/password (password hidden), calls `login2` once and writes `ra_account.txt` next to `ra_cache`. Then import that file on the console. You can also enter the username and token in Settings → RetroAchievements and enable it. No password is stored on the console.
- **Account file (no typing)**: copy `ra_account.txt` into `sdmc:/switch/retro-online/` or the SD root (`sdmc:/ra_account.txt`), for example:
  ```text
  usuario=TuUsuario
  token=TuTokenDeConexion
  
  ```
  Two plain lines (`usuario` then `token`) also work; `ra_token.txt` is accepted too (a single line uses the token if the username is already configured). The file is imported automatically at startup when username/token are empty, or on demand with Settings → RetroAchievements → **Import from ra_account.txt**. The file is left untouched; no token is shown on screen or in the log.
- **Supported systems**: Game Boy/Color, NES/Famicom, SNES/Super Famicom, Game Boy Advance, Mega Drive/Genesis, Master System, Game Gear, Virtual Boy, Nintendo 64 and Pokémon Mini. Sega Saturn, Game & Watch and the external GameCube launcher are not identified yet.
- Unlocks and game completion appear as on-screen toasts and in the log. The pause menu and Settings both open the achievement list for the current game (locked/unlocked state, points and progress).
- **Hardcore mode**: disables suspend points, rewind and automatic resume loading/saving while active. Enabling it during a game resets the emulated system, as required by RetroAchievements. Achievements already earned in softcore are tracked separately from hardcore unlocks. RetroAchievements only credits hardcore unlocks from clients it has registered/approved for hardcore; unregistered clients (including Retro Online until accepted) get softcore unlocks and a server notice ("Warning: Unknown Emulator"). Server notices (achievement IDs from 101000001 up) are hidden from the list and toasts; the log still records `ra: aviso del servidor: ...`. To request registration, send a DM to RAdmin with the exact User-Agent, `RetroOnline/1.1.0 (Nintendo Switch) rcheevos/12.5`.
- **Unofficial achievements** can be shown with their own toggle. The Connect API token is stored in `config.ini` (plain text, like the other app settings).
- **Achievement popup and gallery capture**: unlocks appear as a minimal square card in the top-right corner (Steam/PC style) with the label, achievement title and points. With **Screenshot on unlock** enabled (default), the capture tile shows a thumbnail of the game frame at unlock with a small star badge, and the 1280x720 capture is saved to the Switch Album (`Nintendo/Album`). If the album service is unavailable on the running environment, captures fall back to PNG files in `sdmc:/switch/retro-online/screenshots/`. Disable the setting to keep the plain star tile and skip captures.
- **Local reset per game**: in the achievement list press `Y` → **Reset achievements** to clear local unlocks, local progress and pending award requests for that game and write an empty cached session, so it can be replayed/tested offline. Your RetroAchievements account is not modified; to re-earn achievements on your account, reset that game's progress on the RetroAchievements website first. The ACH Sync companion has the same operation in its GUI/CLI (`reset`).
- **Offline cache and sync**: after a successful online login/game load, the account login, game achievement sets, last session unlocks and local progress are cached under `sdmc:/switch/retro-online/ra_cache/`. Without internet the app logs in and loads the game from that cache, shows the achievements already unlocked on the account or locally, and marks the status as **Offline**. Unlocks earned offline are saved locally (`unlocks_<hash>.txt` + pending award requests in `pending.txt`); when the network returns, pending unlocks are retried and uploaded automatically, including after restarting the app. A game needs one online load first to populate its cache, or the ACH Sync companion can fill it without giving the console internet access:
  - The separate **ACH Sync** companion application ([Badger-projects/ACH-Sync](https://github.com/Badger-projects/ACH-Sync), its own repository and release) fills the cache for the whole ROM library without giving the console internet access, uploads offline unlocks, refreshes the cache and can pull/push `ra_cache` over MTP on Windows (reading the ROMs directly from the console SD over MTP by default) or work on a mounted SD card on Linux. It also handles single-game seed/reset/status, has a Spanish/English interface and the one-time Connect API token login. See the [English guide](https://github.com/Badger-projects/ACH-Sync/blob/main/GUIDE.md), [Spanish guide](https://github.com/Badger-projects/ACH-Sync/blob/main/GUIA.md) and [ACH Sync README](https://github.com/Badger-projects/ACH-Sync/blob/main/README.md).
  For a console kept fully offline, setting `host=http://127.0.0.1` under `[retroachievements]` makes the API attempts fail immediately and fall back to the cache without waiting for a network timeout.
- Network requests use the console's native TLS stack (system certificate store) on Switch and WinHTTP in the desktop harness.

### Offline RetroAchievements without 90DNS

Retro Online can show and unlock achievements entirely from its local cache. **No DNS changes (such as 90DNS) and no internet connection on the console are required**; only the PC needs internet access. This workflow is intended for users who cannot configure 90DNS or prefer to keep their console completely offline.

1. Install Retro Online and copy your ROMs as usual. On the console, turn on **Settings → System → MTP server** when connecting to a PC (while MTP is connected, automatic sleep is disabled by default).
2. On the PC, download [**ACH Sync v1.0.0**](https://github.com/Badger-projects/ACH-Sync/releases/tag/v1.0.0) from its own repository (Windows uses USB MTP; Linux works with a mounted SD card). Its guides are [English](https://github.com/Badger-projects/ACH-Sync/blob/main/GUIDE.md) and [Español](https://github.com/Badger-projects/ACH-Sync/blob/main/GUIA.md).
3. Connect the Switch by USB and open **Retro Online** with the MTP server on. For the first account setup you can also close Retro Online and use the hbmenu MTP app. Start ACH Sync, press **Set up Switch account** and enter your RetroAchievements username and password (or an existing Connect API token) once. The password is never stored; `ra_account.txt` is copied to the console and, when Retro Online is closed, `config.ini` is updated automatically. If Retro Online is open, press **Settings → RetroAchievements → Import from ra_account.txt** once on the console.
4. In ACH Sync leave **ROMs on the Switch (MTP)** and **Switch cache over MTP** selected (the defaults on Windows) and press **Prepare library achievements**. ACH Sync reads the supported ROMs from the console SD card over MTP, computes their hashes, downloads the login, achievement sets and sessions on the PC and copies `ra_cache` to the console. Keep Retro Online open during this step so ACH Sync can write the cache.
5. Play offline. Unlocked achievements are shown in game and saved locally (`unlocks_<hash>.txt` and `pending.txt`). Next time you connect to the PC, open Retro Online with MTP on and press **Sync unlocks** in ACH Sync: it uploads only games with pending unlocks, refreshes their sessions and updates the console cache. Cached games with nothing pending are skipped.
6. For a permanently offline console, setting `host=http://127.0.0.1` under `[retroachievements]` in `sdmc:/switch/retro-online/config.ini` makes network attempts fail immediately and fall back to the cache instead of waiting for a timeout.

The [ACH Sync project](https://github.com/Badger-projects/ACH-Sync) and the guides above cover the full workflow, screenshots, local/Linux mode and troubleshooting.

### Multiplayer and link

**Game Boy / Game Boy Color Game Link** (Gambatte):
- TCP network mode: **Server** / **Client** with configurable IP and port.
- **Local LDN** without a router: *Local · create room* / *Local · search room* between two consoles (Switch 2 and/or Switch 1).
- Status badges in-game and in the pause menu, connect/disconnect toasts and logging.

**Game Boy Advance Game Link** (mGBA):
- UDP network mode: **Server** / **Client** with configurable port and IP.

**2-player netplay** (NES, SNES, Mega Drive, Master System, Game Gear and Saturn):
- Both consoles run the same game and only controller inputs travel over the network; host is player 1 and guest is player 2.
- TCP protocol with `TCP_NODELAY`, a handshake that checks system, core, ROM size and hash, and battery save synchronisation (host save is authoritative).
- Adaptive input delay: starts at 1 frame and grows automatically if the network accumulates waits; short waits are absorbed by polling the socket every 1 ms.
- Shared pause (`ZL+ZR`), states/rewind/fast-forward disabled during the session, clean leave and disconnect handling.
- For single-player sessions, keep **Connection mode = Off** so the app does not wait for a peer.

### Network and files
- **Built-in FTP server** (Settings → System, port 5000): anonymous access to the SD root to copy ROMs, covers, saves or `config.ini` from a PC.
- **Built-in USB MTP server** (Settings → System): the console appears on a PC as an MTP device with read/write access to the full SD root (including `Nintendo/Album` for screenshots); it identifies as **Nintendo Switch 2** or **Nintendo Switch** depending on the build. While the MTP server is connected to a PC, automatic sleep is disabled by default (**Settings → System → Keep awake with MTP**); the previous sleep setting is restored when the cable is unplugged, the option is turned off or the app exits.
- **In-app update**: copy a new NRO as `retro-online.nro.new` and the app offers to install it. On Switch the update is staged as `retro-online.next.nro`, chainloaded through hbmenu, installed over `retro-online.nro` on first start and restarted automatically (the running NRO itself cannot be overwritten); temporary files are cleaned up on the canonical start.

### GameCube with Dolphin NX
- GameCube discs appear in the library as another console (own icon, cover or `GC` placeholder).
- Pressing `A` on a game saves history and chain-loads **Dolphin NX** with `--game <path>` through hbmenu's *NextLoad* mechanism.
- On Switch 2 it uses `sdmc:/switch/dolphin/dolphin-nx2.nro`; on Switch 1, `sdmc:/switch/dolphin/dolphin.nro`.
- Requires Dolphin NX installed and launching Retro Online from hbmenu with full memory; controllers, saves, memory cards, states and video are handled inside Dolphin.

### Languages and logs
- UI available in **Spanish** and **English**; extra translations can be added without rebuilding in `sdmc:/switch/retro-online/lang/*.json` (missing keys fall back to Spanish).
- Diagnostic log `retro-online.log` with startup, ROM/core loading, audio, memory, connections, errors and a periodic heartbeat; built-in viewer in Settings → System.
- Unexpected shutdown notice if the previous session did not finish cleanly (`session.lock`).

## Controls

### Library

| Button | Action |
| --- | --- |
| D-pad / stick | Move between covers (left in the first column opens the sidebar) |
| `A` | Launch game (or rescan if the library is empty) |
| `X` | Toggle A-Z / Recent sorting |
| `ZL` | Mark / unmark favourite |
| `Y` | Open / close console dropdown |
| `L` / `R` | Jump one row |
| `+` | Open Settings |
| `B` | Exit |

Touchscreen: tap the top-left icon for the console dropdown, tap a cover to select it and again to launch it, and drag vertically over the grid to scroll.

### In-game

| Switch button | Action |
| --- | --- |
| D-pad / left stick | D-pad |
| `A` / `B` | A / B buttons (default mapping) |
| `+` / `-` | Start / Select |
| `X` / `Y` | X / Y buttons or Turbo A / Turbo B depending on the system |
| `L` / `R` | Game L / R buttons |
| `ZL` (press) | Rewind timeline (left/right selects, `A` restores) |
| `ZR` (hold) | Fast forward 4x |
| `ZL` + `ZR` | Pause menu |

On N64 the left stick is the analog stick, the right stick maps the C buttons, `L`/`R` are the triggers and `ZL`/`ZR` is the Z trigger. On Mega Drive `-` is Mode and `L`/`R` are X/Z. Every mapping can be changed per console in Settings → Controls.

### Pause

Up/down selects **Continue**, **Load suspend point**, **Create suspend point**, **Restart game**, **Achievements**, **Settings** or **Exit to library**. `A` confirms; in Load/Create, up/down picks the slot and `A` loads or saves. In the Achievements screen up/down moves the selection, `L`/`R` pages and `B` goes back. `B` in the pause menu resumes the game.

## Installation

1. Download the package for your console from the **Retro Online v1.1.0** release:
   - `retro-online-v1.1.0-switch2.zip` → extract `switch/retro-online/retro-online.nro` to the SD root.
   - `retro-online-v1.1.0-switch1.zip` → same destination on the Switch 1 SD card.
2. Keep a single `retro-online.nro` inside `switch/retro-online/`.
3. Copy your ROMs to `roms/<system>/` (see the system table and the [FAQ](FAQ.md)).
4. For GameCube, install Dolphin NX in `switch/dolphin/` (`dolphin-nx2.nro` on Switch 2, `dolphin.nro` on Switch 1) and copy your discs to `roms/gc/`.
5. Launch **Retro Online** from hbmenu. Switch 2 requires kaiHEN; Switch 1 requires Atmosphere with hbmenu.
6. Optional: to use RetroAchievements on a console kept offline (without 90DNS or internet), download the separate **ACH Sync** release from https://github.com/Badger-projects/ACH-Sync/releases on the PC; see [Offline RetroAchievements without 90DNS](#offline-retroachievements-without-90dns) and the [ACH Sync guides](https://github.com/Badger-projects/ACH-Sync/blob/main/GUIDE.md) ([Español](https://github.com/Badger-projects/ACH-Sync/blob/main/GUIA.md)).

The app does not include ROMs, BIOS files or covers.

## Building

### Requirements
- MSYS2 at `C:\msys64` with `make`, `git`, `python` and devkitPro tools in `/opt/devkitpro`.
- **Switch 2**: devkitPro (`devkitA64`, `libnx`) + `switch-dev` + `ounce-devkit` (includes `libounce`, OunceVK and build rules in `$(DEVKITPRO)/libounce`).
- **Switch 1**: devkitPro (`devkitA64`, `libnx`) and Switch portlibs (SDL2, SDL2_image, SDL2_ttf, freetype, harfbuzz, libpng, libjpeg, libwebp, zlib, bzip2).
- Paths with spaces are not supported by devkitPro Makefiles; `tools/build.ps1` automatically creates a space-free junction under `%USERPROFILE%\homebrew`.

### Commands

```powershell
# Switch 2 (kaiHEN): builds and stages a copy in sd\switch\retro-online\
powershell -ExecutionPolicy Bypass -File tools\build.ps1

# Switch 2 clean build
powershell -ExecutionPolicy Bypass -File tools\build.ps1 -Clean

# Switch 1 (MSYS2, from retro-online/)
sh tools/build-switch1.sh
```

Cores in `third_party/<core>/` are built with their own `Makefile` (libraries go to `third_party/<core>/lib/` for Switch 2 and `lib/switch1/` for Switch 1). Outputs:

- Switch 2: `retro-online.nro`
- Switch 1: `retro-online-switch1.nro`

The NRO icon is generated with `tools/make-icon.ps1`; covers with `tools/scrape-covers.ps1` or `tools/scrape_covers.py` (requires Python 3 and Pillow).

### Desktop harness

`host/` contains a Windows test harness that runs the app with SDL2 and PC builds of the cores, with autopilot modes for library, settings, diagrams, netplay, MTP, the GameCube launcher and RetroAchievements (a local mock API can be selected with `RETRO_RA_HOST=http://127.0.0.1:<port>`). It is not part of the NRO.

## Repository layout

| Path | Contents |
| --- | --- |
| `retro-online/source/` | C++17 app: `app` (logic), `app_ui` (screens and diagrams), `core_host` (libretro frontend), `retroachievements` + `http_client`, `netplay`, `ldn_link`, `ftp_server`, `mtp_*`, `audio`, `input`, `gfx`, `settings`, `i18n`, `shader`, `fs_utils` |
| `retro-online/third_party/` | Bundled libretro cores, rcheevos 12.5 and their Makefiles |
| `retro-online/romfs/` | Translations (`lang/strings.json`), fonts and credit notices embedded in the NRO |
| `retro-online/tools/` | Build, deploy, icon and cover scraper scripts |
| `retro-online/host/` | Desktop test harness |
| [ACH Sync](https://github.com/Badger-projects/ACH-Sync) (separate repository) | Offline RetroAchievements PC companion: Tkinter GUI/CLI + MTP helper |
| `release/` | Local release artifacts and GitHub release checklists (ignored by git) |
| `docs/` | Architecture and screenshots |
| `FAQ.md` | ROM setup, covers, saves, netplay and troubleshooting |

## Credits

Retro Online is possible thanks to these open-source projects and cores:

- **Gambatte** — Game Boy / Game Boy Color emulation and Game Link (Gambatte project / libretro).
- **FCEUmm** — NES / Famicom emulation (libretro).
- **Snes9x** — SNES / Super Famicom emulation (Snes9x team / libretro).
- **mGBA** — Game Boy Advance emulation and Game Link (endrift and contributors).
- **Genesis Plus GX** — Mega Drive / Genesis, Master System and Game Gear emulation (ekeeke / libretro).
- **Beetle VB** — Virtual Boy emulation (Mednafen / libretro).
- **Mupen64Plus-Next** and **GLideN64** — Nintendo 64 emulation and GLES3 rendering (m4xw, gonetz and contributors).
- **Yabause** — Sega Saturn emulation.
- **gw-libretro** — Game & Watch emulation (bundles Lua, bzip2 and zlib).
- **PokeMini** — Pokémon Mini emulation (includes FreeBIOS).
- **Dolphin NX** — Dolphin port for Switch 1/2 by [NaGaa95](https://github.com/NaGaa95/dolphin-nx), used as the external GameCube launcher.
- **rcheevos** — RetroAchievements client/runtime (© RetroAchievements.org, MIT).
- **libretro** — common core API and infrastructure.
- **SDL2**, **SDL2_image**, **SDL2_ttf**, **FreeType**, **HarfBuzz**, **libpng**, **libjpeg**, **libwebp**, **zlib** and **bzip2** — input, audio, video and fonts.
- **libnx** and **ounce-devkit** (libounce, OunceVK) — homebrew support for Switch 1 and Switch 2.
- **ounce-mtp** — base for the integrated USB MTP server.
- **Fonts**: Lato (Łukasz Dziedzic), Press Start 2P (CodeMan38) and Silkscreen (Jason Kottke).
- **Covers**: optional scraping from [libretro-thumbnails](https://github.com/libretro-thumbnails); no covers are included in the repository.

See the [FAQ](FAQ.md) for ROM, cover, save and connection setup.
