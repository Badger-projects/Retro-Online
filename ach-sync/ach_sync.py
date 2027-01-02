#!/usr/bin/env python3
"""ACH Sync - RetroAchievements library synchronizer for Retro Online.

Scans a local ROM library, computes the same hashes rcheevos uses in Retro
Online, resolves games through the RetroAchievements Connect API and builds
the offline cache (login.json, sets_<hash>.json, session_<hash>.json) used by
Retro Online. On Windows it can also pull/push the cache over MTP while Retro
Online is open on the console.

GUI:  ach_sync.py gui
CLI:  ach_sync.py scan|seed-all|sync|status|seed|reset|login|upload ...
"""
from __future__ import annotations

import argparse
import contextlib
import hashlib
import json
import os
import queue
import re
import subprocess
import sys
import tempfile
import threading
import time
from dataclasses import dataclass, field
from pathlib import Path

HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))

import ach_core  # noqa: E402
import ach_i18n  # noqa: E402
from ach_i18n import (  # noqa: E402
    LocalizingStream,
    detect_language,
    get_language,
    localize,
    normalize_lang,
    set_language,
    tr,
)
from ach_core import (  # noqa: E402
    RCHEEVOS_VERSION,
    RetroAchievementsAPI,
    SyncError,
    _as_int,
    sets_info,
)

APP_NAME = "ACH Sync"
APP_VERSION = "1.0.0"
MAX_BUFFER = 64 * 1024 * 1024  # rcheevos MAX_BUFFER_SIZE

# key -> (RetroAchievements console id, display name)
SYSTEMS = {
    "gb": (4, "Game Boy"),
    "gba": (5, "Game Boy Advance"),
    "gbc": (6, "Game Boy Color"),
    "md": (1, "Mega Drive / Genesis"),
    "nes": (7, "NES / Famicom"),
    "snes": (3, "SNES / Super Famicom"),
    "sms": (11, "Master System"),
    "gg": (15, "Game Gear"),
    "pmini": (24, "Pokémon Mini"),
    "vb": (28, "Virtual Boy"),
    "n64": (2, "Nintendo 64"),
}


@dataclass
class RomEntry:
    path: Path
    system: str
    console_id: int
    system_label: str
    hash: str
    title: str
    size: int


@dataclass
class SeedSummary:
    files: int = 0
    unique: int = 0
    cached: int = 0
    matched_new: int = 0
    unmatched_new: int = 0
    skipped_unmatched: int = 0
    errors: int = 0
    cancelled: bool = False
    written: list = field(default_factory=list)


# ---------------------------------------------------------------------------
# Paths, resources, persisted GUI options


def resource_path(rel: str) -> Path:
    """Finds bundled files both from source and from a PyInstaller executable."""
    candidates = []
    if getattr(sys, "frozen", False):
        candidates.append(Path(sys.executable).resolve().parent / rel)
        meipass = getattr(sys, "_MEIPASS", None)
        if meipass:
            candidates.append(Path(meipass) / rel)
    candidates.append(HERE / rel)
    for c in candidates:
        if c.exists():
            return c
    return candidates[0]


def gui_config_path() -> Path:
    if os.name == "nt":
        base = Path(os.environ.get("APPDATA") or (Path.home() / "AppData" / "Roaming"))
    else:
        base = Path(os.environ.get("XDG_CONFIG_HOME") or (Path.home() / ".config"))
    return base / "ach-sync" / "config.json"


def load_gui_config() -> dict:
    try:
        data = json.loads(gui_config_path().read_text(encoding="utf-8"))
        return data if isinstance(data, dict) else {}
    except (OSError, json.JSONDecodeError):
        return {}


def save_gui_config(data: dict):
    try:
        p = gui_config_path()
        p.parent.mkdir(parents=True, exist_ok=True)
        tmp = p.with_name(p.name + ".tmp")
        tmp.write_text(json.dumps(data, ensure_ascii=False, indent=1), encoding="utf-8")
        os.replace(tmp, p)
    except OSError:
        pass


# ---------------------------------------------------------------------------
# Scanning and hashing (mirrors App::rescanLibrary + rc_hash buffer hashing)


def _swap16(data: bytes) -> bytes:
    b = bytearray(data)
    b[0::2], b[1::2] = b[1::2], b[0::2]
    return bytes(b)


def _swap32(data: bytes) -> bytes:
    b = bytearray(data)
    b[0::4], b[1::4], b[2::4], b[3::4] = b[3::4], b[2::4], b[1::4], b[0::4]
    return bytes(b)


def compute_ra_hash(path: Path, system: str, size: int) -> str:
    """Reproduces rc_hash_generate_from_buffer for the supported systems."""
    if system == "n64":
        with open(path, "rb") as f:
            data = f.read(MAX_BUFFER)
        if not data:
            raise OSError("ROM vacia")
        first = data[0]
        if first == 0x37:  # v64 byteswapped
            data = _swap16(data)
        elif first == 0x40:  # n64 little endian
            data = _swap32(data)
        elif first not in (0x80, 0xE8, 0x22):  # z64 / ndd
            raise OSError("Cabecera N64 no reconocida")
        return hashlib.md5(data).hexdigest()

    extra = 16 if system == "nes" else (512 if system == "snes" else 0)
    with open(path, "rb") as f:
        data = f.read(MAX_BUFFER + extra)
    if system == "nes" and data[:4] in (b"NES\x1a", b"FDS\x1a"):
        data = data[16:]
    elif system == "snes" and size % 0x2000 == 512:
        data = data[512:]
    return hashlib.md5(data[:MAX_BUFFER]).hexdigest()


def detect_rom(path: Path, allowed_systems=None):
    """Classifies a ROM like the console library does. Returns (system, size) or None."""
    try:
        size = path.stat().st_size
    except OSError:
        return None
    if size <= 0:
        return None
    try:
        with open(path, "rb") as f:
            hdr = f.read(0x150)
    except OSError:
        return None
    ext = path.suffix.lower()
    parent = path.parent.name.lower()
    sat_dir = parent in ("saturn", "segasaturn", "sat")
    snes_dir = parent == "snes"

    system = None
    if ext in (".nes", ".unf"):
        if len(hdr) < 16 or not (hdr[:4] == b"NES\x1a" or hdr[:4] == b"UNIF"):
            return None
        system = "nes"
    elif ext in (".sfc", ".smc", ".fig", ".swc") or (snes_dir and ext == ""):
        if len(hdr) < 0x150:
            return None
        system = "snes"
    elif ext == ".gba":
        if len(hdr) < 0xC0:
            return None
        system = "gba"
    elif ext in (".md", ".gen", ".smd") or (ext == ".bin" and not sat_dir):
        if size < 0x200 or size > 64 * 1024 * 1024:
            return None
        system = "md"
    elif ext == ".sms":
        if size < 0x100 or size > 8 * 1024 * 1024:
            return None
        system = "sms"
    elif ext == ".gg":
        if size < 0x100 or size > 8 * 1024 * 1024:
            return None
        system = "gg"
    elif ext in (".vb", ".vboy"):
        if len(hdr) < 0x100 or size > 32 * 1024 * 1024:
            return None
        system = "vb"
    elif ext in (".n64", ".z64", ".v64"):
        if size < 0x1000:
            return None
        ok = hdr[:4] in (b"\x80\x37\x12\x40", b"\x37\x80\x40\x12", b"\x40\x12\x37\x80")
        if not ok:
            return None
        system = "n64"
    elif ext == ".min":
        if size <= 0x2100 or size > 0x200000:
            return None
        system = "pmini"
    elif ext in (".gb", ".gbc", ".dmg"):
        if len(hdr) != 0x150:
            return None
        system = "gbc" if (hdr[0x143] & 0x80) else "gb"
    else:
        return None

    if allowed_systems and system not in allowed_systems:
        return None
    return system, size


def _check_cancel(cancel):
    return bool(cancel and cancel.is_set())


def scan_library(rom_root: Path, allowed_systems=None, progress=None, cancel=None):
    """Walks rom_root and returns RomEntry objects for supported console ROMs."""
    files = []
    for dirpath, dirnames, filenames in os.walk(rom_root):
        dirnames[:] = sorted(d for d in dirnames if not d.startswith("."))
        for fn in sorted(filenames):
            if fn.startswith("."):
                continue
            files.append(Path(dirpath) / fn)
    entries = []
    total = len(files)
    for i, path in enumerate(files):
        if _check_cancel(cancel):
            break
        if progress:
            progress(i, total, f"Analizando {path.name}")
        info = detect_rom(path, allowed_systems)
        if not info:
            continue
        system, size = info
        try:
            h = compute_ra_hash(path, system, size)
        except OSError:
            continue
        console_id, label = SYSTEMS[system]
        entries.append(
            RomEntry(
                path=path,
                system=system,
                console_id=console_id,
                system_label=label,
                hash=h,
                title=path.stem,
                size=size,
            )
        )
    if progress:
        progress(total, total, "Análisis completado")
    return entries


