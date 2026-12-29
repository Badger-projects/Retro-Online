# Mupen64Plus-Next + GLideN64 (Nintendo 64) para Retro Online

NÃºcleo estÃ¡tico usado por Retro Online en Switch 2 (`lib/libmupen64_next_core.a`).
Procede del proyecto [NS2xN64-Enhanced](https://github.com/blueshockz47/NS2xN64-Enhanced)
(GPL-2.0-or-later), que a su vez parte de
[libretro/mupen64plus-libretro-nx](https://github.com/libretro/mupen64plus-libretro-nx)
en el commit `8743664a32d389343bdaeec7bf34d6eafe1f6e87` con sus parches para Switch 2
(GLideN64 sobre GLES3, dinarec ARM64 con la API JIT de kaiHEN, liberaciÃ³n de recursos al
cerrar el cartucho, parser de cÃ³digos seguro y resultado real de `retro_unserialize`).
Los parches estÃ¡n en esta misma carpeta (`0001..0006-*.patch`).

## CompilaciÃ³n (resumen)

Requisitos: devkitPro con devkitA64, libnx de libounce, `portlibs/switch2` con
`kaihen.h`/`kaihen-jit.o` (libkaihen) y CMake no es necesario. Desde MSYS2:

```bash
export DEVKITPRO=/opt/devkitpro
export PATH=/d/Program Files/Git/usr/bin:/opt/devkitpro/devkitA64/bin:/opt/devkitpro/tools/bin:$PATH
# 1) Extraer el cÃ³digo fuente de Mupen64Plus-Next 8623e49 (o el archivo vendor del source kit
#    de NS2xN64-Enhanced) en un directorio de trabajo y aplicar los parches 0001..0006 en orden:
#    patch -p1 < 0001-retire-cartridge-resources.patch ... (etc.)
# 2) Compilar la librerÃ­a estÃ¡tica con las mismas opciones que NS2xN64-Enhanced:
make -j8 platform=libnx ARCH=aarch64 LIBNX=$DEVKITPRO/libounce WITH_DYNAREC=aarch64 GLES3=1 HAVE_LTCG=0 \
  CC=aarch64-none-elf-gcc CXX=aarch64-none-elf-g++ \
  CPUOPTS="-O3 -DNDEBUG -fsigned-char -ffast-math -fno-strict-aliasing -fomit-frame-pointer -mcpu=cortex-a78c+crypto -mtp=soft -D__SWITCH2__=1 -I$DEVKITPRO/portlibs/switch2/include"
# -> mupen64plus_next_libretro_libnx.a
```

## Aislamiento de sÃ­mbolos para Retro Online

Mupen64Plus-Next define los mismos sÃ­mbolos globales que los otros nÃºcleos
(`retro_*`, tablas `option_*`, `environ_cb`, `log_cb`, `config`, `input`, `md5_finish`,
helpers de `libretro-common`, zlib, libpng, minizip...). Para poder enlazarlo junto a
Gambatte, FCEUmm, Snes9x, mGBA, Genesis Plus GX y Beetle VB se renombraron los sÃ­mbolos
definidos que colisionan o que pertenecen a librerÃ­as comunes con el prefijo `n64_`
(`n64_retro_*`, `n64_option_*`, `n64_png_*`, `n64_crc32`, `n64_environ_cb`, ...):

```bash
aarch64-none-elf-objcopy --redefine-syms=rename_symbols.map \
  mupen64plus_next_libretro_libnx.a lib/libmupen64_next_core.a
```

`rename_symbols.map` contiene las 677 correspondencias usadas. Gracias a ello Mupen usa
sus propias copias de zlib/libpng sin chocar con las del sistema (`libz`, `libpng` de
SDL_image) y sus puntos de entrada libretro se llaman `n64_retro_*` en
`source/core_host.cpp`.

## IntegraciÃ³n en Retro Online

- El nÃºcleo solo pide render hardware GLES3 (`SET_HW_RENDER`) y dibuja en un FBO
  (`get_current_framebuffer`). `source/n64_gl.cpp` crea un contexto EGL/GLES3 propio
  (pbuffer o, si no, surface de ventana/surfaceless), un FBO RGBA8 640Ã—480 con
  depth24-stencil8, deja el contexto de SDL guardado y lo restaura tras cada llamada al
  nÃºcleo. Cada fotograma se lee con `glReadPixels` y se convierte a ARGB8888 para el
  renderizador SDL existente.
- El nÃºcleo se enlaza en `Makefile` con `-lmupen64_next_core -lGLESv2` y el objeto
  `$(DEVKITPRO)/portlibs/switch2/lib/kaihen-jit.o` (API JIT de kaiHEN).
- Solo estÃ¡ disponible en la compilaciÃ³n de Switch (`__SWITCH__`); el arnÃ©s de escritorio
  compila un stub y muestra el aviso de "nÃºcleo aÃºn no integrado".
- Licencia del nÃºcleo: GPLv2 (ver `LICENSE`); GLideN64 y el resto de componentes conservan
  sus licencias en sus respectivas carpetas. Retro Online es GPL-2.0-only y este nÃºcleo es
  GPL-2.0-or-later (compatible).

