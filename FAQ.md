# Preguntas frecuentes (FAQ)

## ¿Dónde van las ROMs?

Cada sistema tiene su carpeta dentro de `roms/` en la raíz de la tarjeta SD (`sdmc:/roms/`). Crea la carpeta si no existe y copia ahí tus propias copias de seguridad.

| Sistema | Carpeta recomendada | Extensiones aceptadas | Notas |
| --- | --- | --- | --- |
| Game Boy / Color | `roms/gb`, `roms/gbc` | `.gb`, `.gbc`, `.dmg` | El título de Game Boy Color se detecta por la cabecera |
| NES / Famicom | `roms/nes` | `.nes`, `.unf` | Debe tener cabecera iNES o UNIF |
| SNES | `roms/snes` | `.sfc`, `.smc`, `.fig`, `.swc` | También archivos sin extensión dentro de `roms/snes` |
| Game Boy Advance | `roms/gba` | `.gba` | HLE BIOS; no necesitas BIOS externa |
| Mega Drive | `roms/megadrive`, `roms/genesis`, `roms/md` | `.md`, `.gen`, `.smd`, `.bin` | En `roms/saturn`, los `.bin` se reservan para los `.cue` |
| Master System | `roms/sms`, `roms/mastersystem` | `.sms` | |
| Game Gear | `roms/gg`, `roms/gamegear` | `.gg` | |
| Virtual Boy | `roms/vb`, `roms/virtualboy` | `.vb`, `.vboy` | |
| Nintendo 64 | `roms/n64` | `.n64`, `.z64`, `.v64` | Solo build de Switch 2; formatos big-endian, byte-swapped o word-swapped |
| Saturn | `roms/saturn`, `roms/segasaturn` | `.chd`, `.cue`, `.iso`, `.mds`, `.ccd`, `.m3u` | Un `.cue` necesita sus `.bin` en la misma carpeta |
| Game & Watch | `roms/gw`, `roms/gameandwatch` | `.mgw` | |
| Pokémon Mini | `roms/pokemini`, `roms/min` | `.min` | |
| GameCube | `roms/gc`, `roms/gamecube`, `roms/ngc` | `.iso`, `.gcm`, `.rvz`, `.wia`, `.ciso`, `.gcz` | Lanzador a Dolphin NX; ver más abajo |

Los nombres de archivo pueden incluir etiquetas como `(USA)` o `[T-En ...]`: Retro Online las elimina para mostrar un título limpio. Si dos sistemas tienen un juego con el mismo nombre base no hay problema: la biblioteca los separa por consola.

## ¿Cómo copio las ROMs a la SD?

Tres opciones:

1. **Lector de tarjetas**: copia las carpetas directamente a la raíz de la SD y vuelve a insertarla en la consola.
2. **Servidor MTP de Retro Online**: en la consola, Ajustes → Sistema → activa **Servidor MTP (USB)** y conecta el cable USB al PC. La consola aparece como *Nintendo Switch 2* o *Nintendo Switch*; copia los archivos en `SD Card/roms/...` y expulsa el dispositivo antes de desconectar.
3. **Servidor FTP de Retro Online**: en Ajustes → Sistema activa **Servidor FTP** y conecta el PC a la misma red. La dirección aparece en pantalla (`ftp://IP:5000`); usa un cliente FTP (FileZilla, WinSCP o `ftp` en consola) sin usuario ni contraseña.

La biblioteca se escanea al arrancar. Si añades ROMs con la app abierta, cierra y vuelve a abrir Retro Online, o entra y sal de Ajustes si tienes FTP/MTP activos. Con la biblioteca vacía, pulsa `A` para volver a escanear. No hace falta reiniciar el núcleo ni convertir las ROMs.

## ¿Dónde van las carátulas?

En `sdmc:/switch/retro-online/covers/<sistema>/<nombre-base-de-la-rom>.png`. Por ejemplo, `roms/nes/Tetris (USA).nes` usa `covers/nes/Tetris (USA).png`. Las claves de carpeta son: `gb`, `gbc`, `nes`, `snes`, `gba`, `md`, `vb`, `n64`, `sms`, `gg`, `sat`, `gw`, `pmini` y `gc`. Tamaño recomendado: 360×360 PNG cuadrado.

