# Vendored rcheevos

Source: https://github.com/RetroAchievements/rcheevos (master, September 2026), version **12.5** (`RCHEEVOS_VERSION` in `src/rc_version.h`). MIT licensed; see `LICENSE`.

Included for Retro Online's RetroAchievements client (`rc_client` + runtime + ROM hashing).

Local changes:

- `src/rhash/md5.h`: the public `md5_*` functions are prefixed to `rc_md5_*` so they do not collide with the MD5 implementation linked by FCEUmm in the same binary.
- Only ROM hashing is built (`RC_HASH_NO_DISC`, `RC_HASH_NO_ENCRYPTED`, `RC_HASH_NO_ZIP`); `src/rhash/hash.c`, `hash_rom.c` and `md5.c` are included.
- `Makefile` builds static libraries for Switch 2 (`lib/librcheevos.a`) and Switch 1 (`lib/switch1/librcheevos.a`); the host harness builds its own library with MSYS2 UCRT64 (`tools/host/build_host.sh`).
