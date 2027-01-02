# ACH Sync — Guía de uso

**Idioma:** Español · [English](GUIDE.md)

**ACH Sync** es la aplicación de PC que acompaña a **Retro Online** para usar
RetroAchievements sin conexión en la consola. Prepara en el PC la caché de
logros de toda la biblioteca de ROMs, la copia a la Switch por USB (MTP) y
después sube los desbloqueos conseguidos sin conexión. **La consola nunca
necesita conectarse a internet**: solo el PC.

Versión actual: **1.0.0** · Interfaz en **español e inglés** (botones **ES /
EN** arriba a la derecha).

> Las capturas de esta guía usan una cuenta y unos datos de ejemplo
> (`DemoPlayer`, `D:\roms`). No contienen ROMs, tokens ni datos reales.

## Pantallazos

### Ventana principal (español)

![Ventana principal de ACH Sync en español: Switch conectada, ROMs en la Switch por MTP y registro de preparación](screenshots/01-principal-es.png)

### Ventana principal (English)

![ACH Sync main window in English: Switch connected over MTP, library prepare/sync log](screenshots/02-principal-en.png)

### Configurar la cuenta en la Switch

![Diálogo Configurar RetroAchievements en la Switch, con usuario y opción de contraseña o Connect API Token](screenshots/03-configurar-cuenta-es.png)

## Qué necesitas

- Un PC con **Windows 10/11** (modo MTP) o **Linux** (modo local con tarjeta SD
  montada; el MTP solo está disponible en Windows).
- Un cable USB de datos y la Switch con **Retro Online** abierto. Para el
  primer setup de cuenta también sirve la app MTP de hbmenu con Retro Online
  cerrada.
- Conexión a internet **solo en el PC** para consultar RetroAchievements.
- Una cuenta de RetroAchievements y su **Connect API Token** (lo obtiene la
  propia aplicación una sola vez con usuario y contraseña; la contraseña no se
  guarda).

No hace falta instalar nada en la consola, ni copiar ROMs al PC a mano, ni que
el Explorador de Windows vea la Switch como una unidad.

## Primeros pasos (Windows)

1. Descarga `ach-sync-v1.0.0-windows.zip`, descomprímelo en cualquier carpeta y
   ejecuta **ACH Sync.exe**.
2. Conecta la Switch por USB y abre **Retro Online** en la consola. ACH Sync la
   detecta automáticamente por MTP cada pocos segundos; la barra superior
   muestra el estado (`Switch conectada · Retro Online abierta`) y la cuenta de
   RetroAchievements detectada. Si acabas de conectar el cable, pulsa
   **Detectar Switch**.
3. Elige el idioma con los botones **ES / EN** de la esquina superior derecha.
   La aplicación arranca en el idioma del sistema y recuerda tu elección.
4. **Configurar la cuenta (solo la primera vez):** pulsa **Configurar cuenta
   Switch**, escribe tu usuario de RetroAchievements y tu contraseña (o pega un
   Connect API Token que ya tengas) y pulsa **Enviar a la Switch**.
   - La contraseña solo se usa para obtener el token y **no se guarda**.
   - Se copia `ra_account.txt` a la consola.
   - Si Retro Online está abierta, pulsa una vez en la consola **Ajustes →
     RetroAchievements → Importar desde ra_account.txt**.
   - Si Retro Online está cerrada (MTP de hbmenu), ACH Sync también actualiza
     `config.ini` y deja la cuenta activada.
5. **Origen de las ROMs:** en Windows viene seleccionado por defecto **ROMs en
   la Switch (MTP)**. ACH Sync lee las carpetas de ROMs compatibles de la
   tarjeta SD de la consola por MTP y las guarda en una copia temporal local
   para calcular sus hashes; en las siguientes veces solo descarga lo nuevo o
   cambiado. No hace falta usar el explorador de archivos con la Switch ni
   copiar las ROMs al PC.
   - Si prefieres usar una carpeta del PC, selecciona **Carpeta local de ROMs**
     y elige la carpeta con la misma estructura que Retro Online (`gb`, `gbc`,
     `nes`, `snes`, `gba`, `md`, `sms`, `gg`, `vb`, `n64`, `pokemini`...).
   - Se admiten Game Boy, Game Boy Color, NES/Famicom, SNES/Super Famicom, Game
     Boy Advance, Mega Drive/Genesis, Master System, Game Gear, Virtual Boy,
     Nintendo 64 y Pokémon Mini. Las carpetas de GameCube, Saturn y Game & Watch
     se ignoran.