El script `tools/scrape-covers.ps1` (o `tools/scrape_covers.py`) descarga carátulas de libretro-thumbnails y las optimiza. Requiere Python 3 y Pillow (`python -m pip install --user pillow`). Opciones útiles:

```powershell
# Completa las carátulas que falten para las ROMs de la SD
powershell -ExecutionPolicy Bypass -File tools\scrape-covers.ps1

# Vuelve a descargar todas
powershell -ExecutionPolicy Bypass -File tools\scrape-covers.ps1 -Force

# Usa capturas de juego en vez de portadas
powershell -ExecutionPolicy Bypass -File tools\scrape-covers.ps1 -Prefer snap
```

Si no hay carátula, la biblioteca dibuja una ilustración propia del sistema. Las carátulas de GameCube (`covers/gc/`) se pueden añadir a mano.

## ¿Dónde se guardan partidas, estados y ajustes?

Todo vive en `sdmc:/switch/retro-online/`:

| Ruta | Contenido |
| --- | --- |
| `config.ini` | Ajustes globales y perfiles por consola |
| `saves/<rom>.sav` | Guardado de batería |
| `saves/<rom>.rtc` | Reloj en tiempo real (GB/GBC, SNES…) |
| `states/<rom>.slot0..3` | Puntos de suspensión manuales (4) |
| `states/<rom>.auto` | Punto de suspensión automático |
| `states/<rom>.resume` | Estado de reanudación automática |
| `states/<rom>.thumb*` | Miniaturas de los estados |
| `covers/<sistema>/<rom>.png` | Carátulas |
| `favorites.txt` | Favoritos (un nombre base por línea) |
| `recent.txt` | Últimas partidas |
| `lang/*.json` | Traducciones adicionales o personalizadas |
| `retro-online.log` | Registro de diagnóstico (se rota a `.old`) |

Para hacer copia de seguridad, copia la carpeta `switch/retro-online/` completa (excepto el NRO si vas a reinstalarlo). Los guardados de GameCube/Dolphin NX están en `switch/dolphin/` y los gestiona Dolphin.

## GameCube: cómo configurar Dolphin NX

GameCube no se emula dentro de Retro Online: la biblioteca lo usa como lanzador de **Dolphin NX**.

1. Instala Dolphin NX en la SD:
   - Switch 2: `sdmc:/switch/dolphin/dolphin-nx2.nro` (release 1.2.5 o posterior).
   - Switch 1: `sdmc:/switch/dolphin/dolphin.nro`.
2. Copia tus discos en `sdmc:/roms/gc/` (`.iso`, `.gcm`, `.rvz`, `.wia`, `.ciso` o `.gcz`). Los `.gcq` de otras aplicaciones no son ISOs estándar y no se aceptan.
3. Abre **Retro Online desde hbmenu con memoria completa** (no en modo applet). En Switch 2 usa kaiHEN; en Switch 1, el modo aplicación completa de hbmenu.
4. En la biblioteca pulsa `Y` → **GameCube** → elige el juego → `A`. Retro Online guarda el histórico y arranca Dolphin NX directamente con ese disco.
5. Mandos, memory card, estados, resolución y ajustes de vídeo se configuran dentro de Dolphin NX. Al salir de Dolphin vuelves a hbmenu.

Si al pulsar `A` aparece *«Dolphin NX no está instalado»*, revisa la ruta del NRO. Si aparece *«Abre Retro Online desde hbmenu para poder lanzar Dolphin NX»*, la app no se inició con el entorno de encadenado de hbmenu; ciérrala y ábrela de nuevo desde hbmenu. Si Dolphin muestra un aviso de modo applet, arráncalo con memoria completa.

## Multijugador: Game Link, LDN y netplay

### Game Boy / Game Boy Color (Gambatte)

- **Por red (TCP)**: en Ajustes → Enlace elige **Servidor** en una consola (crea la conexión) o **Cliente** en la otra e introduce la IP de la primera. Ambas usan el mismo puerto (56400 por defecto). Abre el juego compatible con Game Link en las dos.
- **Local inalámbrico (LDN, sin router)**: elige **Local · crear sala** en una consola y **Local · buscar sala** en la otra. El estado de la sala aparece en Ajustes → Enlace.

