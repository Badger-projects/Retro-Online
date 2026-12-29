# Retro Online architecture

## Overview

Retro Online is a C++17 application built on SDL2 that acts as a frontend for a collection of statically linked libretro cores. The same source tree produces two NROs:

- **Switch 2** (`retro-online.nro`): kaiHEN / hbmenu, `libnx` + `libounce` (OunceVK), all cores, Mupen64Plus JIT and the Dolphin NX launcher.
- **Switch 1** (`retro-online-switch1.nro`): Atmosphere / hbmenu, `libnx` + Switch portlibs, without the Nintendo 64 core (`RETRO_NO_N64`).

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
| `source/core_host.cpp` | Core loading, options, battery/RTC memory, serialization and frame conversion to ARGB8888 |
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

## Build system

- `retro-online/Makefile`: Switch 2 target by default and `PLATFORM=switch1` for Switch 1.
- `tools/build.ps1`: builds Switch 2 from Windows/MSYS2 and creates the space-free junction.
- `tools/build.sh` and `tools/build-switch1.sh`: MSYS2 builds.
- `third_party/<core>/Makefile`: builds each core and leaves its `.a` in `lib/` (Switch 2) or `lib/switch1/` (Switch 1).
- `host/`: desktop harness with autopilot modes to test the UI and flows without a console.

Usage and setup details are in the [README](../README.md) and [FAQ](../FAQ.md).