def system_counts(entries):
    counts = {}
    for e in entries:
        counts[e.system] = counts.get(e.system, 0) + 1
    return counts


def parse_systems(value):
    if not value:
        return None
    keys = []
    for part in value.replace(",", " ").split():
        k = part.strip().lower()
        if k not in SYSTEMS:
            raise SystemExit(f"Sistema no valido: {k} (usa: {', '.join(SYSTEMS)})")
        keys.append(k)
    return set(keys)


# ---------------------------------------------------------------------------
# Throttled API and bulk seeding


class ThrottledAPI(RetroAchievementsAPI):
    def __init__(self, cache_dir: Path, account_path=None, delay=0.5, retries=4,
                 log=None, cancel=None):
        super().__init__(cache_dir, account_path)
        self.delay = max(0.0, float(delay))
        self.retries = max(0, int(retries))
        self._last_call = 0.0
        self._log = log
        self._cancel = cancel
        self._lock = threading.Lock()

    def _sleep(self, seconds):
        end = time.monotonic() + max(0.0, seconds)
        while True:
            if _check_cancel(self._cancel):
                return False
            left = end - time.monotonic()
            if left <= 0:
                return True
            time.sleep(min(0.2, left))

    def _wait_turn(self):
        with self._lock:
            if self.delay <= 0:
                self._last_call = time.monotonic()
                return True
            left = self.delay - (time.monotonic() - self._last_call)
            if left > 0 and not self._sleep(left):
                return False
            self._last_call = time.monotonic()
            return True

    def call(self, params):
        attempts = self.retries + 1
        last_exc = None
        for attempt in range(attempts):
            if _check_cancel(self._cancel):
                raise SyncError("Cancelado")
            if not self._wait_turn():
                raise SyncError("Cancelado")
            try:
                status, data, obj = super().call(params, retry_rate_limit=False)
            except SyncError as exc:
                last_exc = exc
                if attempt + 1 >= attempts:
                    raise
                if self._log:
                    self._log(f"  red: {exc}; reintentando...")
                if not self._sleep(min(20.0, 2.0 * (attempt + 1))):
                    raise SyncError("Cancelado") from exc
                continue
            if status == 429 or status >= 500:
                if attempt + 1 >= attempts:
                    return status, data, obj
                wait = min(30.0, 4.0 * (attempt + 1))
                if self._log:
                    self._log(f"  servidor ocupado (HTTP {status}); esperando {wait:.0f} s...")
                if not self._sleep(wait):
                    raise SyncError("Cancelado")
                continue
            return status, data, obj
        if last_exc:
            raise last_exc
        raise SyncError("Fallo de red")


def load_state(state_path: Path):
    try:
        data = json.loads(state_path.read_text(encoding="utf-8"))
        if isinstance(data, dict):
            return data
    except (OSError, json.JSONDecodeError):
        pass
    return {"unmatched": [], "matched": {}}


def save_state(state_path: Path, state):
    try:
        state_path.parent.mkdir(parents=True, exist_ok=True)
        tmp = state_path.with_name(state_path.name + ".tmp")
        tmp.write_text(json.dumps(state, ensure_ascii=False, indent=1), encoding="utf-8")
        os.replace(tmp, state_path)
    except OSError:
        pass


def _cache_complete(cache_dir: Path, h: str) -> bool:
    sets = cache_dir / f"sets_{h}.json"
    sess = cache_dir / f"session_{h}.json"
    try:
        return sets.is_file() and sets.stat().st_size > 0 and sess.is_file() and sess.stat().st_size > 0
    except OSError:
        return False


def seed_library(api, cache_dir: Path, entries, refresh=False, retry_unmatched=False,
                 state_path=None, progress=None, log=None, cancel=None):
    """Resolves entries against RA and writes cache files for matched games."""
    log = log or (lambda _s: None)
    summary = SeedSummary(files=len(entries))
    by_hash = {}
    for e in entries:
        by_hash.setdefault(e.hash, e)
    unique = list(by_hash.items())
    summary.unique = len(unique)
    if state_path is None:
        state_path = cache_dir.parent / "ach_sync_state.json"
    state = load_state(state_path)
    unmatched = set(state.get("unmatched") or [])
    matched_state = state.get("matched")
    if not isinstance(matched_state, dict):
        matched_state = state["matched"] = {}
    state_changed = False
    total = len(unique)

    for idx, (h, entry) in enumerate(unique):
        if _check_cancel(cancel):
            summary.cancelled = True
            break
        if progress:
            progress(idx, total, f"Consultando {entry.title}...")
        if _cache_complete(cache_dir, h) and not refresh:
            summary.cached += 1
            continue
        if not refresh and not retry_unmatched and h in unmatched:
            summary.skipped_unmatched += 1
            continue

        try:
            status, data, obj = api.call(
                [("r", "achievementsets"), ("u", api.username), ("t", api.token), ("m", h)]
            )
        except SyncError as exc:
            if str(exc) == "Cancelado":
                summary.cancelled = True
                break
            log(f"ERROR de red con {entry.title}: {exc}")
            summary.errors += 1
            break
        if status in (401, 403) or (isinstance(obj, dict) and obj.get("Code") == "invalid_credentials"):
            raise SyncError("RetroAchievements rechazo las credenciales durante la descarga")
        if status == 404 or (isinstance(obj, dict) and obj.get("Code") == "not_found"):
            # RA answers HTTP 404 ("Unknown game.") for hashes not in its database.
            if h not in unmatched:
                summary.unmatched_new += 1
            unmatched.add(h)
            state_changed = True
            if progress:
                progress(idx + 1, total, f"No reconocido: {entry.title}")
            continue
        if status != 200 or not isinstance(obj, dict):
            log(f"ERROR HTTP {status} con {entry.title}")
            summary.errors += 1
            continue
        if obj.get("Success") is not True:
            if h not in unmatched:
                summary.unmatched_new += 1
            unmatched.add(h)
            state_changed = True
            if progress:
                progress(idx + 1, total, f"No reconocido: {entry.title}")
            continue
        gid = _as_int(obj.get("GameId"))
        if gid <= 0:
            unmatched.add(h)
            state_changed = True
            summary.unmatched_new += 1
            continue

        try:
            st2, data2, obj2 = api.call(
                [
                    ("r", "startsession"),
                    ("u", api.username),
                    ("t", api.token),
                    ("g", str(gid)),
                    ("h", "0"),
                    ("m", h),
                    ("l", RCHEEVOS_VERSION),
                ]
            )
        except SyncError as exc:
            if str(exc) == "Cancelado":
                summary.cancelled = True
                break
            log(f"ERROR de red en startsession de {entry.title}: {exc}")
            summary.errors += 1
            break
        if st2 != 200 or not isinstance(obj2, dict) or obj2.get("Success") is not True:
            err = obj2.get("Error") if isinstance(obj2, dict) else f"HTTP {st2}"
            log(f"ERROR en startsession de {entry.title}: {err}")
            summary.errors += 1
            continue

        api.write_bytes(f"sets_{h}.json", data)
        api.write_bytes(f"session_{h}.json", data2)
        summary.written.extend([f"sets_{h}.json", f"session_{h}.json"])
        summary.matched_new += 1
        unmatched.discard(h)
        state_changed = True
        info = sets_info(obj)
        matched_state[h] = {"game_id": gid, "title": info["title"], "achievements": info["achievements"]}
        log(
            f"NUEVO: {info['title'] or entry.title} [{entry.system}] "
            f"GameId={gid} logros={info['achievements']}"
        )
        if progress:
            progress(idx + 1, total, f"Descargado: {info['title'] or entry.title}")

    if state_changed:
        state["unmatched"] = sorted(unmatched)
        save_state(state_path, state)
    if progress:
        progress(total, total, "Proceso terminado")
    return summary


