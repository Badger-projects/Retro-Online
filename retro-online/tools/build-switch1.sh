#!/bin/sh
# Builds retro-online-switch1.nro for Nintendo Switch 1 (Atmosphere/hbmenu)
# with devkitPro libnx + portlibs/switch. Run from MSYS2:
#   sh tools/build-switch1.sh
# The project path must not contain spaces (use the junction, see tools/build.ps1).
set -e
if [ -f /opt/devkitpro/devkita64.sh ]; then
  . /opt/devkitpro/devkita64.sh
fi
export DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"
case "$PWD" in
  *" "*) echo "ERROR: build path contains spaces: $PWD" >&2; exit 1 ;;
esac
make -j"${JOBS:-4}" PLATFORM=switch1 "$@"
ls -la retro-online-switch1.nro
