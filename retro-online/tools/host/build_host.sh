#!/bin/sh
# Builds the desktop (Windows) UI test harness with MSYS2's UCRT64 toolchain.
# Not part of the Switch 2 NRO build. Run from MSYS2:
#   sh tools/host/build_host.sh
set -e
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="$ROOT/host/build"
GAMB="$ROOT/third_party/gambatte"
TC=/ucrt64
export PATH="$TC/bin:$PATH"
CXX="$TC/bin/g++.exe"
CC="$TC/bin/gcc.exe"
INC="-I$ROOT/source -I$GAMB/libgambatte/libretro-common/include -I$ROOT/third_party/rcheevos/include -I$ROOT/third_party/rcheevos/src -I$TC/include/SDL2"
COREINC="-I$GAMB/libgambatte/src -I$GAMB/libgambatte/include -I$GAMB/common -I$GAMB/libgambatte/libretro -I$GAMB/libgambatte/libretro-common/include"
DEFS="-D__LIBRETRO__ -DHAVE_NETWORK=1 -D_GNU_SOURCE -DHAVE_STDINT_H -DHAVE_INTTYPES_H -DCC_RESAMPLER_NO_HIGHPASS -DVIDEO_RGB565"
CXXF="-std=gnu++17 -O2 $DEFS $INC"
CCF="-O2 $DEFS $INC"
CORECXXF="-std=gnu++14 -O2 $DEFS $COREINC"
CORECCF="-O2 $DEFS $COREINC"

