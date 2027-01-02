"""Small Spanish/English localisation helper for ACH Sync."""
from __future__ import annotations

import os
import re
import sys

_LANG = "es"

_STRINGS = {
    "es": {
        "app.tagline": "Logros offline para tu biblioteca",
        "conn.searching": "○ Buscando Switch por MTP...",
        "conn.none": "○ Switch no detectada por MTP",
        "conn.open": "● Switch conectada · Retro Online abierta",
        "conn.closed": "● Switch conectada · Retro Online cerrada (MTP de hbmenu)",
        "conn.other": "● Switch conectada por MTP",
        "conn.ra": " · RA: {}",
        "conn.ready": " · cuenta RA preparada",
        "conn.unconfigured": " · RA sin configurar",
        "btn.detect": "Detectar Switch",
        "label.roms": "Carpeta de ROMs",
        "btn.browse": "Examinar...",
        "radio.roms_switch": "ROMs en la Switch (MTP)",
        "radio.roms_local": "Carpeta local de ROMs:",
        "radio.mtp": "Caché en la Switch por MTP (Windows; Retro Online abierta)",
        "radio.local": "Carpeta ra_cache local / SD montada:",
        "label.options": "Opciones",
        "chk.n64": "Incluir Nintendo 64",
        "chk.retry": "Reintentar ROMs no reconocidas",
        "chk.refresh": "Volver a descargar juegos ya cacheados",
        "btn.seed": "Preparar logros de la biblioteca",
        "btn.sync": "Sincronizar desbloqueos",
        "btn.scan": "Escanear ROMs",
        "btn.cancel": "Detener",
        "btn.account_local": "Cuenta RA...",
        "btn.account_mtp": "Configurar cuenta Switch",
        "hint.roms_switch": "Las ROMs se leen de la SD de la Switch por MTP y se guardan en una copia local para calcular sus hashes (solo lo nuevo o cambiado).",
        "hint.roms_local": "Se usarán las ROMs de la carpeta local.",
        "hint.mtp_active": "Se usará la caché de la Switch por MTP (descargar → preparar → subir solo lo nuevo o cambiado).",
        "hint.mtp_closed": "Switch detectada, pero Retro Online está cerrada: ábrela en la consola para subir la caché.",
        "hint.mtp_disconnected": "Conecta la Switch por USB y abre Retro Online para usar MTP.",
        "hint.mtp_windows": "MTP solo está disponible en Windows con PowerShell.",
        "hint.local": "Usa una carpeta ra_cache local o una tarjeta SD montada.",
        "status.ready": "Listo.",
        "status.working": "Iniciando...",
        "status.pulling_cache": "Revisando la caché de la Switch por MTP...",
        "status.error": "Terminado con errores.",
        "status.cancelling": "Cancelando...",
        "status.cancelling_close": "Cancelando antes de cerrar...",
        "log.roms_detected": "Carpeta de ROMs detectada automáticamente: {}",
        "log.pulling_cache": "Revisando la caché de la Switch por MTP (solo se descarga lo nuevo o cambiado)...",
        "log.pulling_roms": "Leyendo ROMs de la Switch por MTP (solo lo nuevo o cambiado)...",
        "log.roms_ready": "ROMs de la Switch listas en {}",
        "app.title": "{} {} - Sincronizador de biblioteca RetroAchievements",
        "app.subtitle": "Sincronizador de biblioteca RetroAchievements  ·  v{}",
        "log.scan_total": "Total: {} ROMs compatibles, {} hashes únicos.",
        "log.uploading_new": "Subiendo la caché nueva a la Switch por MTP...",
        "log.stopped_user": "Proceso detenido por el usuario.",
        "msg.choose_roms": "Elige una carpeta de ROMs válida o selecciona ROMs en la Switch (MTP).",
        "msg.choose_roms_local": "Elige una carpeta de ROMs válida.",
        "msg.choose_cache": "Elige la carpeta ra_cache o selecciona MTP.",
        "msg.choose_cache_first": "Elige primero la carpeta ra_cache.",
        "msg.no_switch_setup": "No se detecta la Switch por MTP. Conecta el cable USB y abre la app MTP o Retro Online.",
        "error.no_mtp_ps1": "No se encontró mtp_sync.ps1 junto a la aplicación.",
        "error.mtp_fail": "MTP {} falló: {}",
        "error.no_switch": "No se detecta la Switch por MTP. Conecta el cable USB y abre Retro Online.",
        "error.no_switch_roms": "No se detecta la Switch por MTP. Conecta el cable USB y abre Retro Online o la app MTP para leer las ROMs de la SD.",
        "error.pull_roms": "No se pudieron descargar las ROMs de la Switch por MTP.",
        "error.ra_closed": "Retro Online está cerrada en la consola. Ábrela y espera a la biblioteca para poder subir la caché por MTP.",
        "error.choose_cache": "Elige la carpeta ra_cache o selecciona MTP.",
        "error.tk_missing": "No se pudo cargar Tkinter: {}",
        "log.tk_linux": "En Linux instala python3-tk; mientras tanto usa los comandos scan/seed-all.",
        "dialog.setup.title": "Configurar RetroAchievements en la Switch",
        "dialog.setup.heading": "Preparar la cuenta en la consola",
        "dialog.setup.sub": "Se copia ra_account.txt a la Switch; la contraseña no se guarda.",
        "dialog.setup.pass": "Contraseña (obtener Connect token)",
        "dialog.setup.token": "Connect API Token existente",
        "dialog.setup.secret": "Contraseña o token:",
        "dialog.setup.err_empty": "Escribe usuario y contraseña/token.",
        "dialog.setup.cancel": "Cancelar",
        "dialog.setup.send": "Enviar a la Switch",
        "dialog.local.title": "Cuenta RetroAchievements",
        "dialog.local.heading": "Conecta tu cuenta una vez",
        "dialog.local.sub": "Se guarda solo el token de conexión, nunca la contraseña.",
        "dialog.user": "Usuario:",
        "dialog.pass": "Contraseña:",
        "dialog.err_empty": "Escribe usuario y contraseña.",
        "dialog.cancel": "Cancelar",
        "dialog.connect": "Conectar",
        "log.token_obtained": "Token de conexión obtenido para {}.",
        "log.token_validated": "Token validado para {}.",
        "log.config_updated": "config.ini actualizado: RetroAchievements activado con tu cuenta.",
        "log.account_copied": "ra_account.txt copiado. En Retro Online pulsa Ajustes > RetroAchievements > Importar desde ra_account.txt.",
        "log.setup_done": "Configuración de RetroAchievements en la Switch completada.",
        "log.token_saved": "Token de conexión guardado para {} en {}",
        "cli.desc": "{} {}: sincronizador RetroAchievements para Retro Online",
        "cli.lang": "Idioma de la interfaz (es/en)",
        "cli.gui": "Abrir la interfaz gráfica",
        "cli.scan": "Listar ROMs compatibles y sus hashes (sin red)",
        "cli.seed_all": "Descargar caché de todos los juegos reconocidos",
        "cli.status": "Mostrar estado de la caché",
        "cli.sync": "Subir logros locales y refrescar solo los juegos con desbloqueos",
        "cli.sync_all": "Revisar todos los juegos de la caché aunque no tengan desbloqueos",
        "cli.upload": "Subir pendientes y logros locales",
        "cli.seed": "Descargar la caché de uno o varios hashes",
        "cli.reset": "Reiniciar la caché local de un juego",
        "cli.login": "Obtener el Connect API token con usuario y contraseña",
        "cli.roms_help": "Carpeta de ROMs",
        "cli.cache_help": "Carpeta ra_cache (por defecto RA_CACHE_DIR o ./ra_cache)",
        "cli.account_help": "Archivo ra_account.txt opcional",
    },
    "en": {
        "app.tagline": "Offline achievements for your library",
        "conn.searching": "○ Searching for Switch over MTP...",
        "conn.none": "○ Switch not detected over MTP",
        "conn.open": "● Switch connected · Retro Online open",
        "conn.closed": "● Switch connected · Retro Online closed (hbmenu MTP)",
        "conn.other": "● Switch connected over MTP",
        "conn.ra": " · RA: {}",
        "conn.ready": " · RA account ready",
        "conn.unconfigured": " · RA not configured",
        "btn.detect": "Detect Switch",
        "label.roms": "ROM folder",
        "btn.browse": "Browse...",
        "radio.roms_switch": "ROMs on the Switch (MTP)",
        "radio.roms_local": "Local ROM folder:",
        "radio.mtp": "Switch cache over MTP (Windows; Retro Online open)",
        "radio.local": "Local ra_cache folder / mounted SD:",
        "label.options": "Options",
        "chk.n64": "Include Nintendo 64",
        "chk.retry": "Retry unrecognized ROMs",
        "chk.refresh": "Re-download already cached games",
        "btn.seed": "Prepare library achievements",
        "btn.sync": "Sync unlocks",
        "btn.scan": "Scan ROMs",
        "btn.cancel": "Stop",
        "btn.account_local": "RA account...",
        "btn.account_mtp": "Set up Switch account",
        "hint.roms_switch": "ROMs are read from the Switch SD card over MTP and kept in a local copy to compute their hashes (only new or changed files).",
        "hint.roms_local": "ROMs from the local folder will be used.",
        "hint.mtp_active": "The Switch cache will be used over MTP (pull → prepare → upload only new/changed files).",
        "hint.mtp_closed": "Switch detected, but Retro Online is closed: open it on the console to upload the cache.",
        "hint.mtp_disconnected": "Connect the Switch by USB and open Retro Online to use MTP.",
        "hint.mtp_windows": "MTP is only available on Windows with PowerShell.",
        "hint.local": "Use a local ra_cache folder or a mounted SD card.",
        "status.ready": "Ready.",
        "status.working": "Starting...",
        "status.pulling_cache": "Checking the Switch cache over MTP...",
        "status.error": "Finished with errors.",
        "status.cancelling": "Cancelling...",
        "status.cancelling_close": "Cancelling before closing...",
        "log.roms_detected": "ROM folder detected automatically: {}",
        "log.pulling_cache": "Checking the Switch cache over MTP (only new or changed files are downloaded)...",
        "log.pulling_roms": "Reading ROMs from the Switch over MTP (only new or changed files)...",
        "log.roms_ready": "Switch ROMs ready in {}",
        "app.title": "{} {} - RetroAchievements Library Sync",
        "app.subtitle": "RetroAchievements Library Sync  ·  v{}",
        "log.scan_total": "Total: {} compatible ROMs, {} unique hashes.",
        "log.uploading_new": "Uploading the new cache to the Switch over MTP...",
        "log.stopped_user": "Process stopped by the user.",
        "msg.choose_roms": "Choose a valid ROM folder or select ROMs on the Switch (MTP).",
        "msg.choose_roms_local": "Choose a valid ROM folder.",
        "msg.choose_cache": "Choose the ra_cache folder or select MTP.",
        "msg.choose_cache_first": "Choose the ra_cache folder first.",
        "msg.no_switch_setup": "Switch not detected over MTP. Connect the USB cable and open the MTP app or Retro Online.",
        "error.no_mtp_ps1": "mtp_sync.ps1 was not found next to the application.",
        "error.mtp_fail": "MTP {} failed: {}",
        "error.no_switch": "Switch not detected over MTP. Connect the USB cable and open Retro Online.",
        "error.no_switch_roms": "Switch not detected over MTP. Connect the USB cable and open Retro Online or the MTP app to read ROMs from the SD card.",
        "error.pull_roms": "Could not download the ROMs from the Switch over MTP.",
        "error.ra_closed": "Retro Online is closed on the console. Open it and wait for the library to upload the cache over MTP.",
        "error.choose_cache": "Choose the ra_cache folder or select MTP.",
        "error.tk_missing": "Could not load Tkinter: {}",
        "log.tk_linux": "On Linux install python3-tk; meanwhile use the scan/seed-all commands.",
        "dialog.setup.title": "Set up RetroAchievements on the Switch",
        "dialog.setup.heading": "Prepare the account on the console",
        "dialog.setup.sub": "ra_account.txt will be copied to the Switch; the password is not saved.",
        "dialog.setup.pass": "Password (obtain Connect token)",
        "dialog.setup.token": "Existing Connect API Token",
        "dialog.setup.secret": "Password or token:",
        "dialog.setup.err_empty": "Enter username and password/token.",
        "dialog.setup.cancel": "Cancel",
        "dialog.setup.send": "Send to the Switch",
        "dialog.local.title": "RetroAchievements account",
        "dialog.local.heading": "Connect your account once",
        "dialog.local.sub": "Only the connection token is saved, never the password.",
        "dialog.user": "Username:",
        "dialog.pass": "Password:",
        "dialog.err_empty": "Enter username and password.",
        "dialog.cancel": "Cancel",
        "dialog.connect": "Connect",
        "log.token_obtained": "Connect token obtained for {}.",
        "log.token_validated": "Token validated for {}.",
        "log.config_updated": "config.ini updated: RetroAchievements enabled for your account.",
        "log.account_copied": "ra_account.txt copied. In Retro Online go to Settings > RetroAchievements > Import from ra_account.txt.",
        "log.setup_done": "RetroAchievements setup on the Switch completed.",
        "log.token_saved": "Connect token saved for {} in {}",
        "cli.desc": "{} {}: RetroAchievements synchronizer for Retro Online",
        "cli.lang": "Interface language (es/en)",
        "cli.gui": "Open the graphical interface",
        "cli.scan": "List supported ROMs and their hashes (offline)",
        "cli.seed_all": "Download cache for every recognized game",
        "cli.status": "Show cache status",
        "cli.sync": "Upload local achievements and refresh only games with unlocks",
        "cli.sync_all": "Check every cached game even if it has no unlocks",
        "cli.upload": "Upload pending items and local achievements",
        "cli.seed": "Download cache for one or more hashes",
        "cli.reset": "Reset local cache for a game",
        "cli.login": "Obtain the Connect API token with username and password",
        "cli.roms_help": "ROM folder",
        "cli.cache_help": "ra_cache folder (defaults to RA_CACHE_DIR or ./ra_cache)",
        "cli.account_help": "Optional ra_account.txt file",
    },
}