def run_seed_all(rom_root: Path, cache_dir: Path, allowed_systems=None, refresh=False,
                 retry_unmatched=False, delay=0.5, limit=0, account_path=None,
                 progress=None, log=None, cancel=None):
    log = log or (lambda _s: None)
    rom_root = Path(rom_root).expanduser().resolve()
    cache_dir = Path(cache_dir).expanduser().resolve()
    if not rom_root.is_dir():
        raise SyncError(f"No existe la carpeta de ROMs: {rom_root}")
    cache_dir.mkdir(parents=True, exist_ok=True)
    log(f"Analizando ROMs en {rom_root} ...")
    entries = scan_library(rom_root, allowed_systems, progress=progress, cancel=cancel)
    if _check_cancel(cancel):
        raise SyncError("Cancelado")
    if limit and limit > 0:
        entries = entries[:limit]
    counts = system_counts(entries)
    log("ROMs compatibles: " + ", ".join(f"{SYSTEMS[k][1]}={counts[k]}" for k in SYSTEMS if k in counts))
    unique_hashes = len({e.hash for e in entries})
    log(f"Total: {len(entries)} ROMs, {unique_hashes} hashes unicos")
    api = ThrottledAPI(cache_dir, account_path, delay=delay, log=log, cancel=cancel)
    obj = api.login(quiet=True)
    log(f"Conectado como {obj.get('User') or api.username} (fuente: {api.source})")
    summary = seed_library(
        api, cache_dir, entries, refresh=refresh, retry_unmatched=retry_unmatched,
        progress=progress, log=log, cancel=cancel,
    )
    log(
        f"Resumen: {summary.files} ROMs / {summary.unique} hashes; "
        f"cacheados antes={summary.cached}; nuevos={summary.matched_new}; "
        f"no reconocidos nuevos={summary.unmatched_new}; "
        f"no reconocidos omitidos={summary.skipped_unmatched}; errores={summary.errors}"
    )
    return summary, entries


# ---------------------------------------------------------------------------
# CLI commands


def _make_core_api(args):
    cache_dir = Path(args.dir).expanduser().resolve()
    account_path = Path(args.account).expanduser().resolve() if getattr(args, "account", None) else None
    if args.command != "status":
        cache_dir.mkdir(parents=True, exist_ok=True)
    return RetroAchievementsAPI(cache_dir, account_path)


def cmd_scan(args):
    allowed = parse_systems(getattr(args, "systems", None))
    entries = scan_library(Path(args.roms).expanduser().resolve(), allowed)
    counts = system_counts(entries)
    print(f"ROMs compatibles: {len(entries)}")
    for k in SYSTEMS:
        if k in counts:
            print(f"  {SYSTEMS[k][1]:26s} {counts[k]}")
    print(f"Hashes unicos: {len({e.hash for e in entries})}")
    if getattr(args, "list", False):
        limit = args.limit if args.limit > 0 else len(entries)
        for e in entries[:limit]:
            print(f"{e.hash}  {e.system:5s}  {e.size:9d}  {e.path}")


def cmd_seed_all(args):
    allowed = parse_systems(getattr(args, "systems", None))
    cache_dir = Path(args.dir).expanduser().resolve()
    account_path = Path(args.account).expanduser().resolve() if getattr(args, "account", None) else None
    if getattr(args, "dry_run", False):
        entries = scan_library(Path(args.roms).expanduser().resolve(), allowed)
        if args.limit > 0:
            entries = entries[:args.limit]
        counts = system_counts(entries)
        print(f"ROMs compatibles: {len(entries)}; hashes unicos: {len({e.hash for e in entries})}")
        for k in SYSTEMS:
            if k in counts:
                print(f"  {SYSTEMS[k][1]:26s} {counts[k]}")
        print("Simulacion (--dry-run): no se ha llamado a RetroAchievements.")
        return 0
    summary, _ = run_seed_all(
        Path(args.roms), cache_dir, allowed_systems=allowed, refresh=args.refresh,
        retry_unmatched=args.retry_unmatched, delay=args.delay, limit=args.limit,
        account_path=account_path, log=print,
    )
    return 0 if summary.errors == 0 else 1


def _run_core(args, fn, subargs):
    api = _make_core_api(args)
    try:
        fn(api, subargs)
    except SyncError as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 1
    return 0


def _add_cache_args(p):
    p.add_argument("--dir", default=os.environ.get("RA_CACHE_DIR", "ra_cache"),
                   help=tr("cli.cache_help"))
    p.add_argument("--account", default=None, help=tr("cli.account_help"))


# ---------------------------------------------------------------------------
# GUI (Tkinter)


