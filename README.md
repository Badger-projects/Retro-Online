# Retro Online

**Retro Online** es un frontend multi-consola para **Nintendo Switch 2 (kaiHEN / hbmenu)** y **Nintendo Switch 1 (Atmosphere / hbmenu)** con una interfaz propia inspirada en las aplicaciones retro de consola: biblioteca de carátulas, perfiles de ajustes por sistema, mandos configurables, estados de suspensión, rebobinado, enlace local/online y servidores FTP y MTP integrados.

![Pantalla de arranque de Retro Online](docs/screenshots/splash.png)

| Biblioteca | Selector de consola |
| --- | --- |
| ![Biblioteca filtrada por GameCube](docs/screenshots/biblioteca-gamecube.png) | ![Desplegable de consolas](docs/screenshots/selector-consola.png) |

Versión actual: **1.0**.

## Sistemas soportados

| Sistema | Núcleo | Extensiones | Carpeta en la SD | Notas |
| --- | --- | --- | --- | --- |
| Game Boy / Game Boy Color | Gambatte | `.gb` `.gbc` `.dmg` | `roms/gb`, `roms/gbc` | Batería, RTC, estados, Game Link por red y LDN |
| NES / Famicom | FCEUmm | `.nes` `.unf` | `roms/nes` | Batería, estados, 2 jugadores, netplay |
| SNES / Super Famicom | Snes9x | `.sfc` `.smc` `.fig` `.swc` (y sin extensión en `roms/snes`) | `roms/snes` | Batería, RTC, estados, 2 jugadores, netplay |
| Game Boy Advance | mGBA | `.gba` | `roms/gba` | Batería, estados, Game Link por red |
| Mega Drive / Genesis | Genesis Plus GX | `.md` `.gen` `.smd` `.bin` | `roms/megadrive`, `roms/genesis`, `roms/md` | Batería, estados, 2 jugadores, netplay |
| Master System | Genesis Plus GX | `.sms` | `roms/sms`, `roms/mastersystem` | Batería, estados, netplay |
| Game Gear | Genesis Plus GX | `.gg` | `roms/gg`, `roms/gamegear` | Batería, estados, netplay |
| Virtual Boy | Beetle VB | `.vb` `.vboy` | `roms/vb`, `roms/virtualboy` | Batería, estados |
| Nintendo 64 | Mupen64Plus-Next + GLideN64 | `.n64` `.z64` `.v64` | `roms/n64` | Solo en Switch 2 (JIT kaiHEN), batería, estados, 2 jugadores |
| Sega Saturn | Yabause | `.chd` `.cue` `.iso` `.mds` `.ccd` `.m3u` | `roms/saturn`, `roms/segasaturn` | Batería, estados, netplay; sin rebobinado |
| Game & Watch | gw-libretro | `.mgw` | `roms/gw`, `roms/gameandwatch` | Batería; sin estados ni rebobinado |
| Pokémon Mini | PokeMini | `.min` | `roms/pokemini`, `roms/min` | Batería; FreeBIOS integrada |
| GameCube | Dolphin NX (externo) | `.iso` `.gcm` `.rvz` `.wia` `.ciso` `.gcz` | `roms/gc`, `roms/gamecube`, `roms/ngc` | Lanzador desde la biblioteca; requiere Dolphin NX instalado |

La build de **Switch 1** incluye todos los sistemas anteriores salvo Nintendo 64. La build de **Switch 2** añade Nintendo 64 y el lanzador de GameCube para `dolphin-nx2.nro`.

## Funciones

### Biblioteca
- Escaneo automático de `roms/*` con título limpio derivado del nombre del archivo (sin etiquetas de región ni paréntesis) y detección del sistema por extensión y cabecera.
- Rejilla de carátulas con portada propia o ilustración del sistema si falta la imagen; carátulas en `covers/<sistema>/<juego>.png`.
- Orden **A-Z** o **Recientes**, **favoritos** (siempre arriba), barra lateral con **Biblioteca**, **Puntos de suspensión**, **Ajustes** y **Consola**.
- Desplegable visual de consolas (solo muestra las que tienen juegos) y cambio rápido con izquierda/derecha.
- Búsqueda visual por perfiles: cada consola recuerda su propio orden, filtro de favoritos y ajustes.
- Arrastre táctil con inercia y ajuste a la fila más cercana.

