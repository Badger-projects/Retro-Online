# Retro Online

**Retro Online** is a multi-console frontend for **Nintendo Switch 2 (kaiHEN / hbmenu)** and **Nintendo Switch 1 (Atmosphere / hbmenu)** with its own interface inspired by classic console retro apps: cover library, per-system settings profiles, remappable controls, save states, rewind, local/online link and built-in FTP and MTP servers.

![Retro Online splash screen](docs/screenshots/splash.png)

| Library | Console selector |
| --- | --- |
| ![GameCube-filtered library](docs/screenshots/biblioteca-gamecube.png) | ![Console dropdown](docs/screenshots/selector-consola.png) |

Current version: **1.0.1**.

## Supported systems

| System | Core | Extensions | SD folder | Notes |
| --- | --- | --- | --- | --- |
| Game Boy / Game Boy Color | Gambatte | `.gb` `.gbc` `.dmg` | `roms/gb`, `roms/gbc` | Battery save, RTC, save states, network and LDN Game Link |
| NES / Famicom | FCEUmm | `.nes` `.unf` | `roms/nes` | Battery save, save states, 2 players, netplay |
| SNES / Super Famicom | Snes9x | `.sfc` `.smc` `.fig` `.swc` (and extensionless files in `roms/snes`) | `roms/snes` | Battery save, RTC, save states, 2 players, netplay |
| Game Boy Advance | mGBA | `.gba` | `roms/gba` | Battery save, save states, network Game Link |
| Mega Drive / Genesis | Genesis Plus GX | `.md` `.gen` `.smd` `.bin` | `roms/megadrive`, `roms/genesis`, `roms/md` | Battery save, save states, 2 players, netplay |
| Master System | Genesis Plus GX | `.sms` | `roms/sms`, `roms/mastersystem` | Battery save, save states, netplay |
| Game Gear | Genesis Plus GX | `.gg` | `roms/gg`, `roms/gamegear` | Battery save, save states, netplay |
| Virtual Boy | Beetle VB | `.vb` `.vboy` | `roms/vb`, `roms/virtualboy` | Battery save, save states |
| Nintendo 64 | Mupen64Plus-Next + GLideN64 | `.n64` `.z64` `.v64` | `roms/n64` | Switch 2 only (kaiHEN JIT), battery save, save states, 2 players |
| Sega Saturn | Yabause | `.chd` `.cue` `.iso` `.mds` `.ccd` `.m3u` | `roms/saturn`, `roms/segasaturn` | Battery save, save states, netplay; no rewind |
| Game & Watch | gw-libretro | `.mgw` | `roms/gw`, `roms/gameandwatch` | Battery save; no states or rewind |
| Pokémon Mini | PokeMini | `.min` | `roms/pokemini`, `roms/min` | Battery save; built-in FreeBIOS |
| GameCube | Dolphin NX (external) | `.iso` `.gcm` `.rvz` `.wia` `.ciso` `.gcz` | `roms/gc`, `roms/gamecube`, `roms/ngc` | Launched from the library; requires Dolphin NX |

The **Switch 1** build includes every system above except Nintendo 64. The **Switch 2** build adds Nintendo 64 and the GameCube launcher for `dolphin-nx2.nro`.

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
- **NSO-style rewind**: a snapshot every 2 s (up to 8, ~16 s) with a thumbnail; `ZL` opens the timeline, left/right selects, `A` restores and `B` cancels.
- **Fast forward** while holding `ZR` (4x, muted).
- **Pause menu** with `ZL+ZR`: Continue, Load/Create suspend point, Restart game, Settings and Exit to library.
- **Save states**: 4 manual slots with thumbnail and date, an automatic suspend point and a resume state saved on exit. States are validated against the ROM and core before loading.
- **Battery saves** `.sav` and RTC `.rtc` flushed periodically and on exit; GameCube memory cards are handled by Dolphin NX.

### Controllers and players
- Controller 1 drives the UI and player 1; a second controller drives player 2 in NES, SNES, Mega Drive, Master System, Game Gear and N64.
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
- **System**: language (ES/EN), resume on open, FTP server, MTP server, log viewer/clear, last session status and NRO update.
- **Connection**: connection mode (off, server, client, local room or search room), port 56400–56409, server IP and local IP.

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
- **Built-in USB MTP server** (Settings → System): the console appears on a PC as an MTP device with read/write access to the full SD root (including `Nintendo/Album` for screenshots); it identifies as **Nintendo Switch 2** or **Nintendo Switch** depending on the build.
- **In-app update**: copy a new NRO as `retro-online.nro.new` and the app offers to install it and restart on next launch.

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

Up/down selects **Continue**, **Load suspend point**, **Create suspend point**, **Restart game**, **Settings** or **Exit to library**. `A` confirms; in Load/Create, up/down picks the slot and `A` loads or saves. `B` goes back or resumes.

## Installation

1. Download the package for your console from the releases page:
   - `retro-online-v1.0.1-switch2.zip` → extract `switch/retro-online/retro-online.nro` to the SD root.
   - `retro-online-v1.0.1-switch1.zip` → same destination on the Switch 1 SD card.
2. Keep a single `retro-online.nro` inside `switch/retro-online/`.
3. Copy your ROMs to `roms/<system>/` (see the system table and the [FAQ](FAQ.md)).
4. For GameCube, install Dolphin NX in `switch/dolphin/` (`dolphin-nx2.nro` on Switch 2, `dolphin.nro` on Switch 1) and copy your discs to `roms/gc/`.
5. Launch **Retro Online** from hbmenu. Switch 2 requires kaiHEN; Switch 1 requires Atmosphere with hbmenu.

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

`host/` contains a Windows test harness that runs the app with SDL2 and PC builds of the cores, with autopilot modes for library, settings, diagrams, netplay, MTP and the GameCube launcher. It is not part of the NRO.

## Repository layout

| Path | Contents |
| --- | --- |
| `retro-online/source/` | C++17 app: `app` (logic), `app_ui` (screens and diagrams), `core_host` (libretro frontend), `netplay`, `ldn_link`, `ftp_server`, `mtp_*`, `audio`, `input`, `gfx`, `settings`, `i18n`, `shader`, `fs_utils` |
| `retro-online/third_party/` | Bundled libretro cores and Makefiles |
| `retro-online/romfs/` | Translations (`lang/strings.json`), fonts and credit notices embedded in the NRO |
| `retro-online/tools/` | Build, deploy, icon and cover scraper scripts |
| `retro-online/host/` | Desktop test harness |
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
- **libretro** — common core API and infrastructure.
- **SDL2**, **SDL2_image**, **SDL2_ttf**, **FreeType**, **HarfBuzz**, **libpng**, **libjpeg**, **libwebp**, **zlib** and **bzip2** — input, audio, video and fonts.
- **libnx** and **ounce-devkit** (libounce, OunceVK) — homebrew support for Switch 1 and Switch 2.
- **ounce-mtp** — base for the integrated USB MTP server.
- **Fonts**: Lato (Łukasz Dziedzic), Press Start 2P (CodeMan38) and Silkscreen (Jason Kottke).
- **Covers**: optional scraping from [libretro-thumbnails](https://github.com/libretro-thumbnails); no covers are included in the repository.

See the [FAQ](FAQ.md) for ROM, cover, save and connection setup.