# Spanish log/CLI fragments produced by the worker modules. They are translated
# when the interface is in English; patterns are applied in order.
_LOG_PATTERNS = [
    (r"Carpeta de ROMs detectada autom[aá]ticamente:", "ROM folder detected automatically:"),
    (r"Analizando ROMs en (.*) \.\.\.", r"Scanning ROMs in \1 ..."),
    (r"^ROMs compatibles: ", "Compatible ROMs: "),
    (r"Total: (\d+) ROMs, (\d+) hashes unicos", r"Total: \1 ROMs, \2 unique hashes"),
    (r"Conectado como (.*)", r"Logged in as \1"),
    (r"^NUEVO: ", "NEW: "),
    (r" logros=", " achievements="),
    (r"^Resumen: ", "Summary: "),
    (r"cacheados antes=", "already cached="),
    (r"no reconocidos nuevos=", "new unmatched="),
    (r"no reconocidos omitidos=", "skipped unmatched="),
    (r"errores=", "errors="),
    (r"; nuevos=", "; new="),
    (r"ERROR de red con (.*): (.*)", r"Network error with \1: \2"),
    (r"ERROR de red en startsession de (.*): (.*)", r"Network error in startsession for \1: \2"),
    (r"ERROR en startsession de (.*): (.*)", r"startsession error for \1: \2"),
    (r"ERROR HTTP (\d+) con (.*)", r"HTTP \1 error for \2"),
    (r"RetroAchievements rechazo las credenciales durante la descarga", "RetroAchievements rejected the credentials during download"),
    (r"No existe la carpeta de ROMs: ", "ROM folder does not exist: "),
    (r"  red: (.*); reintentando\.\.\.", r"  network: \1; retrying..."),
    (r"  servidor ocupado \(HTTP (\d+)\); esperando (\d+) s\.\.\.", r"  server busy (HTTP \1); waiting \2 s..."),
    (r"RetroAchievements ocupado \(HTTP (\d+)\); reintentando en (\d+) s\.\.\.",
     r"RetroAchievements busy (HTTP \1); retrying in \2 s..."),
    (r"RetroAchievements rechazo las credenciales \((.*)\)\. Comprueba usuario y Connect API token en ra_account\.txt; puedes obtenerlo con Configurar cuenta o el comando login\.",
     r"RetroAchievements rejected the credentials (\1). Check the username and Connect API token in ra_account.txt; you can obtain it with Set up account or the login command."),
    (r"^Analizando (.*)", r"Scanning \1"),
    (r"^An[aá]lisis completado$", "Scan complete"),
    (r"^Consultando (.*)", r"Checking \1"),
    (r"^Descargado: (.*)", r"Downloaded: \1"),
    (r"^No reconocido: (.*)", r"Unrecognized: \1"),
    (r"^Proceso terminado$", "Done"),
    (r"Sesion iniciada como (.*) \(fuente: (.*), puntos=(.*) softcore=(.*)\)",
     r"Logged in as \1 (source: \2, score=\3 softcore=\4)"),
    (r"Pendientes subidos: (\d+)", r"Pending uploads: \1"),
    (r"  pendiente subido: logro (.*) \(hash (.*)\)", r"  pending uploaded: achievement \1 (hash \2)"),
    (r"  logro local subido: (.*) \(hash (.*), hardcore=(.*)\)",
     r"  local achievement uploaded: \1 (hash \2, hardcore=\3)"),
    (r"  ERROR al subir logro local (.*): (.*)", r"  ERROR uploading local achievement \1: \2"),
    (r"  quedan (\d+) pendientes sin subir: (.*)", r"  \1 pending uploads remaining: \2"),
    (r"Sincronizando (.*)\.\.\.", r"Syncing \1..."),
    (r"\[([0-9a-f]{32})\] logros=(\d+) desbloqueados=(\d+) hardcore=(\d+)",
     r"[\1] achievements=\2 unlocked=\3 hardcore=\4"),
    (r"Logros locales subidos: (\d+)", r"Local achievements uploaded: \1"),
    (r"No hay juegos en cache ni desbloqueos locales que sincronizar\.", "No cached games or local unlocks to sync."),
    (r"^Juegos en cache: (\d+); omitidos sin desbloqueos pendientes: (\d+)$",
     r"Cached games: \1; skipped without pending unlocks: \2"),
    (r"^Juegos con desbloqueos a sincronizar: (\d+); omitidos sin desbloqueos pendientes: (\d+)$",
     r"Games with unlocks to sync: \1; skipped without pending unlocks: \2"),
    (r"No hay desbloqueos locales ni pendientes que sincronizar\.",
     "No local unlocks or pending awards to sync."),
    (r"  aviso: ", "  warning: "),
    (r"No se pudo leer el registro (.*): (.*)", r"Could not read log \1: \2"),
    (r"No hay hashes de juegos en (.*)", r"No game hashes found in \1"),
    (r"Hash no valido: (.*)", r"Invalid hash: \1"),
    (r"Indica --game HASH o --log RUTA", "Specify --game HASH or --log PATH"),
    (r"No hay hash en el registro; indica --game HASH", "No hash in the log; specify --game HASH"),
    (r"No hay cache para el juego (.*)", r"No cache for game \1"),
    (r"Cache local reiniciada para (.*): sin desbloqueos locales, sesion vacia escrita, (\d+) pendientes descartados\.",
     r"Local cache reset for \1: no local unlocks, empty session written, \2 pending items discarded."),
    (r"La cuenta de RetroAchievements no se ha tocado; para rejugarlos en la cuenta, resetea el juego en la web de RA\.",
     "The RetroAchievements account was not changed; to replay them on your account reset the game on the RA website."),
    (r"En la consola, vuelve a cargar el juego \(o reinicia Retro Online\) para aplicar la cache\.",
     "On the console reload the game (or restart Retro Online) to apply the cache."),
    (r"Carpeta de cache: (.*)", r"Cache folder: \1"),
    (r"  \(la carpeta no existe todavia\)", "  (folder does not exist yet)"),
    (r"  cache vacia", "  cache empty"),
    (r"  login\.json presente", "  login.json present"),
    (r"Pendientes de subida: (\d+)", r"Pending uploads: \1"),
    (r"Token de conexion obtenido para (.*) \((\d+) caracteres\) y guardado en (.*)",
     r"Connect token obtained for \1 (\2 characters) and saved to \3"),
    (r"No hace falta pegar el token aqui; el programa lo lee de ese archivo\.",
     "No need to paste the token here; the program reads it from that file."),
    (r"Falta el usuario de RetroAchievements\.", "RetroAchievements username is missing."),
    (r"Contrasena vacia; no se ha hecho nada\.", "Empty password; nothing was done."),
    (r"RetroAchievements rechazo usuario/contrasena: (.*)", r"RetroAchievements rejected username/password: \1"),
    (r"La respuesta de login no trae token de conexion\.", "The login response does not contain a connection token."),
    (r"No se pudo conectar con RetroAchievements: (.*)", r"Could not connect to RetroAchievements: \1"),
    (r"Login fallido: (.*)", r"Login failed: \1"),
    (r"RetroAchievements no reconocio el hash (.*)", r"RetroAchievements did not recognize hash \1"),
    (r"achievementsets fallo para (.*): (.*)", r"achievementsets failed for \1: \2"),
    (r"startsession fallo para (.*): (.*)", r"startsession failed for \1: \2"),
    (r"RetroAchievements rechazo las credenciales al subir un logro \((.*)\)\.",
     r"RetroAchievements rejected the credentials while uploading an achievement (\1)."),
    (r"Token de conexion obtenido para (.*)\.", r"Connect token obtained for \1."),
    (r"Token validado para (.*)\.", r"Token validated for \1."),
    (r"Token de conexion guardado para (.*) en (.*)", r"Connect token saved for \1 in \2"),
    (r"Subiendo la cache nueva a la Switch por MTP\.\.\.", "Uploading the new cache to the Switch over MTP..."),
    (r"Proceso detenido por el usuario\.", "Process stopped by the user."),
    (r"config\.ini actualizado: RetroAchievements activado con tu cuenta\.",
     "config.ini updated: RetroAchievements enabled for your account."),
    (r"ra_account\.txt copiado\. En Retro Online pulsa Ajustes > RetroAchievements > Importar desde ra_account\.txt\.",
     "ra_account.txt copied. In Retro Online open Settings > RetroAchievements > Import from ra_account.txt."),
    (r"Setup de RetroAchievements en la Switch completado\.",
     "RetroAchievements setup on the Switch completed."),
    (r"^MTP: ra_cache: (\d+) archivos descargados a (.*)", r"MTP: ra_cache: \1 files downloaded to \2"),
    (r"^MTP: ra_cache: (\d+) archivos en la consola$", r"MTP: ra_cache: \1 files on the console"),
    (r"^MTP: ra_cache: (\d+)/(\d+) \((\d+) descargados, (\d+) sin cambios, (\d+) errores\)$",
     r"MTP: ra_cache: \1/\2 (\3 downloaded, \4 unchanged, \5 errors)"),
    (r"^MTP: ra_cache: (\d+) archivos revisados \((\d+) descargados, (\d+) sin cambios, (\d+) errores\)$",
     r"MTP: ra_cache: \1 files checked (\2 downloaded, \3 unchanged, \4 errors)"),
    (r"^MTP: ra_cache: (\d+) archivos subidos \((\d+) sin cambios\)", r"MTP: ra_cache: \1 files uploaded (\2 unchanged)"),
    (r"^MTP: ra_cache: (\d+) archivos subidos a la consola", r"MTP: ra_cache: \1 files uploaded to the console"),
    (r"^MTP: descargado (.*)", r"MTP: downloaded \1"),
    (r"^MTP: ra_cache no existe todavia en la consola; se creara una cache local vacia\.",
     "MTP: ra_cache does not exist on the console yet; an empty local cache will be created."),
    (r"Retro Online esta abierta: pulsa Ajustes > RetroAchievements > Importar desde ra_account\.txt \(o cierra la app y repite el setup para actualizar config\.ini automaticamente\)\.",
     "Retro Online is open: press Settings > RetroAchievements > Import from ra_account.txt (or close the app and repeat the setup to update config.ini automatically)."),
    (r"No existe config\.ini en la consola; solo se copio ra_account\.txt",
     "config.ini does not exist on the console; only ra_account.txt was copied."),
    (r"^(MTP: )?roms: carpeta (.*)$", r"\1roms: folder \2"),
    (r"^(MTP: )?roms: (\d+) descargados, (\d+) sin cambios, (\d+) errores$",
     r"\1roms: \2 downloaded, \3 unchanged, \4 errors"),
    (r"^(MTP: )?roms: (\d+) descargados, (\d+) sin cambios\.\.\.$",
     r"\1roms: \2 downloaded, \3 unchanged..."),
    (r"^(MTP: )?roms: (.*)$", r"\1roms: \2"),
    (r"No se detecta la Switch por MTP\. Conecta el cable USB y abre Retro Online o la app MTP\.",
     "Switch not detected over MTP. Connect the USB cable and open Retro Online or the MTP app."),
    (r"No existe la carpeta roms en la SD de la consola\.",
     "The roms folder does not exist on the console SD card."),
    (r"No se pudo descargar (.*)", r"Could not download \1"),
    (r"^Hashes unicos: (\d+)", r"Unique hashes: \1"),
    (r"^ROMs compatibles: (\d+)", r"Compatible ROMs: \1"),
    (r"Simulacion \(--dry-run\): no se ha llamado a RetroAchievements\.",
     "Dry run (--dry-run): RetroAchievements was not called."),
    (r"Sistema no valido: (.*)", r"Invalid system: \1"),
    (r"Falta el usuario de RetroAchievements\.", "RetroAchievements username is missing."),
    (r"^No hay nada que hacer\.$", "Nothing to do."),
]