### Game Boy Advance (mGBA)

En Ajustes → Enlace elige **Servidor** o **Cliente** y la IP/puerto del servidor. Los modos locales LDN son solo para Game Boy/Color.

### Netplay de 2 jugadores (NES, SNES, Mega Drive, Master System, Game Gear y Saturn)

1. Las dos consolas deben tener **la misma ROM** (mismo sistema, tamaño y hash) y estar en la misma red o con el puerto accesible.
2. En la consola anfitriona: Ajustes → Enlace → **Servidor** (jugador 1). Anota su IP local, que aparece en la misma pantalla.
3. En la otra: Ajustes → Enlace → **Cliente** (jugador 2) e introduce la IP del anfitrión. El puerto debe coincidir (56400 por defecto).
4. Abre el juego en ambas. El anfitrión espera y el invitado se conecta; cuando el handshake termina empieza la partida sincronizada.
5. El guardado del anfitrión es el que manda: si las baterías no coinciden, se envía al invitado al conectar.
6. `ZL+ZR` pausa a ambos jugadores. `B` cancela la espera antes de conectar. Al salir uno, el otro vuelve a la biblioteca con un aviso.

Consejos: usa una red local estable (router o hotspot); el retardo inicial es de 1 fotograma y sube solo si la red lo necesita. Para jugar en solitario, pon **Modo de conexión = Desactivado** antes de abrir un juego de estos sistemas, o la app se quedará esperando al otro jugador. El netplay no está disponible en GB/GBC/GBA/Virtual Boy/N64/Game & Watch/Pokémon Mini/GameCube.

## ¿Cómo se conectan dos mandos?

Empareja los dos mandos en el menú de mandos de la Switch antes de abrir Retro Online. El primero que detecta la app es el mando 1 (interfaz y jugador 1) y el segundo el mando 2 (jugador 2). El mando 2 se usa en NES, SNES, Mega Drive, Master System, Game Gear y N64; en Game Boy/Color el multijugador es por Game Link. En GameCube, configura los mandos en Dolphin NX.

## ¿Por qué no aparece un juego en la biblioteca?

- Comprueba que está en la carpeta correcta y con una extensión aceptada (tabla de arriba).
- Los `.iso`/`.gcm` de GameCube deben tener la firma de disco GameCube; un `.iso` de otro sistema en `roms/gc` se ignora.
- Los archivos de NES necesitan cabecera iNES/UNIF válida.
- Cierra y vuelve a abrir Retro Online tras copiar los archivos, o entra y sal de Ajustes si tienes MTP/FTP activos.
- Revisa Ajustes → Sistema → **Ver registro de diagnóstico** si algo falla al arrancar.

## ¿Cómo actualizo Retro Online?

Copia el NRO nuevo como `sdmc:/switch/retro-online/retro-online.nro.new` (por MTP, FTP o lector). Al abrir Retro Online ofrecerá instalarlo y reiniciar. También puedes sustituir directamente `retro-online.nro`; deja siempre un único NRO en esa carpeta.

## ¿Dónde se guarda el registro si un juego falla?

En `sdmc:/switch/retro-online/retro-online.log`. Puedes verlo desde Ajustes → Sistema → **Ver registro de diagnóstico**. Si la app se cerró de forma inesperada, al volver a abrir aparece un aviso amarillo en la biblioteca y el registro conserva los pasos de la sesión anterior. Copia el archivo antes de borrarlo si necesitas reportar el fallo.

## ¿Se pueden añadir idiomas?

Sí. Sin recompilar: crea `sdmc:/switch/retro-online/lang/fr.json` (por ejemplo) con la estructura `{ "fr": { "language.name.fr": "Français", "clave": "texto" } }`. Las claves que falten se muestran en español. Para integrarlo en el NRO, añade el bloque a `retro-online/romfs/lang/strings.json` y recompila.

Los valores admiten `%s` y `%d` como marcadores de formato.