6. Con **Caché en la Switch por MTP** seleccionada (por defecto), pulsa
   **Preparar logros de la biblioteca**. ACH Sync:
   1. revisa la caché de la Switch por MTP y descarga solo lo que falte o haya
      cambiado;
   2. lee las ROMs de la SD por MTP (solo lo nuevo o cambiado);
   3. calcula los hashes iguales que Retro Online/rcheevos;
   4. consulta RetroAchievements para cada juego reconocido y descarga su set y
      su sesión (`sets_<hash>.json`, `session_<hash>.json`);
   5. sube a la consola solo los archivos nuevos o cambiados.

   El registro inferior y la barra de estado muestran el progreso en tiempo
   real. La primera vez con toda la biblioteca puede tardar unos minutos; las
   siguientes veces es mucho más rápido. Los juegos que RetroAchievements no
   reconoce (ROM hacks, volcados modificados, etc.) se omiten y se recuerdan
   para no repetirlos.
7. Ya puedes jugar **sin conexión** en la Switch. Al terminar, expulsa la
   Switch de forma segura en Windows antes de desenchufar el cable.

## Uso diario

- **Sincronizar desbloqueos:** con Retro Online abierto y el cable conectado,
  pulsa este botón. ACH Sync revisa la caché por MTP, sube los pendientes de
  `pending.txt` y los desbloqueos locales, actualiza la sesión de los juegos
  afectados y copia la caché actualizada a la consola. Los juegos cacheados que
  no tienen desbloqueos pendientes **se saltan automáticamente** sin hacer
  llamadas a RetroAchievements; el registro indica cuántos se han omitido.
  Si algún juego ya estaba desbloqueado en la cuenta, no se vuelve a enviar.
- **Escanear ROMs:** solo lee y analiza las ROMs (y sus hashes) sin conectarse
  a RetroAchievements ni modificar la caché. Útil para comprobar que la consola
  ve tus ROMs.
- **Detener:** cancela la operación en curso. Si se interrumpe una descarga o
  preparación, al repetirla se reanuda lo que falte.

### Botones y opciones

| Elemento | Para qué sirve |
| --- | --- |
| **Detectar Switch** | Fuerza una detección MTP inmediata. |
| **ROMs en la Switch (MTP)** | Lee las ROMs de la SD de la consola (por defecto en Windows). |
| **Carpeta local de ROMs** | Usa una carpeta de ROMs del PC o de una SD montada. |
| **Caché en la Switch por MTP** | Trabaja directamente con `ra_cache` de la consola (Retro Online debe estar abierto para subir cambios). |
| **Carpeta ra_cache local / SD montada** | Usa una carpeta `ra_cache` local o de una tarjeta SD montada (Linux o modo sin MTP). |
| **Incluir Nintendo 64** | Incluye (marcado) o excluye la carpeta `n64` al leer y preparar la biblioteca. |
| **Reintentar ROMs no reconocidas** | Vuelve a consultar hashes que antes no reconoció RetroAchievements. |
| **Volver a descargar juegos ya cacheados** | Fuerza la descarga de sets/sesiones aunque ya existan en la caché. |
| **Preparar logros de la biblioteca** | Descarga sets/sesiones que falten y actualiza la caché. |
| **Sincronizar desbloqueos** | Sube desbloqueos offline y refresca solo los juegos afectados. |
| **Escanear ROMs** | Analiza ROMs y muestra hashes y recuento por sistema, sin red. |
| **Configurar cuenta Switch** | Copia `ra_account.txt` a la consola y, si está cerrada, actualiza `config.ini`. |
| **Cuenta RA...** | En modo local, obtiene/valida el Connect API Token y lo guarda junto a `ra_cache`. |

## Dónde se guardan los datos

- **En la Switch:** `sdmc:/switch/retro-online/ra_cache/` (caché de logros) y
  `ra_account.txt` / `config.ini` en `sdmc:/switch/retro-online/`. Los
  desbloqueos offline están en `unlocks_<hash>.txt` y `pending.txt`.