mkdir -p "$OUT/core" "$OUT/app"
rm -f "$OUT"/app/*.o "$OUT"/retro-online-host.exe

echo "== Gambatte core =="
for f in $(cd "$GAMB" && find libgambatte/src -name "*.cpp") \
         libgambatte/libretro/net_serial.cpp libgambatte/libretro/link_ports.cpp \
         libgambatte/libretro/link_port_base.cpp libgambatte/libretro/link_serial.cpp \
         libgambatte/libretro/link_infrared.cpp libgambatte/libretro/libretro.cpp; do
  o="$OUT/core/$(echo "$f" | tr / _).o"
  [ -f "$o" ] || "$CXX" -c "$GAMB/$f" -o "$o" $CORECXXF -w
done
for f in libgambatte/libretro/gambatte_log.c libgambatte/libretro/blipper.c libgambatte/libretro/cc_resampler.c \
         libgambatte/libretro-common/compat/compat_posix_string.c libgambatte/libretro-common/compat/compat_snprintf.c \
         libgambatte/libretro-common/compat/compat_strcasestr.c libgambatte/libretro-common/compat/compat_strl.c \
         libgambatte/libretro-common/compat/fopen_utf8.c libgambatte/libretro-common/encodings/encoding_utf.c \
         libgambatte/libretro-common/file/file_path.c libgambatte/libretro-common/file/file_path_io.c \
         libgambatte/libretro-common/streams/file_stream.c libgambatte/libretro-common/streams/file_stream_transforms.c \
         libgambatte/libretro-common/string/stdstring.c libgambatte/libretro-common/time/rtime.c \
         libgambatte/libretro-common/vfs/vfs_implementation.c; do
  o="$OUT/core/$(echo "$f" | tr / _).o"
  [ -f "$o" ] || "$CC" -c "$GAMB/$f" -o "$o" $CORECCF -w
done

echo "== FCEUmm core (NES) =="
FCE="$ROOT/third_party/fceumm"
FCEOUT="$OUT/core_fceumm"
mkdir -p "$FCEOUT"
FCE_DEFS="-D__LIBRETRO__ -DPATH_MAX=1024 -DFCEU_VERSION_NUMERIC=9900 -DFRONTEND_SUPPORTS_RGB565 -D_GNU_SOURCE -DHAVE_STDINT_H -DHAVE_INTTYPES_H"
FCE_INC="-I$FCE/src -I$FCE/src/drivers/libretro -I$FCE/src/drivers/libretro/libretro-common/include -I$FCE/src/input -I$FCE/src/boards"
FCE_CF="-std=gnu11 -O2 $FCE_DEFS $FCE_INC -include $FCE/rename_libretro.h -w"
FCE_SRCS="src/drivers/libretro/libretro.c src/drivers/libretro/libretro_dipswitch.c \
  src/cart.c src/cheat.c src/crc32.c src/fceu-endian.c src/fceu-memory.c src/fceu.c \
  src/fds.c src/fds_apu.c src/file.c src/filter.c src/general.c src/input.c src/md5.c src/nsf.c \
  src/palette.c src/ppu.c src/sound.c src/state.c src/video.c src/vsuni.c src/ines.c \
  src/unif.c src/x6502.c $(cd "$FCE" && ls src/boards/*.c src/input/*.c)"
for f in $FCE_SRCS; do
  o="$FCEOUT/$(echo "$f" | tr / _).o"
  [ -f "$o" ] || "$CC" -c "$FCE/$f" -o "$o" $FCE_CF
done
rm -f "$OUT/libfceumm_core.a"
(cd "$FCEOUT" && ls *.o | xargs "$TC/bin/ar.exe" rcs "$OUT/libfceumm_core.a")

echo "== Snes9x core (SNES) =="
SNES="$ROOT/third_party/snes9x"
SNESOUT="$OUT/core_snes9x"
mkdir -p "$SNESOUT"
SNES_DEFS="-D__LIBRETRO__ -DALLOW_CPU_OVERCLOCK -DSKIP_STDIO_REDEFINES -DHAVE_STRINGS_H -DHAVE_STDINT_H -DHAVE_INTTYPES_H -D_GNU_SOURCE"
SNES_INC="-I$SNES/libretro -I$SNES/libretro/libretro-common/include -I$SNES -I$SNES/apu -I$SNES/apu/bapu"
SNES_CF="-O2 $SNES_DEFS $SNES_INC -include $SNES/rename_libretro.h -w"
SNES_CXXF="-std=gnu++17 -O2 -fno-strict-aliasing $SNES_DEFS $SNES_INC -include $SNES/rename_libretro.h -w"
SNES_C_SRCS="c4emu.c msu1.c zipfile.c srtc.c obc1.c bsflash.c tile.c bsx.c spc7110.c fxemu.c sdd1.c seta.c sa1hw.c dsp.c filter/snes_ntsc.c"
SNES_CXX_SRCS="apu/apu.cpp apu/bapu/dsp/sdsp.cpp apu/bapu/smp/smp.cpp apu/bapu/smp/smp_state.cpp cheats2.cpp clip.cpp controls.cpp cpu.cpp cpuexec.cpp cpuops.cpp crosshairs.cpp dma.cpp gfx.cpp globals.cpp loadzip.cpp memmap.cpp ppu.cpp sa1.cpp sa1cpu.cpp snapshot.cpp sha256.cpp bml.cpp fscompat.cpp libretro/libretro.cpp compat_stubs.cpp"
for f in $SNES_C_SRCS; do
  o="$SNESOUT/$(echo "$f" | tr / _).o"
  [ -f "$o" ] || "$CC" -c "$SNES/$f" -o "$o" $SNES_CF
done
for f in $SNES_CXX_SRCS; do
  o="$SNESOUT/$(echo "$f" | tr / _).o"
  [ -f "$o" ] || "$CXX" -c "$SNES/$f" -o "$o" $SNES_CXXF
done
rm -f "$OUT/libsnes9x_core.a"
(cd "$SNESOUT" && ls *.o | xargs "$TC/bin/ar.exe" rcs "$OUT/libsnes9x_core.a")

echo "== mGBA core (GBA) =="
MG="$(cygpath -m "$ROOT/third_party/mgba")"
MGB="$(cygpath -m "$OUT/mgba-host-build")"
CMAKEEXE="$TC/bin/cmake.exe"
NINJAEXE="$TC/bin/ninja.exe"
if [ ! -f "$MGB/build.ninja" ]; then
  "$CMAKEEXE" -G Ninja -S "$MG" -B "$MGB" -DCMAKE_MAKE_PROGRAM="$NINJAEXE" \
    -DCMAKE_BUILD_TYPE=Release "-DCMAKE_C_FLAGS=-include $MG/rename_libretro.h" \
    -DBUILD_LIBRETRO=ON -DLIBRETRO_STATIC=ON -DSKIP_LIBRARY=ON \
    -DM_CORE_GBA=ON -DM_CORE_GB=ON -DBUILD_GL=OFF -DBUILD_GLES2=OFF -DBUILD_GLES3=OFF \
    -DBUILD_QT=OFF -DBUILD_SDL=OFF -DBUILD_TEST=OFF -DBUILD_PERF=OFF -DBUILD_SUITE=OFF \
    -DBUILD_CINEMA=OFF -DBUILD_HEADLESS=OFF -DBUILD_EXAMPLE=OFF -DBUILD_PYTHON=OFF \
    -DUSE_FFMPEG=OFF -DUSE_ZLIB=OFF -DUSE_LIBZIP=OFF -DUSE_SQLITE3=OFF -DUSE_ELF=OFF \
    -DUSE_EDITLINE=OFF -DUSE_DISCORD_RPC=OFF -DENABLE_SCRIPTING=OFF >/dev/null
fi
"$CMAKEEXE" --build "$MGB" --target mgba_libretro -j 8 >/dev/null

echo "== Genesis Plus GX core (Mega Drive) =="
GEN="$ROOT/third_party/genesis_plus_gx"
GENOUT="$OUT/core_genesis"
mkdir -p "$GENOUT"
GEN_DEFS="-D__LIBRETRO__ -DUSE_16BPP_RENDERING -DFRONTEND_SUPPORTS_RGB565 -DLSB_FIRST -DBYTE_ORDER=LITTLE_ENDIAN -DHAVE_ZLIB -DZ_PREFIX -DENABLE_SUB_68K_ADDRESS_ERROR_EXCEPTIONS -DUSE_LIBTREMOR -DUSE_PER_SOUND_CHANNELS_CONFIG -DHAVE_YM3438_CORE -DHAVE_OPLL_CORE -DM68K_OVERCLOCK_SHIFT=20 -DZ80_OVERCLOCK_SHIFT=20 -DMAXROMSIZE=33554432 -DHAVE_NO_LANGEXTRA -D_GNU_SOURCE"
GEN_INC="-I$GEN/core -I$GEN/core/z80 -I$GEN/core/m68k -I$GEN/core/ntsc -I$GEN/core/sound -I$GEN/core/sound/tremor -I$GEN/core/sound/minimp3 -I$GEN/core/input_hw -I$GEN/core/cd_hw -I$GEN/core/cart_hw -I$GEN/core/cart_hw/svp -I$GEN/libretro -I$GEN/libretro/libretro-common/include"
GEN_CF="-std=gnu11 -O2 $GEN_DEFS $GEN_INC -include $GEN/rename_libretro.h -w"
rm -f "$OUT/libgenesis_core.a"
(
  cd "$GEN"
  GEN_SRCS="$(ls core/*.c core/z80/*.c core/m68k/*.c core/ntsc/*.c core/sound/*.c core/input_hw/*.c core/cd_hw/*.c core/cart_hw/*.c core/cart_hw/svp/*.c core/sound/tremor/*.c libretro/libretro.c libretro/deps/zlib-1.2.11/adler32.c libretro/deps/zlib-1.2.11/crc32.c libretro/deps/zlib-1.2.11/inffast.c libretro/deps/zlib-1.2.11/inflate.c libretro/deps/zlib-1.2.11/inftrees.c libretro/deps/zlib-1.2.11/zutil.c)"
  rm -f "$GENOUT"/*.o
  for f in $GEN_SRCS; do
    o="$GENOUT/$(echo "$f" | tr / _).o"
    "$CC" -c "$GEN/$f" -o "$o" $GEN_CF -DINLINE="static inline" || exit 1
  done
  (cd "$GENOUT" && ls *.o | xargs "$TC/bin/ar.exe" rcs "$OUT/libgenesis_core.a")
)

echo "== Beetle VB core (Virtual Boy) =="
VB="$ROOT/third_party/beetle_vb"
VBOUT="$OUT/core_beetle_vb"
mkdir -p "$VBOUT"
VB_DEFS="-D__LIBRETRO__ -DFRONTEND_SUPPORTS_RGB565 -DWANT_16BPP -DHAVE_NO_LANGEXTRA -DSTDC_HEADERS -D__STDC_LIMIT_MACROS -DMEDNAFEN_VERSION=\"0.9.31\" -DMEDNAFEN_VERSION_NUMERIC=931 -DNDEBUG -D_GNU_SOURCE -DINLINE=inline"
VB_INC="-I$VB -I$VB/mednafen -I$VB/mednafen/include -I$VB/mednafen/hw_sound -I$VB/mednafen/hw_cpu -I$VB/mednafen/hw_misc -I$VB/libretro-common/include"
VB_C_SRCS="mednafen/vb/vsu.c mednafen/vb/input.c mednafen/vb/timer.c mednafen/vb/vip.c mednafen/hw_cpu/v810/fpu-new/softfloat.c mednafen/sound/Blip_Buffer.c mednafen/state.c mednafen/settings.c"
VB_CXX_SRCS="mednafen/hw_cpu/v810/v810_cpu.cpp mednafen/mempatcher.cpp libretro.cpp libretro_vr.cpp"
rm -f "$OUT/libbeetle_vb_core.a"
(
  cd "$VB"
  rm -f "$VBOUT"/*.o
  for f in $VB_C_SRCS; do
    o="$VBOUT/c_$(echo "$f" | tr / _).o"
    "$CC" -c "$VB/$f" -o "$o" -std=gnu11 -O2 $VB_DEFS $VB_INC -include "$VB/rename_libretro.h" -w || exit 1
  done
  for f in $VB_CXX_SRCS; do
    o="$VBOUT/cxx_$(echo "$f" | tr / _).o"
    "$CXX" -c "$VB/$f" -o "$o" -std=gnu++14 -O2 -fno-strict-aliasing $VB_DEFS $VB_INC -include "$VB/rename_libretro.h" -w || exit 1
  done
  (cd "$VBOUT" && ls *.o | xargs "$TC/bin/ar.exe" rcs "$OUT/libbeetle_vb_core.a")
)

echo "== Game & Watch core (gw-libretro) =="
GW="$ROOT/third_party/gw"
GWOUT="$OUT/core_gw"
mkdir -p "$GWOUT"
GW_DEFS="-D__LIBRETRO__ -Drl_malloc=malloc -Drl_free=free -Dgwlua_malloc=malloc -Dgwlua_realloc=realloc -Dgwlua_free=free -Dgwrom_malloc=malloc -Dgwrom_free=free -DBZ_NO_STDIO -DHAVE_STDINT_H -DNDEBUG -D_GNU_SOURCE"
GW_INC="-I$GW -I$GW/src -I$GW/gwrom -I$GW/gwlua -I$GW/bzip2 -I$GW/lua/src -I$GW/retroluxury/src"
GW_CF="-std=gnu99 -O2 $GW_DEFS $GW_INC -include $GW/rename_libretro.h -w"
GW_SRCS="src/libretro.c src/libretro_version.c src/missing.c gwrom/gwrom.c gwlua/bsreader.c gwlua/functions.c gwlua/gwlua.c gwlua/image.c gwlua/ref.c gwlua/sound.c gwlua/timer.c retroluxury/src/rl_backgrnd.c retroluxury/src/rl_image.c retroluxury/src/rl_map.c retroluxury/src/rl_rand.c retroluxury/src/rl_sound.c retroluxury/src/rl_sprite.c retroluxury/src/rl_tile.c retroluxury/src/rl_version.c bzip2/blocksort.c bzip2/huffman.c bzip2/crctable.c bzip2/randtable.c bzip2/compress.c bzip2/decompress.c bzip2/bzlib.c lua/src/lapi.c lua/src/lcode.c lua/src/lctype.c lua/src/ldebug.c lua/src/ldo.c lua/src/ldump.c lua/src/lfunc.c lua/src/lgc.c lua/src/llex.c lua/src/lmem.c lua/src/lobject.c lua/src/lopcodes.c lua/src/lparser.c lua/src/lstate.c lua/src/lstring.c lua/src/ltable.c lua/src/ltm.c lua/src/lundump.c lua/src/lvm.c lua/src/lzio.c lua/src/lauxlib.c lua/src/lbaselib.c lua/src/lbitlib.c lua/src/lcorolib.c lua/src/ldblib.c lua/src/lmathlib.c lua/src/lstrlib.c lua/src/ltablib.c lua/src/lutf8lib.c lua/src/loadlib.c"
rm -f "$OUT/libgw_core.a"
(
  cd "$GW"
  rm -f "$GWOUT"/*.o
  for f in $GW_SRCS; do
    o="$GWOUT/$(echo "$f" | tr / _).o"
    "$CC" -c "$GW/$f" -o "$o" $GW_CF || exit 1
  done
  (cd "$GWOUT" && ls *.o | xargs "$TC/bin/ar.exe" rcs "$OUT/libgw_core.a")
)

echo "== PokeMini core (Pokemon Mini) =="
PM="$ROOT/third_party/pokemini"
PMOUT="$OUT/core_pokemini"
mkdir -p "$PMOUT"
PM_DEFS="-D__LIBRETRO__ -DNDEBUG -D_GNU_SOURCE -DHAVE_STDINT_H"
PM_INC="-I$PM/libretro -I$PM/libretro/libretro-common/include -I$PM/source -I$PM/resource -I$PM/freebios"
PM_CF="-std=gnu11 -O2 $PM_DEFS $PM_INC -include $PM/rename_libretro.h -w"
PM_SRCS="freebios/freebios.c source/CommandLine.c source/Hardware.c source/Joystick.c source/MinxAudio.c source/MinxColorPRC.c source/MinxCPU_CE.c source/MinxCPU_CF.c source/MinxCPU_SP.c source/MinxCPU_XX.c source/MinxCPU.c source/MinxIO.c source/MinxIRQ.c source/MinxLCD.c source/MinxPRC.c source/MinxTimers.c source/Multicart.c source/PMCommon.c source/PokeMini.c source/Video_x1.c source/Video_x2.c source/Video_x3.c source/Video_x4.c source/Video_x5.c source/Video_x6.c source/Video_x7.c source/Video.c resource/PokeMini_ColorPal.c libretro/libretro.c libretro/libretro-common/streams/memory_stream.c"
rm -f "$OUT/libpokemini_core.a"
(
  cd "$PM"
  rm -f "$PMOUT"/*.o
  for f in $PM_SRCS; do
    o="$PMOUT/$(echo "$f" | tr / _).o"
    "$CC" -c "$PM/$f" -o "$o" $PM_CF || exit 1
  done
  (cd "$PMOUT" && ls *.o | xargs "$TC/bin/ar.exe" rcs "$OUT/libpokemini_core.a")
)

echo "== Yabause core (Sega Saturn) =="
YB="$ROOT/third_party/yabause"
YBOUT="$OUT/core_yabause"
mkdir -p "$YBOUT"
YB_DEFS="-D__LIBRETRO__ -DNO_CLI -DHAVE_SYS_TIME_H -DHAVE_GETTIMEOFDAY -DHAVE_STDINT_H=1 -DVERSION=\"0.9.15\" -DHAVE_MUSASHI=1 -DUSE_16BPP=1 -DUSE_RGB_565=1 -DHAVE_THREADS=1 -DENABLE_CHD=1 -DHAVE_LROUND -D_7ZIP_ST -DFLAC__HAS_OGG=0 -DFLAC__NO_DLL -DPACKAGE_VERSION=\"1.3.3\" -DENABLE_ZLIB=1 -DHAVE_NO_LANGEXTRA -DSIZEOF_DOUBLE=8 -D_GNU_SOURCE -DNDEBUG -DHAVE_FSEEKO=1 -DARCH_IS_WINDOWS=1 -DHAVE_SSE=0"
YB_INC="-I$YB/src/libretro -I$YB/src -I$YB/src/libretro/libretro-common/include -I$YB/src/musashi -I$YB/src/libchdr/include -I$YB/src/libchdr/deps/lzma-19.00/include -I$YB/src/libchdr/deps/flac-1.3.3/include -I$YB/src/libchdr/deps/flac-1.3.3/src/include -I$YB/src/libchdr/deps/zlib-1.2.11"
YB_CF="-std=gnu99 -O2 -fno-strict-aliasing $YB_DEFS $YB_INC -include $YB/rename_libretro.h -w"
YB_SRCS="src/osdcore.c src/bios.c src/cd-libretro.c src/cd_drive.c src/cheat.c src/coffelf.c src/cs0.c src/cs1.c src/cs2.c src/debug.c src/error.c src/gameinfo.c src/japmodem.c src/m68kcore.c src/memory.c src/movie.c src/mpeg_card.c src/netlink.c src/peripheral.c src/profile.c src/scspdsp.c src/scu.c src/sh2cache.c src/sh2core.c src/sh2d.c src/sh2idle.c src/sh2int.c src/sh2trace.c src/sh7034.c src/smpc.c src/ygr.c src/libchdr/src/libchdr_chd.c src/libchdr/src/libchdr_bitstream.c src/libchdr/src/libchdr_huffman.c src/libchdr/src/libchdr_flac.c src/libchdr/src/libchdr_cdrom.c src/libchdr/deps/flac-1.3.3/src/stream_decoder.c src/libchdr/deps/flac-1.3.3/src/format.c src/libchdr/deps/flac-1.3.3/src/bitreader.c src/libchdr/deps/flac-1.3.3/src/crc.c src/libchdr/deps/flac-1.3.3/src/memory.c src/libchdr/deps/flac-1.3.3/src/lpc.c src/libchdr/deps/flac-1.3.3/src/cpu.c src/libchdr/deps/flac-1.3.3/src/md5.c src/libchdr/deps/flac-1.3.3/src/fixed.c src/libchdr/deps/flac-1.3.3/src/windows_unicode_filenames.c src/libchdr/deps/lzma-19.00/src/LzmaEnc.c src/libchdr/deps/lzma-19.00/src/LzFind.c src/libchdr/deps/lzma-19.00/src/LzmaDec.c src/libchdr/deps/zlib-1.2.11/adler32.c src/libchdr/deps/zlib-1.2.11/crc32.c src/libchdr/deps/zlib-1.2.11/inffast.c src/libchdr/deps/zlib-1.2.11/inflate.c src/libchdr/deps/zlib-1.2.11/inftrees.c src/libchdr/deps/zlib-1.2.11/zutil.c src/junzip.c src/musashi/m68kcpu.c src/musashi/m68kops.c src/musashi/m68kopnz.c src/musashi/m68kopac.c src/musashi/m68kopdm.c src/m68kmusashi.c src/scsp.c src/snddummy.c src/vdp1.c src/vdp2.c src/vidshared.c src/vidsoft.c src/titan/titan.c src/yabause.c src/libretro/libretro.c src/thr-rthreads.c src/libretro/libretro-common/rthreads/rthreads.c"
rm -f "$OUT/libyabause_core.a"
(
  cd "$YB"
  rm -f "$YBOUT"/*.o
  for f in $YB_SRCS; do
    o="$YBOUT/$(echo "$f" | tr / _).o"
    "$CC" -c "$YB/$f" -o "$o" $YB_CF || exit 1
  done
  (cd "$YBOUT" && ls *.o | xargs "$TC/bin/ar.exe" rcs "$OUT/libyabause_core.a")
)

echo "== rcheevos (host, RetroAchievements) =="
RC="$ROOT/third_party/rcheevos"
RCOUT="$OUT/rcheevos"
mkdir -p "$RCOUT"
RC_DEFS="-DNDEBUG -D_GNU_SOURCE -DHAVE_STDINT_H -DRC_NO_THREADS -DRC_HASH_NO_DISC -DRC_HASH_NO_ENCRYPTED -DRC_HASH_NO_ZIP"
RC_INC="-I$RC/include -I$RC/src -I$GAMB/libgambatte/libretro-common/include"
RC_CF="-std=gnu11 -O2 $RC_DEFS $RC_INC -w"
RC_SRCS="src/rc_client.c src/rc_compat.c src/rc_libretro.c src/rc_util.c src/rc_version.c \
  src/rapi/rc_api_common.c src/rapi/rc_api_editor.c src/rapi/rc_api_info.c src/rapi/rc_api_runtime.c src/rapi/rc_api_user.c \
  src/rcheevos/alloc.c src/rcheevos/condition.c src/rcheevos/condset.c src/rcheevos/consoleinfo.c src/rcheevos/format.c \
  src/rcheevos/lboard.c src/rcheevos/memref.c src/rcheevos/operand.c src/rcheevos/rc_validate.c src/rcheevos/richpresence.c \
  src/rcheevos/runtime.c src/rcheevos/runtime_progress.c src/rcheevos/trigger.c src/rcheevos/value.c \
  src/rhash/hash.c src/rhash/hash_rom.c src/rhash/md5.c"
for f in $RC_SRCS; do
  o="$RCOUT/$(echo "$f" | tr / _).o"
  [ -f "$o" ] || "$CC" -c "$RC/$f" -o "$o" $RC_CF
done
rm -f "$OUT/librcheevos_host.a"
(cd "$RCOUT" && ls *.o | xargs "$TC/bin/ar.exe" rcs "$OUT/librcheevos_host.a")

echo "== MTP responder (host: portable core + loopback USB transport) =="
# mtp_core.c / mtp_objects.c are the portable MTP protocol + object table
# (adapted from ounce-mtp, MIT); mtp_usb_switch.c compiles empty on the host,
# where host/mtp_usb_loopback.cpp provides the usbMtp* transport instead.
MTPCF="-std=gnu11 -O2 -Isource -Wall -Wno-unused-parameter -Wno-unused-variable -Wno-sign-compare"
for f in mtp_core mtp_objects mtp_usb_switch; do
  "$CC" -c "$ROOT/source/$f.c" -o "$OUT/app/$f.o" $MTPCF
done
"$CXX" -c "$ROOT/host/mtp_usb_loopback.cpp" -o "$OUT/app/mtp_usb_loopback.o" $CXXF -Wall

echo "== App (host) =="
for f in "$ROOT"/source/*.cpp; do
  b="$(basename "$f")"
  [ "$b" = "main.cpp" ] && continue
  "$CXX" -c "$f" -o "$OUT/app/${b%.cpp}.o" $CXXF -DRETRO_HOST_TEST -Wall -Wno-unused-parameter -Wno-unused-variable
done
"$CXX" -c "$ROOT/host/host_main.cpp" -o "$OUT/app/host_main.o" $CXXF -DRETRO_HOST_TEST -Wall
"$CXX" -c "$ROOT/host/host_autopilot.cpp" -o "$OUT/app/host_autopilot.o" $CXXF -DRETRO_HOST_TEST -Wall

echo "== Link =="
"$CXX" -o "$OUT/retro-online-host.exe" "$OUT"/app/*.o "$OUT"/core/*.o "$OUT/libfceumm_core.a" \
  "$OUT/libsnes9x_core.a" "$OUT/mgba-host-build/mgba_libretro.a" \
  "$OUT/libgenesis_core.a" "$OUT/libbeetle_vb_core.a" \
  "$OUT/libgw_core.a" "$OUT/libpokemini_core.a" "$OUT/libyabause_core.a" "$OUT/librcheevos_host.a" \
  -L"$TC/lib" -lSDL2 -lSDL2_ttf -lSDL2_image -lws2_32 -lwinhttp -lshlwapi -lole32 -luuid -lwinmm -lm -static-libgcc -static-libstdc++
cp "$TC/bin/SDL2.dll" "$TC/bin/SDL2_ttf.dll" "$TC/bin/SDL2_image.dll" "$OUT/"
echo "Built $OUT/retro-online-host.exe"

echo "== MTP protocol test (loopback USB, no hardware) =="
# Drives a full MTP session against MtpServer's worker thread: listings,
# properties, downloads, uploads (SendObjectInfo / SendObjectPropList),
# rename/move/delete, zero-length packets and name protections.
"$CXX" -c "$ROOT/host/mtp_test_main.cpp" -o "$OUT/mtp_test_main.o" $CXXF -Wall
"$CXX" -o "$OUT/mtp-test.exe" "$OUT/app/mtp_core.o" "$OUT/app/mtp_objects.o" "$OUT/app/mtp_usb_switch.o" \
  "$OUT/app/mtp_server.o" "$OUT/app/mtp_usb_loopback.o" "$OUT/app/fs_utils.o" "$OUT/mtp_test_main.o" \
  -L"$TC/lib" -lSDL2 -lws2_32 -lshlwapi -lole32 -luuid -static-libgcc -static-libstdc++
echo "Built $OUT/mtp-test.exe"