def launch_gui(lang=None):
    try:
        import tkinter as tk
        from tkinter import filedialog, font as tkfont, messagebox, ttk
    except Exception as exc:  # pragma: no cover
        print(tr("error.tk_missing", exc))
        print(tr("log.tk_linux"))
        return 1

    is_windows = os.name == "nt"
    has_mtp = is_windows and resource_path("mtp_sync.ps1").is_file()
    stage_root = Path(tempfile.gettempdir()) / "ach-sync"
    create_flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
    cfg = load_gui_config()
    set_language(normalize_lang(lang) or normalize_lang(cfg.get("lang")) or detect_language())

    C = {
        "bg": "#121216",        # Retro Online dark background
        "panel": "#1b1b20",     # Retro Online panel
        "panel2": "#232329",
        "header": "#0d0d11",
        "text": "#f6f6f8",
        "soft": "#e0e0e6",
        "muted": "#a0a0ac",
        "border": "#2f2f38",
        "accent": "#e60012",     # Retro Online red
        "accent_hi": "#ff2a36",
        "accent_soft": "#ff5a66",
        "entry": "#151519",
        "log": "#0c0c10",
        "yellow": "#facc5c",
    }

    class _QueueWriter:
        def __init__(self, post):
            self.post = post
            self.buf = ""

        def write(self, s):
            self.buf += s
            while "\n" in self.buf:
                line, self.buf = self.buf.split("\n", 1)
                if line.strip():
                    self.post(line.rstrip())
            return len(s)

        def flush(self):
            if self.buf.strip():
                self.post(self.buf.strip())
            self.buf = ""

    class SyncGui(tk.Tk):
        def __init__(self):
            super().__init__()
            self.title(tr("app.title", APP_NAME, APP_VERSION))
            self.geometry("900x720")
            self.minsize(820, 650)
            self.configure(bg=C["bg"])
            families = set(tkfont.families(self))
            family = "Segoe UI" if "Segoe UI" in families else ("DejaVu Sans" if "DejaVu Sans" in families else "TkDefaultFont")
            mono = "Consolas" if "Consolas" in families else ("DejaVu Sans Mono" if "DejaVu Sans Mono" in families else "TkFixedFont")
            self.f_norm = (family, 10)
            self.f_bold = (family, 10, "bold")
            self.f_small = (family, 9)
            self.f_title = (family, 22, "bold")
            self.f_sub = (family, 10)
            self.f_mono = (mono, 9)

            saved_roms = str(cfg.get("roms") or "")
            if saved_roms and not Path(saved_roms).is_dir():
                saved_roms = ""
            self.rom_var = tk.StringVar(value=saved_roms)
            self.cache_var = tk.StringVar(value=str(cfg.get("cache") or ""))
            default_mode = cfg.get("mode") or ("mtp" if has_mtp else "local")
            if default_mode == "mtp" and not has_mtp:
                default_mode = "local"
            self.mode_var = tk.StringVar(value=default_mode)
            default_rom_source = cfg.get("rom_source") or ("switch" if has_mtp else "local")
            if default_rom_source == "switch" and not has_mtp:
                default_rom_source = "local"
            self.rom_source_var = tk.StringVar(value=default_rom_source)
            self.n64_var = tk.BooleanVar(value=bool(cfg.get("n64", True)))
            self.retry_var = tk.BooleanVar(value=bool(cfg.get("retry", False)))
            self.refresh_var = tk.BooleanVar(value=bool(cfg.get("refresh", False)))
            self.status_var = tk.StringVar(value=tr("status.ready"))
            self.conn_var = tk.StringVar(value=tr("conn.searching"))
            self.running = False
            self.cancel_event = threading.Event()
            self.msgq = queue.Queue()
            self.probe_info = {"connected": False}
            self._probing = False
            self._mtp_lock = threading.Lock()
            self._manual_mode = False
            self._pending_log = ""
            self._detect_default_roms()
            self._set_window_icon()
            self._build()
            self._apply_mode()
            self.protocol("WM_DELETE_WINDOW", self._on_close)
            if self._pending_log:
                self._append_log(self._pending_log)
                self._pending_log = ""
            self.after(100, self._poll)
            if has_mtp:
                self.after(250, lambda: self._start_probe(details=True))
                self.after(6000, self._probe_timer)

        # -- helpers ---------------------------------------------------------

        def _set_window_icon(self):
            png = resource_path("assets/icon.png")
            if png.exists():
                try:
                    self._icon_photo = tk.PhotoImage(file=str(png))
                    self.iconphoto(True, self._icon_photo)
                except Exception:
                    pass
            if is_windows:
                ico = resource_path("assets/icon.ico")
                if ico.exists():
                    try:
                        self.iconbitmap(default=str(ico))
                    except Exception:
                        pass

        def _detect_default_roms(self):
            if self.rom_var.get().strip():
                return
            if getattr(sys, "frozen", False):
                exe_dir = Path(sys.executable).resolve().parent
                bases = [exe_dir, exe_dir.parent, exe_dir.parent.parent, Path.cwd()]
            else:
                bases = [HERE, HERE.parent, HERE.parent.parent, HERE.parent.parent.parent, Path.cwd()]
            candidates = []
            for base in bases:
                candidates.append(base / "sd" / "roms")
                candidates.append(base / "roms")
            seen = set()
            for cand in candidates:
                try:
                    cand = cand.resolve()
                except OSError:
                    continue
                if cand in seen:
                    continue
                seen.add(cand)
                if cand.is_dir() and any((cand / sub).is_dir() for sub in ("gba", "snes", "nes", "gb", "gbc")):
                    self.rom_var.set(str(cand))
                    if self.rom_source_var.get() != "switch":
                        self._pending_log = tr("log.roms_detected", cand)
                    return

        # -- probe -----------------------------------------------------------

        def _probe_sync(self, details=False):
            helper = resource_path("mtp_sync.ps1")
            if not helper.is_file():
                return {"connected": False}
            cmd = ["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(helper),
                   "-Mode", "probe", "-StageRoot", str(stage_root)]
            if details:
                cmd.append("-Details")
            try:
                with self._mtp_lock:
                    res = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8",
                                         errors="replace", creationflags=create_flags, timeout=45)
            except Exception:
                return {"connected": False}
            for line in (res.stdout or "").splitlines():
                if line.startswith("PROBE_JSON:"):
                    try:
                        return json.loads(line[len("PROBE_JSON:"):])
                    except json.JSONDecodeError:
                        pass
            return {"connected": False}

        def _start_probe(self, details=False):
            if not has_mtp or self._probing or self.running:
                return
            self._probing = True

            def work():
                info = self._probe_sync(details=details)
                self._post("probe", info)
                self._post("probe_done")

            threading.Thread(target=work, daemon=True).start()

        def _probe_timer(self):
            if has_mtp:
                self._start_probe(details=False)
                self.after(6000, self._probe_timer)

        def _handle_probe(self, info):
            info = info if isinstance(info, dict) else {"connected": False}
            if info.get("connected"):
                merged = dict(self.probe_info if isinstance(self.probe_info, dict) else {})
                merged.update(info)
                info = merged
            self.probe_info = info
            if not info.get("connected"):
                self.conn_var.set(tr("conn.none"))
                self.conn_label.configure(fg=C["muted"])
                self._refresh_hint()
                return
            responder = info.get("responder") or ""
            app_open = bool(info.get("app_open"))
            if app_open:
                txt = tr("conn.open")
            elif responder == "hbmenu":
                txt = tr("conn.closed")
            else:
                txt = tr("conn.other")
            if "ra_enabled" in info:
                if info.get("ra_enabled") and info.get("ra_username"):
                    txt += tr("conn.ra", info.get("ra_username"))
                elif info.get("account_present") or info.get("ra_has_token"):
                    txt += tr("conn.ready")
                else:
                    txt += tr("conn.unconfigured")
            self.conn_var.set(txt)
            self.conn_label.configure(fg=C["accent_soft"])
            if has_mtp and app_open and not self._manual_mode and self.mode_var.get() != "mtp":
                self.mode_var.set("mtp")
                self._apply_mode()
            self._refresh_hint()

        def _refresh_hint(self):
            parts = []
            if has_mtp and self.rom_source_var.get() == "switch":
                parts.append(tr("hint.roms_switch"))
            elif self.rom_var.get().strip():
                parts.append(tr("hint.roms_local"))
            mtp = self.mode_var.get() == "mtp" and has_mtp
            if mtp:
                info = self.probe_info or {}
                if info.get("connected"):
                    if info.get("app_open"):
                        txt = tr("hint.mtp_active")
                    else:
                        txt = tr("hint.mtp_closed")
                else:
                    txt = tr("hint.mtp_disconnected")
                folders = info.get("rom_folders") or []
                if folders:
                    known = [f for f in folders if f.lower() in (
                        "gb", "gbc", "nes", "snes", "gba", "md", "genesis", "megadrive",
                        "sms", "mastersystem", "gg", "gamegear", "vb", "virtualboy",
                        "n64", "pokemini", "min")]
                    if known:
                        txt += "  SD: " + ", ".join(known[:10])
                parts.append(txt)
            elif not has_mtp:
                parts.append(tr("hint.mtp_windows"))
            else:
                parts.append(tr("hint.local"))
            self.mtp_hint.configure(text=" ".join(parts))

        # -- construction ----------------------------------------------------

        def _build(self):
            self.configure(bg=C["bg"])
            style = ttk.Style(self)
            try:
                style.theme_use("clam")
            except Exception:
                pass
            bg, panel, text, muted, border = C["bg"], C["panel"], C["text"], C["muted"], C["border"]
            accent, accent_hi = C["accent"], C["accent_hi"]
            style.configure(".", font=self.f_norm, background=bg, foreground=text)
            style.configure("TFrame", background=bg)
            style.configure("Card.TFrame", background=panel)
            style.configure("TLabel", background=bg, foreground=text, font=self.f_norm)
            style.configure("Card.TLabel", background=panel, foreground=text, font=self.f_norm)
            style.configure("Muted.TLabel", background=bg, foreground=muted, font=self.f_small)
            style.configure("CardMuted.TLabel", background=panel, foreground=muted, font=self.f_small)
            style.configure("TLabelframe", background=bg, foreground=text, font=self.f_bold, borderwidth=0)
            style.configure("TLabelframe.Label", background=bg, foreground=text, font=self.f_bold)
            style.configure("TCheckbutton", background=bg, foreground=text, font=self.f_norm)
            style.map("TCheckbutton", background=[("active", bg)], foreground=[("disabled", "#666672")])
            style.configure("Card.TCheckbutton", background=panel, foreground=text, font=self.f_norm)
            style.map("Card.TCheckbutton", background=[("active", panel)], foreground=[("disabled", "#666672")])
            style.configure("TRadiobutton", background=bg, foreground=text, font=self.f_norm)
            style.map("TRadiobutton", background=[("active", bg)], foreground=[("disabled", "#666672")])
            style.configure("Card.TRadiobutton", background=panel, foreground=text, font=self.f_norm)
            style.map("Card.TRadiobutton", background=[("active", panel)], foreground=[("disabled", "#666672")])
            style.configure("Dark.TEntry", fieldbackground=C["entry"], foreground=text, insertcolor=text,
                            bordercolor=border, lightcolor=border, darkcolor=border, padding=5)
            style.map("Dark.TEntry", fieldbackground=[("disabled", "#18181c")],
                      foreground=[("disabled", "#777783")])
            style.configure("TButton", padding=(10, 6), font=self.f_norm, background=C["panel2"],
                            foreground=text, bordercolor=border, lightcolor=border, darkcolor=border,
                            focuscolor=panel)
            style.map("TButton", background=[("active", "#32323c"), ("disabled", "#1a1a1f")],
                      foreground=[("disabled", "#666672")])
            style.configure("Accent.TButton", font=self.f_bold, foreground="#ffffff", background=accent,
                            borderwidth=0, padding=(16, 10), focusthickness=0)
            style.map("Accent.TButton", background=[("active", accent_hi), ("disabled", "#4a1b20")],
                      foreground=[("disabled", "#a88f92")])
            style.configure("Horizontal.TProgressbar", troughcolor="#2a2a32", background=accent,
                            bordercolor=border, lightcolor=accent, darkcolor=accent, thickness=10)

            # Header (Retro Online dark + red accent bar)
            header = tk.Frame(self, bg=C["header"])
            header.pack(fill="x")
            tk.Frame(self, bg=accent, height=3).pack(fill="x")
            icon = None
            png = resource_path("assets/icon.png")
            if png.exists():
                try:
                    img = tk.PhotoImage(file=str(png))
                    f = max(1, img.width() // 64)
                    icon = img.subsample(f, f)
                except Exception:
                    icon = None
            if icon:
                self._header_icon = icon
                tk.Label(header, image=icon, bg=C["header"]).pack(side="left", padx=(18, 12), pady=12)
            else:
                tk.Label(header, text="★", fg=accent_hi, bg=C["header"],
                         font=(self.f_title[0], 28, "bold")).pack(side="left", padx=(20, 12), pady=12)
            htext = tk.Frame(header, bg=C["header"])
            htext.pack(side="left", pady=12)
            tk.Label(htext, text=APP_NAME, fg="#ffffff", bg=C["header"], font=self.f_title).pack(anchor="w")
            tk.Label(htext, text=tr("app.subtitle", APP_VERSION), fg=C["soft"],
                     bg=C["header"], font=self.f_sub).pack(anchor="w")
            hright = tk.Frame(header, bg=C["header"])
            hright.pack(side="right", padx=18)
            tk.Label(hright, text=tr("app.tagline"), fg=C["muted"],
                     bg=C["header"], font=self.f_small).pack(anchor="e")
            lrow = tk.Frame(hright, bg=C["header"])
            lrow.pack(anchor="e", pady=(6, 0))
            for code, label in (("es", "ES"), ("en", "EN")):
                active = get_language() == code
                tk.Button(lrow, text=label, command=lambda c=code: self._change_language(c),
                          relief="flat", bd=0, padx=9, pady=2, cursor="hand2",
                          bg=(accent if active else C["panel2"]),
                          fg="#ffffff", activebackground=accent_hi, activeforeground="#ffffff",
                          font=self.f_small).pack(side="left", padx=(4, 0))

            body = ttk.Frame(self, padding=(16, 10, 16, 10))
            body.pack(fill="both", expand=True)

            # Connection row
            connrow = ttk.Frame(body)
            connrow.pack(fill="x", pady=(0, 6))
            self.conn_label = tk.Label(connrow, textvariable=self.conn_var, bg=C["bg"], fg=C["muted"],
                                       font=self.f_bold, anchor="w")
            self.conn_label.pack(side="left", fill="x", expand=True)
            if has_mtp:
                ttk.Button(connrow, text=tr("btn.detect"), command=lambda: self._start_probe(details=True)).pack(side="right")

            # Library card: ROM source (Switch SD over MTP or local folder) + cache location
            lib = ttk.Frame(body, style="Card.TFrame", padding=12)
            lib.pack(fill="x")
            lib.columnconfigure(1, weight=1)
            self.switch_roms_radio = ttk.Radiobutton(
                lib, text=tr("radio.roms_switch"), variable=self.rom_source_var, value="switch",
                style="Card.TRadiobutton", command=self._rom_source_changed)
            self.switch_roms_radio.grid(row=0, column=0, columnspan=3, sticky="w", pady=(0, 4))
            if not has_mtp:
                self.switch_roms_radio.configure(state="disabled")
            self.local_roms_radio = ttk.Radiobutton(
                lib, text=tr("radio.roms_local"), variable=self.rom_source_var, value="local",
                style="Card.TRadiobutton", command=self._rom_source_changed)
            self.local_roms_radio.grid(row=1, column=0, sticky="w", padx=(0, 8), pady=(0, 6))
            self.rom_entry = ttk.Entry(lib, textvariable=self.rom_var, style="Dark.TEntry")
            self.rom_entry.grid(row=1, column=1, sticky="ew", pady=(0, 6))
            self.rom_browse_btn = ttk.Button(lib, text=tr("btn.browse"), command=self._browse_roms)
            self.rom_browse_btn.grid(row=1, column=2, padx=(8, 0), pady=(0, 6))

            self.mtp_radio = ttk.Radiobutton(lib, text=tr("radio.mtp"),
                            variable=self.mode_var, value="mtp", style="Card.TRadiobutton",
                            command=self._mode_changed)
            self.mtp_radio.grid(row=2, column=0, columnspan=3, sticky="w", pady=2)
            if not has_mtp:
                self.mtp_radio.configure(state="disabled")

            self.cache_row_frame = ttk.Frame(lib, style="Card.TFrame")
            self.cache_row_frame.grid(row=3, column=0, columnspan=3, sticky="ew", pady=(4, 0))
            self.cache_row_frame.columnconfigure(1, weight=1)
            self.local_radio = ttk.Radiobutton(self.cache_row_frame, text=tr("radio.local"),
                                               variable=self.mode_var, value="local", style="Card.TRadiobutton",
                                               command=self._mode_changed)
            self.local_radio.grid(row=0, column=0, sticky="w", padx=(0, 8))
            self.cache_entry = ttk.Entry(self.cache_row_frame, textvariable=self.cache_var, style="Dark.TEntry")
            self.cache_entry.grid(row=0, column=1, sticky="ew")
            self.cache_btn = ttk.Button(self.cache_row_frame, text=tr("btn.browse"), command=self._browse_cache)
            self.cache_btn.grid(row=0, column=2, padx=(8, 0))
            self.mtp_hint = ttk.Label(lib, text="", style="CardMuted.TLabel", wraplength=820, justify="left")
            self.mtp_hint.grid(row=4, column=0, columnspan=3, sticky="w", pady=(4, 0))

            # Options card
            opt = ttk.Frame(body, style="Card.TFrame", padding=10)
            opt.pack(fill="x", pady=(10, 0))
            ttk.Label(opt, text=tr("label.options"), style="Card.TLabel", font=self.f_bold).pack(anchor="w")
            row = ttk.Frame(opt, style="Card.TFrame")
            row.pack(fill="x", pady=(4, 0))
            ttk.Checkbutton(row, text=tr("chk.n64"), variable=self.n64_var,
                            style="Card.TCheckbutton").pack(side="left", padx=(0, 18))
            ttk.Checkbutton(row, text=tr("chk.retry"), variable=self.retry_var,
                            style="Card.TCheckbutton").pack(side="left", padx=(0, 18))
            ttk.Checkbutton(row, text=tr("chk.refresh"), variable=self.refresh_var,
                            style="Card.TCheckbutton").pack(side="left")

            # Actions
            actions = ttk.Frame(body)
            actions.pack(fill="x", pady=(12, 0))
            self.btn_seed = ttk.Button(actions, text=tr("btn.seed"), style="Accent.TButton",
                                       command=self._seed)
            self.btn_seed.pack(side="left")
            self.btn_sync = ttk.Button(actions, text=tr("btn.sync"), command=self._sync)
            self.btn_sync.pack(side="left", padx=(8, 0))
            self.btn_scan = ttk.Button(actions, text=tr("btn.scan"), command=self._scan)
            self.btn_scan.pack(side="left", padx=(8, 0))
            self.btn_account = ttk.Button(actions, text=tr("btn.account_local"), command=self._account_action)
            self.btn_account.pack(side="left", padx=(8, 0))
            self.btn_cancel = ttk.Button(actions, text=tr("btn.cancel"), command=self._cancel, state="disabled")
            self.btn_cancel.pack(side="right")

            # Progress
            prog = ttk.Frame(body)
            prog.pack(fill="x", pady=(12, 0))
            ttk.Label(prog, textvariable=self.status_var, style="Muted.TLabel").pack(anchor="w")
            self.progress = ttk.Progressbar(prog, mode="determinate", maximum=100)
            self.progress.pack(fill="x", pady=(4, 0))

            # Log
            logfrm = tk.Frame(body, bg=C["border"], highlightthickness=1, highlightbackground=C["border"])
            logfrm.pack(fill="both", expand=True, pady=(10, 0))
            self.log = tk.Text(logfrm, height=10, wrap="word", state="disabled", bg=C["log"], fg=C["soft"],
                               insertbackground="#ffffff", relief="flat", padx=10, pady=8, font=self.f_mono,
                               highlightthickness=0)
            scr = ttk.Scrollbar(logfrm, command=self.log.yview)
            self.log.configure(yscrollcommand=scr.set)
            scr.pack(side="right", fill="y")
            self.log.pack(side="left", fill="both", expand=True)

        # -- state / config --------------------------------------------------

        def _save_cfg(self):
            save_gui_config({
                "roms": self.rom_var.get().strip(),
                "rom_source": self.rom_source_var.get(),
                "cache": self.cache_var.get().strip(),
                "mode": self.mode_var.get(),
                "n64": bool(self.n64_var.get()),
                "retry": bool(self.retry_var.get()),
                "refresh": bool(self.refresh_var.get()),
                "lang": get_language(),
            })

        def _change_language(self, lang):
            lang = normalize_lang(lang)
            if not lang or lang == get_language():
                return
            set_language(lang)
            self._save_cfg()
            self._retranslate()

        def _retranslate(self):
            log_text = ""
            try:
                log_text = self.log.get("1.0", "end").rstrip()
            except Exception:
                pass
            self.title(tr("app.title", APP_NAME, APP_VERSION))
            for child in list(self.winfo_children()):
                child.destroy()
            self._build()
            self._apply_mode()
            if self.probe_info:
                self._handle_probe(self.probe_info)
            else:
                self.conn_var.set(tr("conn.searching"))
                self._refresh_hint()
            if self.running:
                self._set_running(True)
            else:
                self.status_var.set(tr("status.ready"))
            if log_text:
                self._append_log(localize(log_text))

        def _mode_changed(self):
            self._manual_mode = True
            self._apply_mode()

        def _rom_source_changed(self):
            if self.rom_source_var.get() == "switch" and not has_mtp:
                self.rom_source_var.set("local")
            self._apply_mode()
            self._save_cfg()

        def _use_switch_roms(self):
            return has_mtp and self.rom_source_var.get() == "switch"

        def _apply_mode(self):
            mtp = self.mode_var.get() == "mtp" and has_mtp
            if self.mode_var.get() == "mtp" and not has_mtp:
                self.mode_var.set("local")
            state = "disabled" if mtp else "normal"
            self.cache_entry.configure(state=state)
            self.cache_btn.configure(state=state)
            rom_state = "disabled" if self._use_switch_roms() else "normal"
            self.rom_entry.configure(state=rom_state)
            self.rom_browse_btn.configure(state=rom_state)
            self.btn_account.configure(text=tr("btn.account_mtp" if mtp else "btn.account_local"))
            if not self.running:
                self.btn_account.configure(state="normal")
            self._refresh_hint()

        def _browse_roms(self):
            d = filedialog.askdirectory(title=tr("label.roms"))
            if d:
                self.rom_var.set(d)
                self._save_cfg()

        def _browse_cache(self):
            d = filedialog.askdirectory(title="ra_cache")
            if d:
                self.cache_var.set(d)

        def _post(self, *item):
            self.msgq.put(item)

        def _log(self, text):
            self._post("log", str(text))

        def _append_log(self, text):
            self.log.configure(state="normal")
            self.log.insert("end", localize(str(text)).rstrip() + "\n")
            self.log.see("end")
            self.log.configure(state="disabled")

        def _set_running(self, running):
            self.running = running
            state = "disabled" if running else "normal"
            for b in (self.btn_seed, self.btn_sync, self.btn_scan):
                b.configure(state=state)
            self.btn_account.configure(state=state)
            self.btn_cancel.configure(state="normal" if running else "disabled")
            if not running:
                self._apply_mode()

        def _cancel(self):
            self.cancel_event.set()
            self.status_var.set(tr("status.cancelling"))

        def _on_close(self):
            if self.running:
                self.cancel_event.set()
                self.status_var.set(tr("status.cancelling_close"))
                self.after(200, self._on_close)
                return
            self._save_cfg()
            self.destroy()

        def _poll(self):
            try:
                while True:
                    item = self.msgq.get_nowait()
                    kind = item[0]
                    if kind == "log":
                        self._append_log(item[1])
                    elif kind == "progress":
                        _, done, total, text = item
                        self.progress.configure(maximum=max(1, total), value=done)
                        self.status_var.set(localize(str(text)))
                    elif kind == "probe":
                        self._handle_probe(item[1])
                    elif kind == "probe_done":
                        self._probing = False
                    elif kind == "finished":
                        _, ok, msg = item
                        self._set_running(False)
                        self.status_var.set(tr("status.ready") if ok else tr("status.error"))
                        if msg:
                            self._append_log(("OK: " if ok else "ERROR: ") + localize(str(msg)))
                        if not ok:
                            messagebox.showerror(APP_NAME, localize(str(msg)))
                    elif kind == "savecfg":
                        self._save_cfg()
            except queue.Empty:
                pass
            self.after(100, self._poll)

        def _worker(self, fn):
            try:
                fn()
            except Exception as exc:
                if str(exc) == "Cancelado":
                    self._post("log", tr("log.stopped_user"))
                    self._post("finished", True, "")
                else:
                    self._post("log", f"ERROR: {localize(str(exc))}")
                    self._post("finished", False, str(exc))
            else:
                self._post("finished", True, "")
            finally:
                self.cancel_event.clear()
                self._post("savecfg")

        def _start(self, fn):
            if self.running:
                return
            self._save_cfg()
            self.cancel_event.clear()
            self._set_running(True)
            self.progress.configure(value=0)
            self.status_var.set(tr("status.working"))
            threading.Thread(target=self._worker, args=(fn,), daemon=True).start()

        def _progress(self, done, total, text):
            self._post("progress", done, total, text)

        def _run_mtp(self, mode, systems=None):
            helper = resource_path("mtp_sync.ps1")
            if not helper.is_file():
                raise SyncError(tr("error.no_mtp_ps1"))
            cmd = ["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(helper),
                   "-Mode", mode, "-StageRoot", str(stage_root)]
            if mode == "pull-roms" and systems:
                cmd.extend(["-Systems", systems])
            timeout = 3600 if mode == "pull-roms" else 900
            meta = {}
            tail = []
            timed_out = [False]
            with self._mtp_lock:
                proc = subprocess.Popen(
                    cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                    encoding="utf-8", errors="replace", bufsize=1,
                    creationflags=create_flags,
                )

                def _kill():
                    timed_out[0] = True
                    try:
                        proc.kill()
                    except Exception:
                        pass

                timer = threading.Timer(timeout, _kill)
                timer.start()
                cancelled = False
                try:
                    assert proc.stdout is not None
                    for line in proc.stdout:
                        if self.cancel_event.is_set():
                            cancelled = True
                            _kill()
                            break
                        s = line.strip()
                        if not s:
                            continue
                        if s.startswith("ROMS_JSON:"):
                            try:
                                meta = json.loads(s[len("ROMS_JSON:"):])
                            except json.JSONDecodeError:
                                pass
                            continue
                        if s.startswith(("PROBE_JSON:", "SETUP_JSON:")):
                            continue
                        tail.append(s)
                        if len(tail) > 8:
                            tail.pop(0)
                        self._log("MTP: " + s)
                        m = re.match(r"ra_cache: (\d+)/(\d+) ", s)
                        if m:
                            self._progress(int(m.group(1)), int(m.group(2)), "MTP: " + s)
                        elif s.startswith("ra_cache: ") and "archivos en la consola" in s:
                            m2 = re.match(r"ra_cache: (\d+) archivos en la consola", s)
                            if m2:
                                self._progress(0, int(m2.group(1)), tr("status.pulling_cache"))
                        elif s.startswith("roms: ") and "descargados" in s:
                            m3 = re.match(r"roms: (\d+) descargados, (\d+) sin cambios", s)
                            if m3:
                                done = int(m3.group(1)) + int(m3.group(2))
                                self._progress(done, max(done, 1), "MTP: " + s)
                    rc = proc.wait()
                finally:
                    timer.cancel()
                    try:
                        if proc.stdout:
                            proc.stdout.close()
                    except Exception:
                        pass
            if cancelled:
                raise SyncError("Cancelado")
            if timed_out[0]:
                raise SyncError(tr("error.mtp_fail", mode, "tiempo de espera agotado"))
            if rc != 0:
                err = "\n".join(tail[-6:]) or f"exit code {rc}"
                raise SyncError(tr("error.mtp_fail", mode, err[-600:]))
            return meta

        def _require_mtp_app(self):
            info = self.probe_info or {}
            if not info.get("connected"):
                raise SyncError(tr("error.no_switch"))
            if not info.get("app_open"):
                raise SyncError(tr("error.ra_closed"))

        def _resolve_cache(self, mtp_cache, cache_local):
            if mtp_cache:
                self._require_mtp_app()
                self._log(tr("log.pulling_cache"))
                self._progress(0, 1, tr("status.pulling_cache"))
                self._run_mtp("pull")
                return stage_root / "ra_cache"
            if not cache_local:
                raise SyncError(tr("error.choose_cache"))
            return Path(cache_local).expanduser().resolve()

        def _resolve_roms(self, use_switch, roms_local, systems=None):
            if use_switch:
                info = self.probe_info or {}
                if not info.get("connected"):
                    raise SyncError(tr("error.no_switch_roms"))
                self._log(tr("log.pulling_roms"))
                self._progress(0, 1, tr("log.pulling_roms"))
                meta = self._run_mtp("pull-roms", systems=systems)
                mirror = stage_root / "switch_roms"
                if not mirror.is_dir() or (meta and not meta.get("ok", True)):
                    raise SyncError(tr("error.pull_roms"))
                self._log(tr("log.roms_ready", mirror))
                return mirror
            if not roms_local or not Path(roms_local).is_dir():
                raise SyncError(tr("msg.choose_roms_local"))
            return Path(roms_local).expanduser().resolve()

        def _roms_ready_to_start(self):
            if self._use_switch_roms():
                info = self.probe_info or {}
                if not info.get("connected"):
                    messagebox.showwarning(APP_NAME, tr("error.no_switch_roms"))
                    if has_mtp:
                        self._start_probe(details=True)
                    return False
                return True
            roms = self.rom_var.get().strip()
            if not roms or not Path(roms).is_dir():
                messagebox.showwarning(APP_NAME, tr("msg.choose_roms_local"))
                return False
            return True

        # -- actions ---------------------------------------------------------

        def _scan(self):
            if not self._roms_ready_to_start():
                return
            # Capture Tk state on the main thread; the worker only gets values.
            use_switch = self._use_switch_roms()
            roms_local = self.rom_var.get().strip()
            include_n64 = bool(self.n64_var.get())
            systems = None if include_n64 else ",".join(k for k in SYSTEMS if k != "n64")

            def work():
                roms = self._resolve_roms(use_switch, roms_local, systems=systems)
                allowed = None if include_n64 else set(SYSTEMS) - {"n64"}
                entries = scan_library(roms, allowed, progress=self._progress, cancel=self.cancel_event)
                counts = system_counts(entries)
                for k in SYSTEMS:
                    if k in counts:
                        self._log(f"{SYSTEMS[k][1]}: {counts[k]}")
                self._log(tr("log.scan_total", len(entries), len({e.hash for e in entries})))

            self._start(work)

        def _seed(self):
            if not self._roms_ready_to_start():
                return
            mtp_cache = self.mode_var.get() == "mtp" and has_mtp
            cache_local = self.cache_var.get().strip()
            if not mtp_cache and not cache_local:
                messagebox.showwarning(APP_NAME, tr("msg.choose_cache"))
                return
            use_switch = self._use_switch_roms()
            roms_local = self.rom_var.get().strip()
            include_n64 = bool(self.n64_var.get())
            systems = None if include_n64 else ",".join(k for k in SYSTEMS if k != "n64")
            allowed = None if include_n64 else set(SYSTEMS) - {"n64"}
            refresh = bool(self.refresh_var.get())
            retry = bool(self.retry_var.get())

            def work():
                cache_dir = self._resolve_cache(mtp_cache, cache_local)
                roms = self._resolve_roms(use_switch, roms_local, systems=systems)
                summary, _ = run_seed_all(
                    roms, cache_dir, allowed_systems=allowed, refresh=refresh,
                    retry_unmatched=retry, progress=self._progress, log=self._log,
                    cancel=self.cancel_event,
                )
                if mtp_cache and summary.matched_new > 0:
                    self._log(tr("log.uploading_new"))
                    self._run_mtp("push")
                if summary.cancelled:
                    self._log(tr("log.stopped_user"))

            self._start(work)

        def _sync(self):
            mtp_cache = self.mode_var.get() == "mtp" and has_mtp
            cache_local = self.cache_var.get().strip()
            if not mtp_cache and not cache_local:
                messagebox.showwarning(APP_NAME, tr("msg.choose_cache"))
                return

            def work():
                cache_dir = self._resolve_cache(mtp_cache, cache_local)
                api = RetroAchievementsAPI(cache_dir, None)
                writer = _QueueWriter(self._log)
                with contextlib.redirect_stdout(writer):
                    ach_core.cmd_sync(api, argparse.Namespace())
                writer.flush()
                if mtp_cache:
                    self._run_mtp("push")

            self._start(work)

        def _account_action(self):
            if self.mode_var.get() == "mtp" and has_mtp:
                self._switch_setup_dialog()
            else:
                self._local_account_dialog()

        def _prefill_username(self, cache_dir=None):
            info = self.probe_info or {}
            u = info.get("account_username") or info.get("ra_username") or ""
            if u:
                return u
            if cache_dir is not None:
                try:
                    cands = ach_core.load_credential_candidates(Path(cache_dir), None)
                    if cands:
                        return cands[0][0]
                except Exception:
                    pass
            return ""

        def _switch_setup_dialog(self):
            if not (self.probe_info or {}).get("connected"):
                messagebox.showwarning(APP_NAME, tr("msg.no_switch_setup"))
                self._start_probe(details=True)
                return
            dlg = tk.Toplevel(self)
            dlg.title(tr("dialog.setup.title"))
            dlg.configure(bg=C["bg"])
            dlg.transient(self)
            dlg.grab_set()
            dlg.resizable(False, False)
            frm = ttk.Frame(dlg, padding=16)
            frm.pack(fill="both", expand=True)
            ttk.Label(frm, text=tr("dialog.setup.heading"), font=self.f_bold).grid(
                row=0, column=0, columnspan=2, sticky="w")
            ttk.Label(frm, text=tr("dialog.setup.sub"),
                      style="Muted.TLabel").grid(row=1, column=0, columnspan=2, sticky="w", pady=(2, 10))
            user_var = tk.StringVar(value=self._prefill_username())
            auth_var = tk.StringVar(value="password")
            secret_var = tk.StringVar()
            ttk.Label(frm, text=tr("dialog.user")).grid(row=2, column=0, sticky="w", pady=4)
            user_entry = ttk.Entry(frm, textvariable=user_var, width=34, style="Dark.TEntry")
            user_entry.grid(row=2, column=1, sticky="ew", padx=(8, 0), pady=4)
            ttk.Radiobutton(frm, text=tr("dialog.setup.pass"), variable=auth_var,
                            value="password").grid(row=3, column=0, columnspan=2, sticky="w", pady=(6, 0))
            ttk.Radiobutton(frm, text=tr("dialog.setup.token"), variable=auth_var,
                            value="token").grid(row=4, column=0, columnspan=2, sticky="w", pady=(2, 4))
            ttk.Label(frm, text=tr("dialog.setup.secret")).grid(row=5, column=0, sticky="w", pady=4)
            secret_entry = ttk.Entry(frm, textvariable=secret_var, show="•", width=34, style="Dark.TEntry")
            secret_entry.grid(row=5, column=1, sticky="ew", padx=(8, 0), pady=4)
            err_var = tk.StringVar(value="")
            ttk.Label(frm, textvariable=err_var, foreground=C["accent_soft"]).grid(
                row=6, column=0, columnspan=2, sticky="w")
            btns = ttk.Frame(frm)
            btns.grid(row=7, column=0, columnspan=2, sticky="e", pady=(12, 0))

            def do_cancel():
                dlg.destroy()

            def do_ok():
                user = user_var.get().strip()
                secret = secret_var.get()
                if not user or not secret:
                    err_var.set(tr("dialog.setup.err_empty"))
                    return
                mode = auth_var.get()
                dlg.destroy()

                def work():
                    stage_root.mkdir(parents=True, exist_ok=True)
                    acct_path = stage_root / "ra_account.txt"
                    tmpcache = stage_root / "setup_cache"
                    tmpcache.mkdir(parents=True, exist_ok=True)
                    if mode == "password":
                        api = RetroAchievementsAPI(tmpcache, None)
                        login_user, _ = ach_core.password_login_to_account(api, user, secret, acct_path)
                        self._log(tr("log.token_obtained", login_user))
                    else:
                        acct_path.write_text(f"usuario={user}\ntoken={secret}\n", encoding="utf-8")
                        api = RetroAchievementsAPI(tmpcache, acct_path)
                        obj = api.login(quiet=True)
                        self._log(tr("log.token_validated", obj.get('User') or user))
                    helper = resource_path("mtp_sync.ps1")
                    cmd = ["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(helper),
                           "-Mode", "setup-account", "-StageRoot", str(stage_root)]
                    with self._mtp_lock:
                        res = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8",
                                             errors="replace", creationflags=create_flags, timeout=120)
                    setup = None
                    for line in (res.stdout or "").splitlines():
                        if line.startswith("SETUP_JSON:"):
                            try:
                                setup = json.loads(line[len("SETUP_JSON:"):])
                            except json.JSONDecodeError:
                                setup = None
                        else:
                            self._log("MTP: " + line)
                    if res.returncode != 0:
                        err = (res.stderr or res.stdout or "setup fallo").strip()
                        raise SyncError(err[-600:])
                    if setup:
                        if setup.get("config_updated"):
                            self._log(tr("log.config_updated"))
                        elif setup.get("app_open"):
                            self._log(tr("log.account_copied"))
                        elif setup.get("note"):
                            self._log(str(setup.get("note")))
                    info = self._probe_sync(details=True)
                    self._post("probe", info)
                    self._log(tr("log.setup_done"))

                self._start(work)

            ttk.Button(btns, text=tr("dialog.cancel"), command=do_cancel).pack(side="left", padx=(0, 8))
            ttk.Button(btns, text=tr("dialog.setup.send"), style="Accent.TButton", command=do_ok).pack(side="left")
            dlg.bind("<Return>", lambda _e: do_ok())
            dlg.bind("<Escape>", lambda _e: do_cancel())
            user_entry.focus_set()

        def _local_account_dialog(self):
            cache = self.cache_var.get().strip()
            if not cache:
                messagebox.showinfo(APP_NAME, tr("msg.choose_cache_first"))
                return
            cache_dir = Path(cache).expanduser().resolve()
            cache_dir.mkdir(parents=True, exist_ok=True)
            dlg = tk.Toplevel(self)
            dlg.title(tr("dialog.local.title"))
            dlg.configure(bg=C["bg"])
            dlg.transient(self)
            dlg.grab_set()
            dlg.resizable(False, False)
            frm = ttk.Frame(dlg, padding=16)
            frm.pack(fill="both", expand=True)
            ttk.Label(frm, text=tr("dialog.local.heading"), font=self.f_bold).grid(
                row=0, column=0, columnspan=2, sticky="w", pady=(0, 4))
            ttk.Label(frm, text=tr("dialog.local.sub"),
                      style="Muted.TLabel").grid(row=1, column=0, columnspan=2, sticky="w", pady=(0, 10))
            user_var = tk.StringVar(value=self._prefill_username(cache_dir))
            pass_var = tk.StringVar()
            ttk.Label(frm, text=tr("dialog.user")).grid(row=2, column=0, sticky="w", pady=4)
            user_entry = ttk.Entry(frm, textvariable=user_var, width=32, style="Dark.TEntry")
            user_entry.grid(row=2, column=1, sticky="ew", padx=(8, 0), pady=4)
            ttk.Label(frm, text=tr("dialog.pass")).grid(row=3, column=0, sticky="w", pady=4)
            pass_entry = ttk.Entry(frm, textvariable=pass_var, show="•", width=32, style="Dark.TEntry")
            pass_entry.grid(row=3, column=1, sticky="ew", padx=(8, 0), pady=4)
            err_var = tk.StringVar(value="")
            ttk.Label(frm, textvariable=err_var, foreground=C["accent_soft"]).grid(
                row=4, column=0, columnspan=2, sticky="w")
            btns = ttk.Frame(frm)
            btns.grid(row=5, column=0, columnspan=2, sticky="e", pady=(12, 0))

            def do_cancel():
                dlg.destroy()

            def do_login():
                user, password = user_var.get().strip(), pass_var.get()
                if not user or not password:
                    err_var.set(tr("dialog.err_empty"))
                    return
                dlg.destroy()

                def work():
                    api = RetroAchievementsAPI(cache_dir, None)
                    login_user, target = ach_core.password_login_to_account(api, user, password, None)
                    self._log(tr("log.token_saved", login_user, target))

                self._start(work)

            ttk.Button(btns, text=tr("dialog.cancel"), command=do_cancel).pack(side="left", padx=(0, 8))
            ttk.Button(btns, text=tr("dialog.connect"), style="Accent.TButton", command=do_login).pack(side="left")
            dlg.bind("<Return>", lambda _e: do_login())
            dlg.bind("<Escape>", lambda _e: do_cancel())
            user_entry.focus_set()

    app = SyncGui()
    app.mainloop()
    return 0


