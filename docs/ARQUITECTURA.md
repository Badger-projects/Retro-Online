# Arquitectura de Retro Online

## Visión general

Retro Online es una aplicación C++17 sobre SDL2 que actúa como frontend de una colección de núcleos libretro enlazados estáticamente. El mismo código fuente produce dos NRO:

- **Switch 2** (`retro-online.nro`): kaiHEN / hbmenu, `libnx` + `libounce` (OunceVK), con todos los núcleos, JIT de Mupen64Plus y lanzador de Dolphin NX.
- **Switch 1** (`retro-online-switch1.nro`): Atmosphere / hbmenu, `libnx` + portlibs de Switch, sin núcleo de Nintendo 64 (`RETRO_NO_N64`).

```text
 SD (roms/, covers/, saves/, states/)
        |
        v
 +-------------------------------+        +-----------------------------+
 | App (source/app.cpp,          |        | CoreHost (core_host.cpp)    |
 | app_ui.cpp, settings.cpp)     |------->|  frontend libretro mínimo   |
 |  - biblioteca y filtros       |        |  callbacks de vídeo/audio/  |
 |  - ajustes por consola        |        |  entrada y opciones         |
 |  - bucle de juego, pausa,     |        +--------------+--------------+
 |    estados, rebobinado        |                       |
 |  - Game Link, netplay, LDN    |                       v
 |  - FTP/MTP, registro          |        Gambatte, FCEUmm, Snes9x, mGBA,
 +---------------+---------------+        Genesis Plus GX, Beetle VB,
                 |                        Mupen64Plus-Next, Yabause,
                 |                        gw-libretro, PokeMini
                 v
        Gfx (SDL_Renderer, lienzo virtual 1280x720)
        AudioOut (ring buffer + remuestreo a 48 kHz)
        Input (SDL GameController + teclado + táctil)
```

GameCube no usa `CoreHost`: la entrada de la biblioteca se marca como externa y `App::launchDolphinNx()` encadena el NRO de Dolphin NX con `envSetNextLoad()`.

## Módulos principales

| Módulo | Responsabilidad |
| --- | --- |
| `source/app.cpp` | Escaneo de ROMs, biblioteca, lanzamiento de juegos, ajustes, estados, rebobinado, bucle de juego, pausa, Game Link, netplay, FTP/MTP, actualización del NRO |
| `source/app_ui.cpp` | Render de todas las pantallas y del diagrama de mando de cada consola |
| `source/core_host.cpp` | Carga de núcleos, opciones, memoria de batería/RTC, serialización y conversión de fotogramas a ARGB8888 |
| `source/settings.cpp` | `config.ini`, perfiles por consola, listas de acciones y remapeo |
| `source/input.cpp` | Mandos SDL, teclado, táctil, pulsaciones largas y botones Turbo |
| `source/gfx.cpp`, `shader.cpp` | Primitivas 2D, texturas, shaders de imagen y escalado |
| `source/audio.cpp` | Salida SDL a 48 kHz con remuestreo lineal desde la frecuencia del núcleo |
| `source/netplay.cpp` | Protocolo TCP de netplay: handshake, cola de entradas, retardo adaptativo, pausa |
| `source/ldn_link.cpp` | Salas LDN locales para Game Link de Game Boy/Color |
| `source/ftp_server.cpp` | Servidor FTP anónimo sobre la SD |
| `source/mtp_*` | Servidor MTP USB (transporte, objetos y capa de servicio) |
| `source/n64_gl.cpp` | Contexto GLES3 fuera de pantalla y lectura de fotogramas para N64 |
| `source/i18n.cpp` | Carga de `strings.json` y traducciones adicionales |

## Núcleos y opciones

`App::applyCoreVariables()` fija las opciones comunes de cada núcleo (vídeo, audio, sincronización, Game Link) antes de `CoreHost::load()`. Cada núcleo expone sus funciones `retro_*` con un prefijo propio (`nes_retro_*`, `snes_retro_*`, `gba_retro_*`, `md_retro_*`, `vb_retro_*`, `gw_retro_*`, `pmini_retro_*`, `yabause_retro_*`, `n64_retro_*`, `gambatte_retro_*`) para que puedan convivir enlazados en el mismo binario. Los núcleos se compilan como bibliotecas estáticas con sus Makefiles en `third_party/<núcleo>/`.

Los núcleos que no son de Nintendo 64 presentan un búfer RGB565 o XRGB8888 que `CoreHost` convierte a ARGB8888 para la textura SDL. N64 renderiza con GLideN64 en un FBO GLES3 (640×480) y se lee de vuelta.

## Datos en la SD

- `roms/<sistema>/`: ROMs e imágenes de disco.
- `switch/retro-online/config.ini`: ajustes globales y secciones `[console.<clave>]`.
- `switch/retro-online/saves/`: batería y RTC.
- `switch/retro-online/states/`: puntos de suspensión y reanudación con miniaturas.
- `switch/retro-online/covers/<sistema>/`: carátulas.
- `switch/retro-online/favorites.txt`, `recent.txt`: listas de biblioteca.
- `switch/retro-online/lang/`: traducciones externas.
- `switch/retro-online/retro-online.log`: registro de diagnóstico.

## Netplay

El anfitrión escucha en el puerto configurado y el invitado se conecta por TCP con `TCP_NODELAY`. El handshake (`HELLO`/`REJECT`/`PING`/`PONG`/`START`/`SRAM`/`READY`) comprueba sistema, núcleo, tamaño y hash FNV-1a de la ROM, mide el RTT y, si hace falta, transfiere la batería del anfitrión.

Durante la partida cada lado mantiene dos colas (`localQ_`, `remoteQ_`) con claves de fotograma consecutivas. El retardo inicial se calcula con el RTT y crece automáticamente si las esperas acumuladas superan el umbral (`reportStall`). Si la entrada remota aún no ha llegado, el bucle espera sondeando el socket cada 1 ms en lugar de descartar el fotograma. `PING`/`PONG` periódicos registran el RTT real. Los mensajes `PAUSE`/`RESUME` congelan ambos lados y `BYE` cierra la sesión.

## Compilación

- `retro-online/Makefile`: objetivo Switch 2 por defecto y `PLATFORM=switch1` para Switch 1.
- `tools/build.ps1`: compila Switch 2 desde Windows/MSYS2 y crea el junction sin espacios.
- `tools/build.sh` y `tools/build-switch1.sh`: compilación desde MSYS2.
- `third_party/<núcleo>/Makefile`: compila cada núcleo y deja su `.a` en `lib/` (Switch 2) o `lib/switch1/` (Switch 1).
- `host/`: arnés de escritorio con autopilot para probar la interfaz y los flujos sin consola.

Los detalles de uso y configuración están en el [README](../README.md) y el [FAQ](../FAQ.md).
