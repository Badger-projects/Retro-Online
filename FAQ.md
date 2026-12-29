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
| Nintendo 64 | `roms/n64` | `.n64`, `.z64`, `.v64` | Switch 2 build only; big-endian, byte-swapped and word-swapped formats |
| Saturn | `roms/saturn`, `roms/segasaturn` | `.chd`, `.cue`, `.iso`, `.mds`, `.ccd`, `.m3u` | A `.cue` needs its `.bin` files in the same folder |
| Game & Watch | `roms/gw`, `roms/gameandwatch` | `.mgw` | |
| Pokémon Mini | `roms/pokemini`, `roms/min` | `.min` | |
| GameCube | `roms/gc`, `roms/gamecube`, `roms/ngc` | `.iso`, `.gcm`, `.rvz`, `.wia`, `.ciso`, `.gcz` | Dolphin NX launcher; see below |

Filenames may include tags such as `(USA)` or `[T-En ...]`: Retro Online strips them to show a clean title. Two systems can have games with the same base name without conflicts; the library separates them by console.

## How do I copy ROMs to the SD card?

Three options:

1. **Card reader**: copy the folders straight to the SD root and put the card back in the console.
2. **Retro Online MTP server**: on the console, Settings → System → enable **MTP server (USB)** and connect the USB cable to the PC. The console appears as *Nintendo Switch 2* or *Nintendo Switch*; copy files into `SD Card/roms/...` and eject the device before unplugging. The full SD root is visible, including `Nintendo/Album` for screenshots.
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

## How do I connect two controllers?

Pair both controllers in the Switch controller menu before opening Retro Online. The first controller detected by the app is controller 1 (UI and player 1) and the second is controller 2 (player 2). Controller 2 is used in NES, SNES, Mega Drive, Master System, Game Gear and N64; on Game Boy/Color multiplayer works through Game Link. For GameCube, configure controllers inside Dolphin NX.

## Why is a game missing from the library?

- Check that the file is in the right folder with an accepted extension (table above).
- GameCube `.iso`/`.gcm` files must carry the GameCube disc signature; an `.iso` from another system in `roms/gc` is ignored.
- NES files need a valid iNES/UNIF header.
- Close and reopen Retro Online after copying files, or enter and leave Settings while MTP/FTP are active.
- Check Settings → System → **View diagnostic log** if something fails at launch.

## How do I update Retro Online?

Copy the new NRO as `sdmc:/switch/retro-online/retro-online.nro.new` (via MTP, FTP or card reader). When Retro Online starts, it will offer to install it and restart. You can also replace `retro-online.nro` directly; always keep a single NRO in that folder.

## Where is the log if a game crashes?

In `sdmc:/switch/retro-online/retro-online.log`. You can open it from Settings → System → **View diagnostic log**. If the app closed unexpectedly, a yellow warning appears in the library on next launch and the log keeps the previous session's steps. Copy the file before clearing it if you need to report the issue.

## Can I add languages?

Yes. Without rebuilding: create `sdmc:/switch/retro-online/lang/fr.json` (for example) with the structure `{ "fr": { "language.name.fr": "Français", "key": "text" } }`. Missing keys fall back to Spanish. To embed a language in the NRO, add the block to `retro-online/romfs/lang/strings.json` and rebuild.

Values support `%s` and `%d` format placeholders.
