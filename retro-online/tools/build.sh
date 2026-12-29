#!/bin/sh
# Builds retro-online.nro with the Switch 2 devkit (ounce-devkit + devkitPro).
# Run from MSYS2. The project path must not contain spaces, so use the
# junction created by tools/build.ps1 (C:\Users\<user>\homebrew\retro-online).
set -e
if [ -f /opt/devkitpro/devkita64.sh ]; then
  . /opt/devkitpro/devkita64.sh
fi
export DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"
case "$PWD" in
  *" "*) echo "ERROR: build path contains spaces: $PWD (use tools/build.ps1)" >&2; exit 1 ;;
esac
make -j"${JOBS:-4}" "$@"
ls -la retro-online.nro