- **En el PC:** la copia temporal de trabajo está en
  `%TEMP%\ach-sync` (`ra_cache`, `switch_roms`, `ra_cache_manifest.json`). Se
  puede borrar si no hay ninguna operación en curso; la próxima vez se vuelve a
  descargar lo necesario.
- **Preferencias:** `%APPDATA%\ach-sync\config.json` en Windows
  (`~/.config/ach-sync/config.json` en Linux). Guarda carpetas, modo, opciones
  e idioma; **no guarda contraseñas ni tokens**.

## Modo local y Linux

En Linux (o en Windows sin MTP) elige **Carpeta ra_cache local / SD montada** y
**Carpeta local de ROMs**. Selecciona la carpeta `ra_cache` (por ejemplo, la de
una tarjeta SD montada) y pulsa **Cuenta RA...** la primera vez para obtener el
token. En Linux instala Tkinter (`sudo apt install python3-tk` en Debian/Ubuntu)
y ejecuta `./ach_sync.sh` o `python3 ach_sync.py gui`.

También hay interfaz de línea de comandos (acepta `--lang es|en`):

```text
python ach_sync.py gui
python ach_sync.py scan --roms "D:\roms"
python ach_sync.py seed-all --roms "D:\roms" --dir "D:\ra_cache" --delay 0.5
python ach_sync.py sync --dir "D:\ra_cache"
python ach_sync.py sync --all --dir "D:\ra_cache"
python ach_sync.py status --dir "D:\ra_cache"
python ach_sync.py reset --dir "D:\ra_cache" --game <hash>
python ach_sync.py login --dir "D:\ra_cache" --username TuUsuario
```

`sync` solo contacta con los juegos que tienen desbloqueos pendientes; usa
`sync --all` únicamente si quieres refrescar toda la caché.

## Problemas frecuentes

- **«Retro Online está cerrada en la consola»:** para subir la caché o
  sincronizar desbloqueos, abre Retro Online en la Switch y espera a que cargue
  la biblioteca. Para el setup de cuenta también vale la app MTP de hbmenu.
- **«No se detecta la Switch por MTP»:** comprueba que el cable es de datos,
  que la consola está desbloqueada, que Retro Online (o la app MTP) está
  abierta y que Windows ha terminado de instalar el dispositivo. Prueba otro
  puerto USB y pulsa **Detectar Switch**.
- **No puedo elegir la carpeta de la Switch en el explorador de Windows:** es
  normal, MTP no aparece como una unidad. No hace falta: deja **ROMs en la
  Switch (MTP)** y ACH Sync lee la SD por su cuenta.
- **«RetroAchievements ocupado (HTTP 429)» o «Login fallido: HTTP 429»:** es el
  límite temporal de peticiones de RetroAchievements, no un fallo de tu cuenta
  ni del token. La aplicación reintenta unas veces; si continúa, espera unos
  minutos y vuelve a intentarlo sin insistir.
- **«RetroAchievements rechazó las credenciales»:** comprueba usuario y Connect
  API Token. El Connect API Token no es la Web API Key de la web; vuelve a
  pulsar **Configurar cuenta Switch** o usa el comando `login` para obtener uno
  nuevo.
- **Faltan juegos o salen como no reconocidos:** puede que RetroAchievements no
  tenga ese hash (ROM hack, traducción parcheada, volcado modificado) o que el
  sistema no esté soportado (GameCube, Saturn y Game & Watch quedan fuera).
  Marca **Reintentar ROMs no reconocidas** si quieres volver a probarlos.
- **La primera preparación tarda:** está copiando las ROMs desde la SD por MTP
  y calculando hashes; mira el registro y la barra de estado. Las siguientes
  veces solo se procesa lo nuevo o cambiado.
- **Sincronizar desbloqueos parece no hacer nada:** si no hay juegos con
  desbloqueos pendientes, termina enseguida e indica `omitidos sin desbloqueos
  pendientes`. Es lo esperado.

## Créditos y notas

ACH Sync usa la API Connect de RetroAchievements y las reglas de hashing de
rcheevos (las mismas que Retro Online). No incluye ROMs, BIOS ni datos de
juegos. Consulta `README.md` y `CHANGELOG.md` para detalles técnicos y el
historial de cambios.