### Juego
- Pantalla completa con fondo de puntos, escalado entero (*pixel perfect*), proporción original, 4:3 o 16:9.
- Shaders: **Nítido**, **Suave**, **Scanlines**, **Rejilla LCD** y **Pixel Transparency** (con intensidad regulable), más estela LCD opcional para Game Boy/Color.
- Contador de FPS opcional y audio estéreo con remuestreo de la frecuencia nativa del núcleo a 48 kHz.
- **Rebobinado estilo NSO**: instantánea cada 2 s (hasta 8, ~16 s) con miniatura; `ZL` abre la línea temporal, izquierda/derecha elige, `A` restaura y `B` cancela.
- **Avance rápido** manteniendo `ZR` (x4, sin sonido).
- **Pausa** con `ZL+ZR`: Continuar, Cargar/Crear punto de suspensión, Reiniciar juego, Ajustes y Salir a la biblioteca.
- **Estados**: 4 ranuras manuales con miniatura y fecha, punto de suspensión automático y estado de reanudación al salir. Los estados se validan contra la ROM y el núcleo antes de cargarse.
- **Guardado de batería** `.sav` y RTC `.rtc` volcados periódicamente y al salir; la memoria de GameCube la gestiona Dolphin NX.

### Mandos y jugadores
- Mando 1 para la interfaz y jugador 1; segundo mando para jugador 2 en NES, SNES, Mega Drive, Master System, Game Gear y N64.
- Remapeo completo por consola sobre el **diagrama del mando** o en **lista**, incluyendo botones Turbo, Retroceso y Avance rápido.
- Cruceta o stick izquierdo como cruceta; sticks y gatillos analógicos para N64.
- Mandos de GameCube: se configuran dentro de Dolphin NX.

### Ajustes
- Perfil independiente por consola (`[console.<sistema>]`) y perfil global **Todas** para Pantalla, Color, Sonido, Controles y Biblioteca.
- **Pantalla**: modo de escala, shader, intensidad, estela LCD, FPS.
- **Color**: 12 paletas para Game Boy y corrección de color GBC.
- **Sonido**: volumen.
- **Controles**: diagrama o lista de botones, con detección del mando conectado.
- **Biblioteca**: orden, solo favoritos y reanudar al abrir.
- **Sistema**: idioma (ES/EN), reanudar al abrir, servidor FTP, servidor MTP, visor y borrado del registro, estado de la última sesión y actualización del NRO.
- **Enlace**: modo de conexión (desactivado, servidor, cliente, sala local o buscar sala), puerto 56400–56409, IP del servidor e IP local.

### Multijugador y enlace

**Game Link de Game Boy / Game Boy Color** (Gambatte):
- Por red TCP en modo **Servidor** / **Cliente** con IP y puerto.
- **LDN local** sin router: *Local · crear sala* / *Local · buscar sala* entre dos consolas (Switch 2 y/o Switch 1).
- Chapas de estado en el juego y en la pausa, avisos de conexión/pérdida y registro en el log.

**Game Link de Game Boy Advance** (mGBA):
- Por red UDP en modo **Servidor** / **Cliente**, con puerto e IP configurables.

**Netplay de 2 jugadores** (NES, SNES, Mega Drive, Master System, Game Gear y Saturn):
- Cada consola ejecuta el mismo juego y solo viajan las entradas del mando; el anfitrión es el jugador 1 y el invitado el jugador 2.
- Protocolo TCP con `TCP_NODELAY`, handshake que comprueba sistema, núcleo, tamaño y hash de la ROM, y sincroniza la batería (la partida del anfitrión manda).
- Retardo de entrada adaptativo: comienza en 1 fotograma y crece automáticamente si la red acumula esperas; las esperas cortas se absorben sondeando el socket cada 1 ms.
- Pausa compartida (`ZL+ZR`), estados/rebobinado/avance rápido desactivados durante la sesión, salida y desconexión limpias.
- En partidas de un jugador, deja **Modo de conexión = Desactivado** para no esperar al rival.

### Red y archivos
- **Servidor FTP integrado** (Ajustes → Sistema, puerto 5000): acceso anónimo a la raíz de la SD para copiar ROMs, carátulas, partidas o `config.ini` desde el PC.
- **Servidor MTP por USB integrado** (Ajustes → Sistema): la consola aparece en el PC como dispositivo MTP con la SD en lectura/escritura; se identifica como **Nintendo Switch 2** o **Nintendo Switch** según la build.
- **Actualización desde la app**: si se copia un NRO nuevo como `retro-online.nro.new`, al abrir la app ofrece instalarlo y reiniciar.