def normalize_lang(code) -> str:
    code = str(code or "").strip().lower()
    if code.startswith("en"):
        return "en"
    if code.startswith("es"):
        return "es"
    return ""


def detect_language() -> str:
    env = normalize_lang(os.environ.get("ACH_SYNC_LANG"))
    if env:
        return env
    try:
        if os.name == "nt":
            import ctypes

            lang_id = ctypes.windll.kernel32.GetUserDefaultUILanguage() & 0x3FF
            return "es" if lang_id == 0x0A else "en"
    except Exception:
        pass
    for key in ("LANG", "LC_ALL", "LC_MESSAGES"):
        if normalize_lang(os.environ.get(key)):
            return normalize_lang(os.environ.get(key))
    try:
        import locale

        loc = locale.getlocale()[0] or ""
        if normalize_lang(loc):
            return normalize_lang(loc)
    except Exception:
        pass
    return "es"


def set_language(code: str) -> str:
    global _LANG
    code = normalize_lang(code) or "es"
    _LANG = code
    return code


def get_language() -> str:
    return _LANG


def tr(key: str, *args) -> str:
    text = _STRINGS.get(_LANG, _STRINGS["es"]).get(key)
    if text is None:
        text = _STRINGS["es"].get(key, key)
    if args:
        try:
            return text.format(*args)
        except Exception:
            return text
    return text


def localize(text: str) -> str:
    if _LANG != "en" or not text:
        return text
    out = str(text)
    # preserve indentation when matching anchored patterns
    lines = out.splitlines() or [out]
    translated = []
    for line in lines:
        cur = line
        for pat, repl in _LOG_PATTERNS:
            new = re.sub(pat, repl, cur)
            if new != cur:
                cur = new
        translated.append(cur)
    result = "\n".join(translated)
    if out.endswith("\n") and not result.endswith("\n"):
        result += "\n"
    return result


class LocalizingStream:
    """Wraps a text stream and translates complete Spanish lines to English."""

    def __init__(self, inner):
        self.inner = inner
        self.buf = ""

    def write(self, s):
        self.buf += s
        while "\n" in self.buf:
            line, self.buf = self.buf.split("\n", 1)
            self.inner.write(localize(line) + "\n")
        return len(s)

    def flush(self):
        if self.buf:
            self.inner.write(localize(self.buf))
            self.buf = ""
        try:
            self.inner.flush()
        except Exception:
            pass

    def __getattr__(self, name):
        return getattr(self.inner, name)
