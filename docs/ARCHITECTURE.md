# Retro Online architecture

## Overview

Retro Online is a C++17 application built on SDL2 that acts as a frontend for a collection of statically linked libretro cores. The same source tree produces two NROs:

- **Switch 2** (`retro-online.nro`): kaiHEN / hbmenu, `libnx` + `libounce` (OunceVK), all cores, Mupen64Plus JIT and the Dolphin NX launcher.
- **Switch 1** (`retro-online-switch1.nro`): Atmosphere / hbmenu, `libnx` + Switch portlibs, all cores including Nintendo 64 through the libnx JIT API.

```text
 SD (roms/, covers/, saves/, states/)
        |
        v
 +-------------------------------+        +-----------------------------+
 | App (source/app.cpp,          |        | CoreHost (core_host.cpp)    |
 | app_ui.cpp, settings.cpp)     |------->|  minimal libretro frontend  |
 |  - library and filters        |        |  video/audio/input/options  |
 |  - per-console settings       |        |  callbacks                  |
 |  - game loop, pause, states,  |        +--------------+--------------+
 |    rewind                     |                       |
 |  - Game Link, netplay, LDN    |                       v
 |  - FTP/MTP, logging           |        Gambatte, FCEUmm, Snes9x, mGBA,
 +---------------+---------------+        Genesis Plus GX, Beetle VB,
                 |                        Mupen64Plus-Next, Yabause,
                 |                        gw-libretro, PokeMini
                 v
        Gfx (SDL_Renderer, 1280x720 virtual canvas)
        AudioOut (ring buffer + resampling to 48 kHz)
        Input (SDL GameController + keyboard + touch)
```

GameCube does not use `CoreHost`: the library entry is marked as external and `App::launchDolphinNx()` chain-loads Dolphin NX with `envSetNextLoad()`.

## Main modules

| Module | Responsibility |
| --- | --- |
| `source/app.cpp` | ROM scanning, library, game launch, settings, states, rewind, game loop, pause, Game Link, netplay, FTP/MTP, NRO update |
| `source/app_ui.cpp` | Rendering of all screens and each console's controller diagram |
| `source/core_host.cpp` | Core loading, options, battery/RTC memory, libretro memory maps, serialization and frame conversion to ARGB8888 |
| `source/retroachievements.cpp` | rcheevos `rc_client` integration: login, hashing, memory reads, frame processing, events and achievement list |
| `source/http_client.cpp` | Small HTTP/HTTPS client (WinHTTP on the host, BSD sockets + libnx SSL service on Switch) |
| `source/settings.cpp` | `config.ini`, per-console profiles, action lists and remapping |
| `source/input.cpp` | SDL controllers, keyboard, touch, long presses and Turbo buttons |
| `source/gfx.cpp`, `shader.cpp` | 2D primitives, textures, image shaders and scaling |
| `source/audio.cpp` | SDL output at 48 kHz with linear resampling from the core rate |
| `source/netplay.cpp` | Netplay TCP protocol: handshake, input queues, adaptive delay, pause |
| `source/ldn_link.cpp` | Local LDN rooms for Game Boy/Color Game Link |
| `source/ftp_server.cpp` | Anonymous FTP server over the SD card |
| `source/mtp_*` | USB MTP server (transport, objects and service layer) |
| `source/n64_gl.cpp` | Off-screen GLES3 context and frame readback for N64 |
| `source/i18n.cpp` | Loading `strings.json` and extra translations |

## Cores and options

`App::applyCoreVariables()` sets the common options of each core (video, audio, sync, Game Link) before `CoreHost::load()`. Each core exposes its `retro_*` functions with its own prefix (`nes_retro_*`, `snes_retro_*`, `gba_retro_*`, `md_retro_*`, `vb_retro_*`, `gw_retro_*`, `pmini_retro_*`, `yabause_retro_*`, `n64_retro_*`, `gambatte_retro_*`) so they can coexist in the same binary. Cores are compiled as static libraries with their Makefiles in `third_party/<core>/`.

Every core except Nintendo 64 presents an RGB565 or XRGB8888 buffer that `CoreHost` converts to ARGB8888 for the SDL texture. N64 renders with GLideN64 into a 640×480 GLES3 FBO and reads the frame back.

## SD data layout

- `roms/<system>/`: ROMs and disc images.
- `switch/retro-online/config.ini`: global settings and `[console.<key>]` sections.
- `switch/retro-online/saves/`: battery saves and RTC.
- `switch/retro-online/states/`: suspend points and resume states with thumbnails.
- `switch/retro-online/covers/<system>/`: covers.
- `switch/retro-online/favorites.txt`, `recent.txt`: library lists.
- `switch/retro-online/lang/`: external translations.
- `switch/retro-online/retro-online.log`: diagnostic log.

## Netplay

The host listens on the configured port and the guest connects over TCP with `TCP_NODELAY`. The handshake (`HELLO`/`REJECT`/`PING`/`PONG`/`START`/`SRAM`/`READY`) checks system, core, ROM size and FNV-1a hash, measures RTT and transfers the host battery save when needed.

During the session each side keeps two queues (`localQ_`, `remoteQ_`) with consecutive frame keys. The initial delay is derived from RTT and grows automatically when accumulated waits exceed the threshold (`reportStall`). If the remote input has not arrived yet, the loop blocks and polls the socket every 1 ms instead of dropping the frame. Periodic `PING`/`PONG` messages log the actual RTT. `PAUSE`/`RESUME` messages freeze both sides and `BYE` closes the session.

## RetroAchievements