### GameCube con Dolphin NX
- Los discos de GameCube aparecen en la biblioteca como una consola más (icono propio, carátula o marcador `GC`).
- Al pulsar `A` en un juego, Retro Online guarda el histórico y encadena **Dolphin NX** con `--game <ruta>` mediante el mecanismo *NextLoad* de hbmenu.
- En Switch 2 usa `sdmc:/switch/dolphin/dolphin-nx2.nro`; en Switch 1, `sdmc:/switch/dolphin/dolphin.nro`.
- Requiere Dolphin NX instalado y abrir Retro Online desde hbmenu con memoria completa; mandos, guardados, memory card, estados y vídeo se gestionan dentro de Dolphin.

### Idiomas y registro
- Interfaz en **español** e **inglés**; se pueden añadir traducciones sin recompilar en `sdmc:/switch/retro-online/lang/*.json` (las claves que falten caen al español).
- Registro de diagnóstico `retro-online.log` con arranque, carga de ROM/núcleo, audio, memoria, conexiones, errores y latido periódico; visor integrado en Ajustes → Sistema.
- Aviso de cierre inesperado si la sesión anterior no terminó limpiamente (`session.lock`).

## Controles

### Biblioteca

| Botón | Acción |
| --- | --- |
| Cruceta / stick | Mover entre carátulas (izquierda en la primera columna abre la barra lateral) |
| `A` | Iniciar juego (o rescanear si la biblioteca está vacía) |
| `X` | Alternar orden A-Z / Recientes |
| `ZL` | Marcar / desmarcar favorito |
| `Y` | Abrir / cerrar desplegable de consolas |
| `L` / `R` | Saltar una fila |
| `+` | Abrir Ajustes |
| `B` | Salir |

En la pantalla táctil: toca el icono superior izquierdo para el desplegable de consolas, toca una carátula para seleccionarla y otra vez para iniciarla, y arrastra en vertical sobre la rejilla para desplazarte.

### Durante el juego

| Botón Switch | Acción |
| --- | --- |
| Cruceta / stick izquierdo | D-pad |
| `A` / `B` | Botones A / B (mapeo por defecto) |
| `+` / `-` | Start / Select |
| `X` / `Y` | Botones X / Y o Turbo A / Turbo B según consola |
| `L` / `R` | Botones L / R del juego |
| `ZL` (pulsar) | Línea temporal de rebobinado (izquierda/derecha elige, `A` restaura) |
| `ZR` (mantener) | Avance rápido x4 |
| `ZL` + `ZR` | Menú de pausa |

En N64 el stick izquierdo es el stick analógico, el derecho los botones C, `L`/`R` los gatillos y `ZL`/`ZR` el gatillo Z. En Mega Drive `-` es Mode y `L`/`R` son X/Z. Todo el mapeo se puede cambiar por consola en Ajustes → Controles.

### Pausa

Arriba/abajo elige **Continuar**, **Cargar punto de suspensión**, **Crear punto de suspensión**, **Reiniciar juego**, **Ajustes** o **Salir a la biblioteca**. `A` actúa; en Cargar/Crear, arriba/abajo elige la ranura y `A` carga o guarda. `B` vuelve o reanuda.

## Instalación

1. Descarga el paquete de tu consola desde la página de releases:
   - `retro-online-v1.0-switch2.zip` → extrae `switch/retro-online/retro-online.nro` en la raíz de la SD.
   - `retro-online-v1.0-switch1.zip` → mismo destino en la SD de Switch 1.
2. Deja un único `retro-online.nro` dentro de `switch/retro-online/`.
3. Copia tus ROMs en `roms/<sistema>/` (consulta la tabla de sistemas y el [FAQ](FAQ.md)).
4. Para GameCube, instala Dolphin NX en `switch/dolphin/` (`dolphin-nx2.nro` en Switch 2, `dolphin.nro` en Switch 1) y copia los discos en `roms/gc/`.
5. Abre **Retro Online** desde hbmenu. En Switch 2 necesita kaiHEN; en Switch 1, Atmosphere con hbmenu.

La app no incluye ROMs, BIOS ni carátulas.

## Compilar

### Requisitos
- MSYS2 en `C:\msys64` con `make`, `git`, `python` y las herramientas de devkitPro en `/opt/devkitpro`.
- **Switch 2**: devkitPro (`devkitA64`, `libnx`) + `switch-dev` + `ounce-devkit` (incluye `libounce`, OunceVK y sus reglas de compilación en `$(DEVKITPRO)/libounce`).
- **Switch 1**: devkitPro (`devkitA64`, `libnx`) y portlibs de Switch (SDL2, SDL2_image, SDL2_ttf, freetype, harfbuzz, libpng, libjpeg, libwebp, zlib, bzip2).
- Las rutas con espacios no son compatibles con los Makefiles de devkitPro; `tools/build.ps1` crea automáticamente un junction sin espacios en `%USERPROFILE%\homebrew`.

