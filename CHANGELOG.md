# Changelog

## v1.1.0

- Nintendo 64 now builds for Switch 1 too: Mupen64Plus-Next uses the libnx JIT API and cache maintenance instead of the kaiHEN-only JIT path.
- Up to 4 local players: N64 four ports; NES Four Score; SNES Multitap; Mega Drive Teamplayer and Master System Master Tap enabled automatically when 3-4 controllers are connected.
- Rewind preview: moving through the timeline now shows the selected snapshot full-screen behind the cards.
- In-app update on Switch: the running NRO can no longer be renamed or deleted (fs error 0x2002), so `.nro.new` is staged as `retro-online.next.nro`, chainloaded via hbmenu and installed over `retro-online.nro` on startup, then the app restarts into the canonical NRO. Detailed update logs, quoted NextLoad arguments, cleanup of temporary files and `.old` backup. Desktop harness keeps the direct file swap.
- RetroAchievements (rcheevos 12.5): Settings tab for username/Connect API token, enable toggle, hardcore and unofficial modes; native TLS on Switch; per-game hashing and memory mapping for Game Boy/Color, NES, SNES, GBA, Mega Drive, Master System, Game Gear, Virtual Boy, N64 and Pokémon Mini; unlock/completion toasts; achievement list from the pause menu and Settings; hardcore mode blocks save states, rewind and automatic resume and resets the core when enabled mid-game.
- RetroAchievements account import from `ra_account.txt` / `ra_token.txt` (app folder or SD root) and offline mode: cached login/game data/session unlocks in `ra_cache/`, local unlock overrides, persistent pending award queue retried when the network returns, and an **Offline** status indicator.
- RetroAchievements PC-assisted offline sync through the separate **ACH Sync 1.0.0** companion release (source in the [ACH Sync repository](https://github.com/Badger-projects/ACH-Sync)): one-time Connect API token login, single-game seed/status/sync/reset, offline unlock upload (skipping cached games with no pending unlocks) and USB/MTP cache pull/push while the console stays disconnected.
- RetroAchievements server notices (`Warning: Unknown Emulator`, achievement IDs from 101000001 up) are kept out of the achievement list, toasts and local unlock files. The HTTP User-Agent now follows the RetroAchievements client format: `RetroOnline/<version> (<platform>) rcheevos/<version>`.
- RetroAchievements unlock popup redesigned as a minimal square card in the top-right corner (label, title, points); game-completed notices use the same card. New **Captura al desbloquear** setting (on by default) captures the game frame at unlock, uses a thumbnail with a small star badge in the popup, and saves a 1280x720 screenshot to the Switch Album via `caps:su` (PNG fallback in `sdmc:/switch/retro-online/screenshots/`).
- Per-game local achievement reset (`Y` in the achievement list, or the ACH Sync `reset` command): clears local unlocks, progress and queued awards and writes an empty cached session for offline testing/replay, without touching the RetroAchievements account.
- New System setting **Evitar suspensión con MTP** (enabled by default): while the MTP server is connected to a PC the console automatic sleep is disabled and user activity is reported periodically; the previous auto-sleep state is restored on disconnect, when the option is turned off or when the app exits.
- Restored the **Mostrar FPS / Show FPS** toggle in Settings → Display (the `show_fps` setting existed in the config but was not exposed in the menu).
- Practical library cache for the whole ROM collection through the separate **ACH Sync** companion app ([Badger-projects/ACH-Sync](https://github.com/Badger-projects/ACH-Sync)): it scans a local ROM folder, computes rcheevos-compatible hashes for GB/GBC/NES/SNES/GBA/MD/SMS/GG/VB/N64/Pokémon Mini, resolves every recognized game through the Connect API and fills `ra_cache` incrementally, with throttling/backoff, unmatched-hash memory, a Tkinter GUI with Spanish/English (ES/EN) interface, ROMs read from the Switch SD over MTP by default (or local folder) and an MTP helper that only uploads new/changed files using a hash manifest and mirrors ROMs incrementally for local hashing.
- README/FAQ and release notes document the fully offline workflow (no 90DNS needed): use ACH Sync to fill the achievement cache over USB MTP and upload offline unlocks later, with links to the [Spanish](https://github.com/Badger-projects/ACH-Sync/blob/main/GUIA.md) and [English](https://github.com/Badger-projects/ACH-Sync/blob/main/GUIDE.md) ACH Sync guides.

## v1.0.1

- MTP server now exposes the `Nintendo` folder at the SD root, so screenshots and captures in `Nintendo/Album` can be copied over USB MTP.

## v1.0

First public release of Retro Online.

### Systems
- Game Boy and Game Boy Color (Gambatte), NES/Famicom (FCEUmm), SNES/Super Famicom (Snes9x), Game Boy Advance (mGBA), Mega Drive/Genesis, Master System and Game Gear (Genesis Plus GX), Virtual Boy (Beetle VB), Nintendo 64 (Mupen64Plus-Next + GLideN64, Switch 2 only), Sega Saturn (Yabause), Game & Watch (gw-libretro) and Pokémon Mini (PokeMini).
- GameCube as a Dolphin NX launcher from the library.

### Features
- Cover library with per-console filtering, A-Z/Recent sorting, favourites, suspend points and touch drag.
- Remappable controls per console with diagram or list view; two controllers in NES, SNES, Mega Drive, Master System, Game Gear and N64.
- `ZL+ZR` pause menu, 4 suspend slots, automatic resume, rewind with thumbnails and fast forward.
- Image shaders, configurable scaling, Game Boy palettes, LCD ghosting, volume and per-console settings profiles.
- Game Boy/Color Game Link over TCP and local LDN; GBA Game Link over network; 2-player netplay in NES, SNES, Mega Drive, Master System, Game Gear and Saturn with adaptive delay.
- Built-in FTP and MTP servers, in-app NRO update, diagnostic log and extensible ES/EN translations.
- Builds for Switch 2 (kaiHEN) and Switch 1 (Atmosphere/libnx, no N64).