`RetroAchievements` wraps rcheevos 12.5 (`rc_client`). `CoreHost` keeps a copy of the core's `RETRO_ENVIRONMENT_SET_MEMORY_MAPS` descriptors and exposes `retro_get_memory_data/size`; `rc_libretro_memory_init` combines them with the per-system region table so achievement memory addresses resolve correctly. Game hashes use `rc_hash_generate_from_buffer` on the ROM bytes (no disc hashing library is built).

`rc_client` and its callbacks run on the app thread only. Its `server_call` callback copies each request into a queue for a worker thread that performs HTTP(S); completed responses are drained back into `rc_client` from `RetroAchievements::update()` at the start of each app frame. `onFrame()` calls `rc_client_do_frame()` once per emulated frame. Unlock and completion events are queued as UI toasts, while `RESET` events make `App` reset the core and notify `rc_client_reset()`. Hardcore mode blocks suspend points, rewind and automatic resume in `App`, and skips resume-state loading at launch.

Settings live in `[retroachievements]` of `config.ini`; the Connect API token is stored there in plain text. This is the token returned by rcheevos' password login (`login2` with `p=`), not the Web API key shown on the RetroAchievements settings page. `ra_account.txt`/`ra_token.txt` in the app folder or SD root can populate username/token without typing. Supported systems are the cartridge/ROM systems with a known rcheevos console id; Saturn, Game & Watch and GameCube are not identified. The optional `host` key (or `RETRO_RA_HOST` in the desktop harness) points the client at a mock API; `host=http://127.0.0.1` is a convenient offline-only setting because connect fails immediately and every request falls back to `ra_cache` without waiting for a timeout. HTTP requests send the RA-compatible User-Agent `RetroOnline/<appVersion> (<platform>) rcheevos/<rcheevos version>`; server notice achievements (IDs >= 101000001) are ignored by the list, toast events and local unlock recorder.

Offline mode is implemented at the HTTP boundary: successful `login2`, `achievementsets` and `startsession` responses are cached in `ra_cache/`; when a request fails at transport level (or with 429/5xx), the cached body is returned to `rc_client`. Locally triggered unlocks are recorded in `unlocks_<hash>.txt` and merged into cached `startsession` responses, while failed `awardachievement` requests are stored in `pending.txt` and replayed by the worker after any later successful API call. `rc_client` progress snapshots (`progress_<hash>.bin`) preserve partial progress.

The separate **ACH Sync** companion application lives in its own repository, [Badger-projects/ACH-Sync](https://github.com/Badger-projects/ACH-Sync). `ach_core.py` mirrors this format on the PC: `login` exchanges username/password for a Connect API token; `seed` requests `login2`/`achievementsets`/`startsession` and writes `login.json`, `sets_<hash>.json` and `session_<hash>.json`; `sync` replays `pending.txt` (rewriting username/token) and any local unlocks missing from the server, then refreshes `startsession` until the server reports them; `reset` clears local unlocks/progress/pending and writes an empty cached session. `ach_sync.py` adds library scanning and hashing (same folder/extension/header rules as `App::rescanLibrary` and rcheevos buffer hashing for the cartridge systems), the throttled bulk seeder and a Tkinter GUI/CLI; `ach_i18n.py` provides the Spanish/English GUI strings, log-line translation and CLI language selection. `mtp_sync.ps1` copies `ra_cache` over MTP (pull works with either MTP responder; push requires Retro Online's own MTP server because hbmenu's responder does not reliably overwrite the long cache filenames) and keeps a SHA-256 manifest so a push only uploads new/changed files; its `pull-roms` mode mirrors the supported SD ROM folders/files incrementally to a local temp folder for hashing, so the GUI can use ROMs stored on the console without a mounted SD card. The GUI pulls, seeds/syncs and pushes.

Unlock/completion events are queued as structured `RaUnlockNotice` values instead of plain strings. `App::update()` drains them; with the `screenshots` setting enabled it composes a 1280x720 RGBA frame from `CoreHost::pixels()` (nearest-neighbour scaling using the active scale mode, no UI overlays), derives a 96x96 center-cropped thumbnail for the card, and saves the full image with `capssuSaveScreenShot` (Switch Album). On the desktop harness and when `caps:su` fails, `IMG_SavePNG` writes the capture under `<home>/screenshots/`. The top-right card (`App::renderUnlockNotice`) slides in from the right, uses square corners, and shows the thumbnail with a small star badge; without a capture it shows the star tile. `RetroAchievements::resetLocalGameProgress()` removes the game's local unlock/progress/pending entries and writes an empty `startsession` cache before reloading the current game.

## In-app update

The desktop harness checks for `retro-online.nro.new` in the library, renames the current NRO to `.old`, moves `.nro.new` into place and exits. On Switch the running NRO is locked by the filesystem (rename/delete return `0x2002`), so the updater instead moves `.nro.new` to `retro-online.next.nro` and calls `envSetNextLoad()` on it. The next process is started from that temporary NRO (`argv[0]` basename is checked at startup); early in `App::run()` it copies itself to `retro-online.nro` (via `.installing`), keeps the old file as `.old`, calls `envSetNextLoad()` on the canonical path and exits. The canonical process then removes the stale `.next`, `.installing` and update marker. A stale `.old` is replaced on the next update.

## Build system

- `retro-online/Makefile`: Switch 2 target by default and `PLATFORM=switch1` for Switch 1.
- `tools/build.ps1`: builds Switch 2 from Windows/MSYS2 and creates the space-free junction.
- `tools/build.sh` and `tools/build-switch1.sh`: MSYS2 builds.
- `third_party/<core>/Makefile`: builds each core and leaves its `.a` in `lib/` (Switch 2) or `lib/switch1/` (Switch 1). `third_party/rcheevos/Makefile` builds the RetroAchievements static library the same way.
- `host/`: desktop harness with autopilot modes to test the UI and flows without a console.

Usage and setup details are in the [README](../README.md) and [FAQ](../FAQ.md).
