# Changelog

## v1.0.0

First release of **ACH Sync**, the external RetroAchievements library
synchronizer for Retro Online.

- Scans ROM libraries (local folder or read directly from the Switch SD over
  MTP) and computes rcheevos-compatible hashes for Game Boy, Game Boy Color,
  NES/Famicom, SNES/Super Famicom, Game Boy Advance, Mega Drive/Genesis,
  Master System, Game Gear, Virtual Boy, Nintendo 64 and Pokémon Mini.
- **ROMs on the Switch (MTP)** is the default ROM source on Windows: the helper
  mirrors only supported folders/files incrementally to a local temp folder
  for hashing, so no local ROM copy or manual SD access is required.
- Spanish/English interface with in-app **ES / EN** language switch (auto
  detected from the OS and remembered), plus translated log lines and CLI
  output (`--lang es|en`).
- Downloads `login.json`, `sets_<hash>.json` and `session_<hash>.json` for all
  recognized games through the RetroAchievements Connect API, incrementally
  and with resumable cache files.
- Throttling and backoff for HTTP 429/5xx, unmatched-hash memory
  (`ach_sync_state.json`) and re-scan/retry options.
- Tkinter GUI (Windows and Linux) with persisted folders/options, progress,
  log panel and a one-time RetroAchievements password login that stores only
  the Connect API token.
- Windows MTP mode: auto-detects the Switch, shows whether Retro Online is
  open or closed, lists the SD ROM folders and RA account state, pulls
  `ra_cache` from Retro Online, seeds the library and uploads only
  new/changed files; MTP helper keeps a SHA-256 manifest. Cache pulls are
  incremental (unchanged files are skipped by size) and stream progress lines
  to the GUI, so long library operations show live feedback.
- Initial RetroAchievements setup on the console (username + password/Connect
  token → `ra_account.txt`, and `config.ini` update when Retro Online is
  closed) from the GUI.
- GUI palette aligned with Retro Online (dark panels, red accent, red-tile
  star icon) and optional automatic local `sd/roms` folder detection when
  using a local ROM source.
- Offline unlock upload and session refresh (`sync`): only games with pending
  local unlocks or pending awards are contacted, while cached games with
  nothing to upload are skipped without API calls (instant summary); `sync
  --all` refreshes every cached game when explicitly requested.
- Per-game local reset (`reset`), status, single-game seed and upload commands.
- Windows standalone executable built with PyInstaller; Linux/source package
  runs with Python 3 and Tkinter.
- Step-by-step user guides in Spanish (`GUIA.md`) and English (`GUIDE.md`)
  with Spanish/English screenshots, bundled in both release packages and
  linked from each other and from `README.md`.