### Comandos

```powershell
# Switch 2 (kaiHEN): compila y deja una copia en sd\switch\retro-online\
powershell -ExecutionPolicy Bypass -File tools\build.ps1

# Switch 2 desde cero
powershell -ExecutionPolicy Bypass -File tools\build.ps1 -Clean

# Switch 1 (MSYS2, desde retro-online/)
sh tools/build-switch1.sh
```

Los núcleos de `third_party/<núcleo>/` se compilan con su propio `Makefile` (bibliotecas en `third_party/<núcleo>/lib/` para Switch 2 y `lib/switch1/` para Switch 1). Salidas:

- Switch 2: `retro-online.nro`
- Switch 1: `retro-online-switch1.nro`

El icono del NRO se genera con `tools/make-icon.ps1`; las carátulas con `tools/scrape-covers.ps1` o `tools/scrape_covers.py` (requiere Python 3 y Pillow).

### Arnés de escritorio

`host/` contiene un arnés de pruebas para Windows que ejecuta la app con SDL2 y núcleos compilados para PC, con modos de autopilot para biblioteca, ajustes, diagramas, netplay, MTP y el lanzador de GameCube. No forma parte del NRO.

## Estructura del repositorio

| Ruta | Contenido |
| --- | --- |
| `retro-online/source/` | App C++17: `app` (lógica), `app_ui` (pantallas y diagramas), `core_host` (frontend libretro), `netplay`, `ldn_link`, `ftp_server`, `mtp_*`, `audio`, `input`, `gfx`, `settings`, `i18n`, `shader`, `fs_utils` |
| `retro-online/third_party/` | Núcleos libretro integrados y sus Makefiles |
| `retro-online/romfs/` | Traducciones (`lang/strings.json`), fuentes y textos de créditos incluidos en el NRO |
| `retro-online/tools/` | Scripts de compilación, despliegue, icono y descarga de carátulas |
| `retro-online/host/` | Arnés de pruebas de escritorio |
| `docs/` | Arquitectura y capturas |
| `FAQ.md` | Instalación de ROMs, carátulas, guardados, netplay y resolución de problemas |

## Créditos

Retro Online es posible gracias a estos proyectos y núcleos de código abierto:

- **Gambatte** — emulación de Game Boy / Game Boy Color y Game Link (proyecto Gambatte / libretro).
- **FCEUmm** — emulación de NES / Famicom (libretro).
- **Snes9x** — emulación de SNES / Super Famicom (equipo Snes9x / libretro).
- **mGBA** — emulación de Game Boy Advance y Game Link (endrift y colaboradores).
- **Genesis Plus GX** — emulación de Mega Drive / Genesis, Master System y Game Gear (ekeeke / libretro).
- **Beetle VB** — emulación de Virtual Boy (Mednafen / libretro).
- **Mupen64Plus-Next** y **GLideN64** — emulación de Nintendo 64 y render GLES3 (m4xw, gonetz y colaboradores).
- **Yabause** — emulación de Sega Saturn.
- **gw-libretro** — emulación de Game & Watch (incluye Lua, bzip2 y zlib).
- **PokeMini** — emulación de Pokémon Mini (FreeBIOS incluida).
- **Dolphin NX** — port de Dolphin para Switch 1/2 de [NaGaa95](https://github.com/NaGaa95/dolphin-nx), usado como lanzador externo de GameCube.
- **libretro** — API e infraestructura común de núcleos.
- **SDL2**, **SDL2_image**, **SDL2_ttf**, **FreeType**, **HarfBuzz**, **libpng**, **libjpeg**, **libwebp**, **zlib** y **bzip2** — entrada, audio, vídeo y fuentes.
- **libnx** y **ounce-devkit** (libounce, OunceVK) — soporte de homebrew para Switch 1 y Switch 2.
- **ounce-mtp** — base del servidor MTP USB integrado.
- **Fuentes**: Lato (Łukasz Dziedzic), Press Start 2P (CodeMan38) y Silkscreen (Jason Kottke).
- **Carátulas**: scraping opcional desde [libretro-thumbnails](https://github.com/libretro-thumbnails); no se incluyen carátulas en el repositorio.

Consulta el [FAQ](FAQ.md) para la configuración de ROMs, carátulas, guardados y conexiones.