# ---------------------------------------------------------------------------
# Entry point


def main(argv=None):
    if argv is None:
        argv = sys.argv[1:]
        if not argv:
            argv = ["gui"]  # double-click / no arguments opens the interface
    raw = list(argv)
    lang_override = None
    cleaned = []
    i = 0
    while i < len(raw):
        arg = raw[i]
        if arg == "--lang" and i + 1 < len(raw):
            lang_override = raw[i + 1]
            i += 2
            continue
        if arg.startswith("--lang="):
            lang_override = arg.split("=", 1)[1]
            i += 1
            continue
        cleaned.append(arg)
        i += 1
    argv = cleaned
    configured = load_gui_config().get("lang")
    lang = normalize_lang(lang_override) or normalize_lang(configured) or detect_language()
    set_language(lang)

    parser = argparse.ArgumentParser(description=tr("cli.desc", APP_NAME, APP_VERSION))
    parser.add_argument("--lang", choices=("es", "en"), default=None, help=tr("cli.lang"))
    parser.add_argument("--version", action="version", version=f"{APP_NAME} {APP_VERSION}")
    sub = parser.add_subparsers(dest="command", required=True)

    sub.add_parser("gui", help=tr("cli.gui")).set_defaults(
        func=lambda _a: launch_gui(lang_override))

    p_scan = sub.add_parser("scan", help=tr("cli.scan"))
    p_scan.add_argument("--roms", required=True, help=tr("cli.roms_help"))
    p_scan.add_argument("--systems", default=None)
    p_scan.add_argument("--limit", type=int, default=0)
    p_scan.add_argument("--list", action="store_true")
    p_scan.set_defaults(func=cmd_scan)

    p_seed = sub.add_parser("seed-all", help=tr("cli.seed_all"))
    p_seed.add_argument("--roms", required=True, help=tr("cli.roms_help"))
    _add_cache_args(p_seed)
    p_seed.add_argument("--systems", default=None)
    p_seed.add_argument("--delay", type=float, default=0.5)
    p_seed.add_argument("--limit", type=int, default=0)
    p_seed.add_argument("--refresh", action="store_true")
    p_seed.add_argument("--retry-unmatched", action="store_true")
    p_seed.add_argument("--dry-run", action="store_true")
    p_seed.set_defaults(func=cmd_seed_all)

    p_status = sub.add_parser("status", help=tr("cli.status"))
    _add_cache_args(p_status)
    p_status.set_defaults(func=lambda a: _run_core(a, ach_core.cmd_status, a))

    p_sync = sub.add_parser("sync", help=tr("cli.sync"))
    _add_cache_args(p_sync)
    p_sync.add_argument("--all", action="store_true", help=tr("cli.sync_all"))
    p_sync.set_defaults(func=lambda a: _run_core(a, ach_core.cmd_sync, a))

    p_upload = sub.add_parser("upload", help=tr("cli.upload"))
    _add_cache_args(p_upload)
    p_upload.set_defaults(func=lambda a: _run_core(a, ach_core.cmd_upload, a))

    p_seed1 = sub.add_parser("seed", help=tr("cli.seed"))
    _add_cache_args(p_seed1)
    p_seed1.add_argument("--game", action="append")
    p_seed1.add_argument("--log", default=None)
    p_seed1.add_argument("--last", type=int, default=1)
    p_seed1.set_defaults(func=lambda a: _run_core(a, ach_core.cmd_seed, a))

    p_reset = sub.add_parser("reset", help=tr("cli.reset"))
    _add_cache_args(p_reset)
    p_reset.add_argument("--game", default=None)
    p_reset.add_argument("--last", type=int, default=1)
    p_reset.set_defaults(func=lambda a: _run_core(a, ach_core.cmd_reset, a))

    p_login = sub.add_parser("login", help=tr("cli.login"))
    _add_cache_args(p_login)
    p_login.add_argument("--username", default=None)
    p_login.add_argument("--out", default=None)
    p_login.set_defaults(func=lambda a: _run_core(a, ach_core.cmd_login, a))

    args = parser.parse_args(argv)
    args.lang = lang_override
    old_out, old_err = sys.stdout, sys.stderr
    wrap = get_language() == "en" and old_out is not None and old_err is not None
    if wrap:
        sys.stdout = LocalizingStream(old_out)
        sys.stderr = LocalizingStream(old_err)
    try:
        rc = args.func(args)
        if wrap:
            sys.stdout.flush()
            sys.stderr.flush()
        return rc
    finally:
        if wrap:
            sys.stdout = old_out
            sys.stderr = old_err


if __name__ == "__main__":
    sys.exit(main())
