#!/usr/bin/env python3
"""ACH Sync core: RetroAchievements cache builder and unlock uploader.

This is the engine used by the ACH Sync desktop application. It prepares the
files of a Retro Online ra_cache folder on the PC and uploads unlocks earned
offline the next time the console's SD card is accessible (MTP or card reader).

Commands:
  login   Exchange your RA username+password once for a Connect API token and
          write ra_account.txt next to the cache folder. The password is read
          hidden and never stored; only the returned token is saved.
  status  Show cached games, pending uploads and local unlocks.
  seed    Download login/achievement-set/session cache for game hashes
          (from --game HASH, repeated, or from recent game loads in the log).
  upload  Upload pending award requests and local unlocks.
  sync    upload + refresh every cached game's definitions and session.
  reset   Clear local unlocks/progress and write an empty cached session for a
          game (local testing/replay only; the RA account is not changed).

Credentials are read from ra_account.txt (usuario=/token=, or two plain lines)
or from [retroachievements] in config.ini. Next to the cache folder
(<dir>/../ra_account.txt and <dir>/../config.ini) are checked by default.
The token is never printed.

Note: the Connect API (dorequest.php) needs the Connect API token returned by
the password login, not the Web API Key shown on the website. Use `login` once
on the PC to obtain it.
"""
from __future__ import annotations

import argparse
import configparser
import getpass
import hashlib
import http.client
import json
import os
import re
import ssl
import sys
import time
import urllib.error
import urllib.parse
from pathlib import Path

API_HOST = "retroachievements.org"
API_PATH = "/dorequest.php"
USER_AGENT = "ACH-Sync/1.0.0 (desktop) rcheevos/12.5"
RCHEEVOS_VERSION = "12.5"
HASH_RE = re.compile(r"^[0-9a-fA-F]{32}$")
LOG_HASH_RE = re.compile(r"hash=([0-9a-fA-F]{32})")
SESSION_FILE_RE = re.compile(r"^(sets|session)_([0-9a-fA-F]{32})\.json$")
UNLOCKS_FILE_RE = re.compile(r"^unlocks_([0-9a-fA-F]{32})\.txt$")


class SyncError(RuntimeError):
    pass


# ---------------------------------------------------------------------------
# Credentials


def _parse_account_text(text: str):
    user = token = ""
    plain = []
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith("#") or line.startswith(";"):
            continue
        key = value = None
        for sep in ("=", ":"):
            if sep in line:
                key, value = line.split(sep, 1)
                break
        if key is not None:
            k = key.strip().lower()
            v = value.strip()
            if k in ("usuario", "username", "user", "usuario_ra"):
                user = v
            elif k in ("token", "api_key", "apikey", "key", "clave"):
                token = v
        else:
            plain.append(line)
    if not user and len(plain) >= 2:
        user, token = plain[0], plain[1]
    if user and token:
        return user, token
    return None


def _parse_config(path: Path):
    cfg = configparser.ConfigParser(interpolation=None)
    try:
        cfg.read(path, encoding="utf-8-sig")
    except (OSError, configparser.Error):
        return None
    if not cfg.has_section("retroachievements"):
        return None
    sec = cfg["retroachievements"]
    user = (sec.get("username") or "").strip()
    token = (sec.get("token") or "").strip()
    if user and token:
        return user, token
    return None


def load_credential_candidates(cache_dir: Path, account_path: Path | None = None):
    pairs = []
    seen = set()

    def add(pair, source):
        if not pair:
            return
        u, t = pair
        if not u or not t or (u, t) in seen:
            return
        seen.add((u, t))
        pairs.append((u, t, source))

    candidates = []
    if account_path is not None:
        candidates.append((account_path, "account"))
    else:
        base = cache_dir.parent
        for name, kind in (
            ("ra_account.txt", "account"),
            ("config.ini", "config"),
        ):
            candidates.append((base / name, kind))
        script_dir = Path(__file__).resolve().parent
        candidates.append((script_dir / "ra_account.txt", "account"))
        candidates.append((cache_dir / "ra_account.txt", "account"))

    for path, kind in candidates:
        try:
            if not path.is_file():
                continue
            if kind == "config":
                add(_parse_config(path), f"config:{path.name}")
            else:
                add(_parse_account_text(path.read_text(encoding="utf-8-sig")), f"account:{path.name}")
        except OSError:
            continue
    return pairs


# ---------------------------------------------------------------------------
# API


class RetroAchievementsAPI:
    def __init__(self, cache_dir: Path, account_path: Path | None):
        self.cache_dir = cache_dir
        self.account_path = account_path
        self.username = ""
        self.token = ""
        self.source = ""

    def _raw_post(self, pairs):
        body = urllib.parse.urlencode(pairs)
        conn = http.client.HTTPSConnection(
            API_HOST, 443, timeout=25, context=ssl.create_default_context()
        )
        try:
            conn.request(
                "POST",
                API_PATH,
                body,
                {
                    "Content-Type": "application/x-www-form-urlencoded",
                    "User-Agent": USER_AGENT,
                    "Accept": "application/json",
                    "Connection": "close",
                },
            )
            resp = conn.getresponse()
            data = resp.read()
            return resp.status, data
        except (OSError, http.client.HTTPException) as exc:
            raise SyncError(f"No se pudo conectar con RetroAchievements: {exc}") from exc
        finally:
            conn.close()

    def call(self, params, retry_rate_limit=True):
        pairs = list(params) if isinstance(params, (list, tuple)) else list(params.items())
        attempts = 3 if retry_rate_limit else 1
        status, data, obj = 0, b"", None
        for attempt in range(attempts):
            status, data = self._raw_post(pairs)
            try:
                obj = json.loads(data.decode("utf-8", "replace"))
            except json.JSONDecodeError:
                obj = None
            if retry_rate_limit and status in (429, 502, 503, 504) and attempt + 1 < attempts:
                wait = 4 * (attempt + 1)
                print(f"RetroAchievements ocupado (HTTP {status}); reintentando en {wait} s...")
                time.sleep(wait)
                continue
            break
        return status, data, obj

    def login(self, quiet: bool = False):
        candidates = load_credential_candidates(self.cache_dir, self.account_path)
        if not candidates:
            raise SyncError(
                "No encuentro credenciales. Crea ra_account.txt (usuario=... / token=...) "
                "junto a la carpeta ra_cache o dentro de ella."
            )
        last_error = "credenciales rechazadas"
        any_bad_credentials = False
        for user, token, source in candidates:
            status, data, obj = self.call([("r", "login2"), ("u", user), ("t", token)])
            if status == 200 and isinstance(obj, dict) and obj.get("Success") is True:
                self.username = user
                self.token = token
                self.source = source
                self.write_bytes("login.json", data)
                if not quiet:
                    print(
                        f"Sesion iniciada como {obj.get('User') or user} "
                        f"(fuente: {source}, puntos={obj.get('Score', '?')} "
                        f"softcore={obj.get('SoftcoreScore', '?')})"
                    )
                return obj
            if isinstance(obj, dict):
                last_error = str(obj.get("Error") or f"HTTP {status}")
                if obj.get("Code") == "invalid_credentials" or status in (401, 403):
                    any_bad_credentials = True
            else:
                last_error = f"HTTP {status}"
        if any_bad_credentials:
            raise SyncError(
                f"RetroAchievements rechazo las credenciales ({last_error}). "
                "Comprueba usuario y Connect API token en ra_account.txt; puedes obtenerlo "
                "con Configurar cuenta o el comando login."
            )
        raise SyncError(f"Login fallido: {last_error}")

    # -- cache helpers -----------------------------------------------------

    def _path(self, name: str) -> Path:
        return self.cache_dir / name

    def write_bytes(self, name: str, data: bytes):
        target = self._path(name)
        tmp = target.with_name(target.name + ".tmp")
        tmp.write_bytes(data)
        os.replace(tmp, target)

    def read_bytes(self, name: str):
        try:
            return self._path(name).read_bytes()
        except OSError:
            return None

    def remove(self, name: str):
        try:
            self._path(name).unlink()
        except FileNotFoundError:
            pass

    # -- game cache --------------------------------------------------------

    def fetch_sets(self, game_hash: str, save: bool = True):
        status, data, obj = self.call(
            [("r", "achievementsets"), ("u", self.username), ("t", self.token), ("m", game_hash)]
        )
        if status != 200 or not isinstance(obj, dict) or obj.get("Success") is not True:
            error = obj.get("Error") if isinstance(obj, dict) else f"HTTP {status}"
            raise SyncError(f"achievementsets fallo para {game_hash}: {error}")
        gid = _as_int(obj.get("GameId"))
        if gid <= 0:
            raise SyncError(f"RetroAchievements no reconocio el hash {game_hash}")
        if save:
            self.write_bytes(f"sets_{game_hash}.json", data)
        return obj, gid

    def fetch_session(self, game_hash: str, game_id: int, hardcore: bool = False, save: bool = True):
        pairs = [
            ("r", "startsession"),
            ("u", self.username),
            ("t", self.token),
            ("g", str(game_id)),
            ("h", "1" if hardcore else "0"),
            ("m", game_hash),
            ("l", RCHEEVOS_VERSION),
        ]
        status, data, obj = self.call(pairs)
        if status != 200 or not isinstance(obj, dict) or obj.get("Success") is not True:
            error = obj.get("Error") if isinstance(obj, dict) else f"HTTP {status}"
            raise SyncError(f"startsession fallo para {game_hash}: {error}")
        if save:
            self.write_bytes(f"session_{game_hash}.json", data)
        return obj, data

    def seed_game(self, game_hash: str):
        game_hash = game_hash.lower()
        sets_obj, gid = self.fetch_sets(game_hash)
        session_obj, _ = self.fetch_session(game_hash, gid)
        info = sets_info(sets_obj)
        unlocked, unlocked_hc = session_unlocked(session_obj)
        print(
            f"  cache listo: {info['title'] or '(sin titulo)'} [{game_hash}] "
            f"GameId={gid} logros={info['achievements']} sets={info['sets']} "
            f"desbloqueados={len(unlocked)} hardcore={len(unlocked_hc)}"
        )
        return gid

    # -- pending / local unlocks ------------------------------------------

    def pending_lines(self):
        raw = self.read_bytes("pending.txt")
        if not raw:
            return []
        text = raw.decode("utf-8", "replace")
        return [ln.strip() for ln in text.splitlines() if ln.strip()]

    def write_pending(self, lines):
        if not lines:
            self.remove("pending.txt")
            return
        self.write_bytes("pending.txt", ("\n".join(lines) + "\n").encode("utf-8"))

    def upload_one(self, pairs):
        fixed = []
        for key, value in pairs:
            if key == "u":
                value = self.username
            elif key == "t":
                value = self.token
            fixed.append((key, value))
        status, data, obj = self.call(fixed)
        if status in (401, 403) or (
            isinstance(obj, dict) and obj.get("Code") == "invalid_credentials"
        ):
            raise SyncError(
                "RetroAchievements rechazo las credenciales al subir un logro "
                f"({(obj or {}).get('Error', status)})."
            )
        if status == 200 and isinstance(obj, dict):
            if obj.get("Success") is True:
                return True, ""
            err = str(obj.get("Error") or "")
            if err.startswith("User already has"):
                return True, ""
            return False, err or f"HTTP {status}"
        return False, f"HTTP {status}"

    def upload_pending(self):
        lines = self.pending_lines()
        if not lines:
            return 0, []
        remaining = []
        uploaded = 0
        hashes = set()
        failed_reason = ""
        for line in lines:
            pairs = urllib.parse.parse_qsl(line, keep_blank_values=True)
            params = dict(pairs)
            if params.get("r") != "awardachievement":
                remaining.append(line)
                continue
            ok, err = self.upload_one(pairs)
            if ok:
                uploaded += 1
                h = params.get("m", "")
                if h:
                    hashes.add(h.lower())
                print(f"  pendiente subido: logro {params.get('a', '?')} (hash {h or '?'})")
            else:
                failed_reason = err
                remaining.append(line)
        if uploaded:
            self.write_pending(remaining)
        if remaining and failed_reason:
            print(f"  quedan {len(remaining)} pendientes sin subir: {failed_reason}")
        return uploaded, sorted(hashes)

    def upload_local_unlocks(self, game_hash: str, session_obj):
        unlocks = parse_local_unlocks(self.cache_dir / f"unlocks_{game_hash}.txt")
        if not unlocks:
            return 0, False
        unlocked, unlocked_hc = session_unlocked(session_obj)
        uploaded = 0
        changed = False
        for ach_id, hardcore, when in unlocks:
            if _already_unlocked(ach_id, hardcore, unlocked, unlocked_hc):
                continue
            if not self._award_local(game_hash, ach_id, hardcore, when):
                continue
            uploaded += 1
            changed = True
            print(f"  logro local subido: {ach_id} (hash {game_hash}, hardcore={hardcore})")
        return uploaded, changed

    def _award_local(self, game_hash: str, ach_id: int, hardcore: bool, when: int):
        hflag = 1 if hardcore else 0
        now = int(time.time())
        offset = max(0, now - when) if when > 0 else 0
        sig = f"{ach_id}{self.username}{hflag}"
        pairs = [
            ("r", "awardachievement"),
            ("u", self.username),
            ("t", self.token),
            ("a", str(ach_id)),
            ("h", str(hflag)),
            ("m", game_hash),
        ]
        if offset > 0:
            pairs.append(("o", str(offset)))
            sig += f"{ach_id}{offset}"
        pairs.append(("v", hashlib.md5(sig.encode("utf-8")).hexdigest()))
        ok, err = self.upload_one(pairs)
        if not ok:
            print(f"  ERROR al subir logro local {ach_id}: {err}")
        return ok


# ---------------------------------------------------------------------------
# Helpers


def _as_int(value, default=0):
    try:
        return int(value)
    except (TypeError, ValueError):
        return default


def sets_info(obj) -> dict:
    sets = obj.get("Sets") or obj.get("AchievementSets") or []
    count = 0
    for item in sets:
        if isinstance(item, dict):
            achs = item.get("Achievements") or []
            if isinstance(achs, list):
                count += len(achs)
    return {
        "title": str(obj.get("Title") or obj.get("GameTitle") or ""),
        "game_id": _as_int(obj.get("GameId")),
        "console_id": _as_int(obj.get("ConsoleId")),
        "sets": len(sets) if isinstance(sets, list) else 0,
        "achievements": count,
    }


def _unlock_ids(items):
    ids = set()
    if isinstance(items, list):
        for item in items:
            if isinstance(item, dict):
                aid = _as_int(item.get("ID"))
                # IDs >= 101000001 are RetroAchievements server notices
                # ("Warning: Unknown Emulator"), not real achievements.
                if aid and aid < 101000001:
                    ids.add(aid)
    return ids


def session_unlocked(obj):
    return _unlock_ids(obj.get("Unlocks")), _unlock_ids(obj.get("HardcoreUnlocks"))


def _already_unlocked(ach_id, hardcore, unlocked, unlocked_hc):
    if hardcore:
        return ach_id in unlocked_hc
    return ach_id in unlocked or ach_id in unlocked_hc


def parse_local_unlocks(path: Path):
    result = []
    try:
        text = path.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return result
    for raw in text.splitlines():
        parts = raw.strip().split("|")
        if len(parts) < 3:
            continue
        try:
            aid = int(parts[0])
            hc = bool(int(parts[1]))
            when = int(parts[2])
        except ValueError:
            continue
        if aid > 0 and aid < 101000001:
            result.append((aid, hc, when))
    return result


def cached_hashes(cache_dir: Path):
    hashes = set()
    try:
        names = [p.name for p in cache_dir.iterdir() if p.is_file()]
    except OSError:
        return hashes
    for name in names:
        m = SESSION_FILE_RE.match(name) or UNLOCKS_FILE_RE.match(name)
        if m:
            hashes.add(m.group(m.lastindex).lower())
    return hashes


def pending_hashes(lines):
    hashes = set()
    for line in lines:
        try:
            params = dict(urllib.parse.parse_qsl(line, keep_blank_values=True))
        except ValueError:
            continue
        h = params.get("m", "")
        if HASH_RE.match(h or ""):
            hashes.add(h.lower())
    return hashes


def hashes_from_log(log_path: Path, last_n: int):
    try:
        text = log_path.read_text(encoding="utf-8", errors="replace")
    except OSError as exc:
        raise SyncError(f"No puedo leer el registro {log_path}: {exc}") from exc
    seen = []
    for match in LOG_HASH_RE.finditer(text):
        h = match.group(1).lower()
        if h in seen:
            seen.remove(h)
        seen.append(h)
    if not seen:
        raise SyncError(f"No hay hashes de juegos en {log_path}")
    return list(reversed(seen[-last_n:])) if last_n > 0 else seen[-last_n:]


# ---------------------------------------------------------------------------
# Commands


def password_login_to_account(api: RetroAchievementsAPI, user: str, password: str,
                              out_path=None):
    """Exchanges username+password for a Connect API token and writes ra_account.txt."""
    user = (user or "").strip()
    if not user:
        raise SyncError("Falta el usuario de RetroAchievements.")
    if not password:
        raise SyncError("Contrasena vacia; no se ha hecho nada.")
    status, data, obj = api.call([("r", "login2"), ("u", user), ("p", password)])
    if status != 200 or not isinstance(obj, dict) or obj.get("Success") is not True:
        error = obj.get("Error") if isinstance(obj, dict) else f"HTTP {status}"
        raise SyncError(f"RetroAchievements rechazo usuario/contrasena: {error}")
    token = str(obj.get("Token") or "")
    if not token:
        raise SyncError("La respuesta de login no trae token de conexion.")
    login_user = str(obj.get("User") or user)
    target = Path(out_path).expanduser().resolve() if out_path else (api.cache_dir.parent / "ra_account.txt")
    target.parent.mkdir(parents=True, exist_ok=True)
    tmp = target.with_name(target.name + ".tmp")
    tmp.write_text(f"usuario={login_user}\ntoken={token}\n", encoding="utf-8")
    os.replace(tmp, target)
    return login_user, target


def cmd_login(api: RetroAchievementsAPI, args):
    """Exchange username+password for a Connect API token (written to disk)."""
    user = (args.username or "").strip()
    if not user:
        for cand_user, _, _ in load_credential_candidates(api.cache_dir, api.account_path):
            user = cand_user
            break
    if not user:
        user = input("Usuario de RetroAchievements: ").strip()
    if not user:
        raise SyncError("Falta el usuario de RetroAchievements.")
    password = getpass.getpass("Contrasena de RetroAchievements (no se muestra): ")
    login_user, target = password_login_to_account(api, user, password, args.out)
    print(
        f"Token de conexion obtenido para {login_user} ({len(target.read_text(encoding='utf-8').splitlines()[1]) - 6} caracteres) "
        f"y guardado en {target}"
    )
    print("No hace falta pegar el token aqui; el programa lo lee de ese archivo.")


def cmd_status(api: RetroAchievementsAPI, args):
    cache_dir = api.cache_dir
    hashes = cached_hashes(cache_dir)
    pending = api.pending_lines()
    print(f"Carpeta de cache: {cache_dir}")
    if not cache_dir.is_dir():
        print("  (la carpeta no existe todavia)")
    if not hashes and not pending and not (cache_dir / "login.json").exists():
        print("  cache vacia")
    if (cache_dir / "login.json").exists():
        print("  login.json presente")
    for h in sorted(hashes):
        title = ""
        count = 0
        sets_path = cache_dir / f"sets_{h}.json"
        if sets_path.exists():
            try:
                info = sets_info(json.loads(sets_path.read_text(encoding="utf-8", errors="replace")))
                title = info["title"]
                count = info["achievements"]
            except (OSError, json.JSONDecodeError):
                pass
        unlocked_ids = set()
        hc_ids = set()
        session_path = cache_dir / f"session_{h}.json"
        if session_path.exists():
            try:
                unlocked_ids, hc_ids = session_unlocked(
                    json.loads(session_path.read_text(encoding="utf-8", errors="replace"))
                )
            except (OSError, json.JSONDecodeError):
                pass
        local = parse_local_unlocks(cache_dir / f"unlocks_{h}.txt")
        local_missing = sum(
            1 for aid, hc_flag, _ in local if not _already_unlocked(aid, hc_flag, unlocked_ids, hc_ids)
        )
        print(
            f"  {h}  {title or '(sin titulo)'}  logros={count}  "
            f"servidor={len(unlocked_ids)}/{len(hc_ids)}hc  "
            f"locales={len(local)} sin_subir={local_missing}"
        )
    print(f"Pendientes de subida: {len(pending)}")
    for line in pending:
        groups = dict(urllib.parse.parse_qsl(line, keep_blank_values=True))
        print(
            f"  logro {groups.get('a', '?')} hash {groups.get('m', '?')} "
            f"hardcore={groups.get('h', '?')}"
        )


def cmd_seed(api: RetroAchievementsAPI, args):
    hashes = []
    for h in args.game or []:
        if not HASH_RE.match(h):
            raise SyncError(f"Hash no valido: {h}")
        hashes.append(h.lower())
    if args.log:
        hashes.extend(hashes_from_log(Path(args.log), args.last))
    if not hashes and (api.cache_dir.parent / "retro-online.log").exists():
        hashes.extend(hashes_from_log(api.cache_dir.parent / "retro-online.log", args.last))
    # unique preserving order
    ordered = []
    for h in hashes:
        if h not in ordered:
            ordered.append(h)
    if not ordered:
        raise SyncError("Indica --game HASH o --log RUTA")
    api.login()
    for h in ordered:
        api.seed_game(h)


def wait_session_local(api, game_hash, game_id, initial=None, tries=6, delay=1.5):
    """Fetch startsession until every local unlock is reflected (server may lag)."""
    local = parse_local_unlocks(api.cache_dir / f"unlocks_{game_hash}.txt")
    session_obj = initial
    for attempt in range(tries):
        if session_obj is None:
            session_obj, _ = api.fetch_session(game_hash, game_id)
        unlocked, unlocked_hc = session_unlocked(session_obj)
        if all(_already_unlocked(aid, hc, unlocked, unlocked_hc) for aid, hc, _ in local):
            return session_obj
        if attempt + 1 < tries:
            time.sleep(delay)
            session_obj = None
    return session_obj


def cmd_upload(api: RetroAchievementsAPI, args):
    api.login()
    uploaded, hashes = api.upload_pending()
    print(f"Pendientes subidos: {uploaded}")
    if uploaded:
        time.sleep(2.0)
    local_extra = 0
    for h in hashes:
        # If there is a cached game, refresh its session now that unlocks are in.
        sets_path = api.cache_dir / f"sets_{h}.json"
        if sets_path.exists():
            try:
                obj = json.loads(sets_path.read_text(encoding="utf-8", errors="replace"))
                gid = _as_int(obj.get("GameId"))
            except (OSError, json.JSONDecodeError):
                gid = 0
            if gid > 0:
                session_obj, _ = api.fetch_session(h, gid)
                session_obj = wait_session_local(api, h, gid, initial=session_obj)
                extra, changed = api.upload_local_unlocks(h, session_obj)
                local_extra += extra
                if changed:
                    wait_session_local(api, h, gid)
        else:
            try:
                api.seed_game(h)
            except SyncError as exc:
                print(f"  aviso: {exc}")
    if uploaded or local_extra:
        api.login(quiet=True)


def _local_unlocks_need_sync(cache_dir: Path, game_hash: str) -> bool:
    """True when unlocks_<hash>.txt has items not yet in the cached server session."""
    local = parse_local_unlocks(cache_dir / f"unlocks_{game_hash}.txt")
    if not local:
        return False
    unlocked = set()
    unlocked_hc = set()
    session_path = cache_dir / f"session_{game_hash}.json"
    try:
        session_obj = json.loads(session_path.read_text(encoding="utf-8", errors="replace"))
        unlocked, unlocked_hc = session_unlocked(session_obj)
    except (OSError, json.JSONDecodeError):
        pass
    # A server unlock (softcore or hardcore) already reflects this achievement
    # in the account; do not keep re-awarding it just because the local flag was
    # hardcore (softcore awards are not upgraded by replaying the request).
    return any(ach_id not in unlocked and ach_id not in unlocked_hc for ach_id, _, _ in local)


def cmd_sync(api: RetroAchievementsAPI, args):
    cache_dir = api.cache_dir
    all_hashes = cached_hashes(cache_dir)
    pending_before = api.pending_lines()
    pending_set = pending_hashes(pending_before)
    refresh_all = bool(getattr(args, "all", False))
    # Only touch games that actually have local unlocks outstanding or pending
    # awards; cached games with nothing to upload are skipped (no API calls).
    hashes = set(pending_set)
    for h in all_hashes:
        if HASH_RE.match(h) and _local_unlocks_need_sync(cache_dir, h):
            hashes.add(h)
    if refresh_all:
        hashes |= {h for h in all_hashes if HASH_RE.match(h)}
    if not hashes:
        if all_hashes:
            print(f"Juegos en cache: {len(all_hashes)}; omitidos sin desbloqueos pendientes: {len(all_hashes)}")
        print("No hay desbloqueos locales ni pendientes que sincronizar.")
        return
    skipped = len({h for h in all_hashes if HASH_RE.match(h)} - hashes)
    print(f"Juegos con desbloqueos a sincronizar: {len(hashes)}; omitidos sin desbloqueos pendientes: {skipped}")
    api.login()
    uploaded, uploaded_hashes = api.upload_pending()
    print(f"Pendientes subidos: {uploaded}")
    if uploaded:
        time.sleep(2.0)
    hashes |= pending_hashes(api.pending_lines()) | set(uploaded_hashes)
    local_extra = 0
    for h in sorted(hashes):
        if not HASH_RE.match(h):
            continue
        print(f"Sincronizando {h}...")
        try:
            sets_path = cache_dir / f"sets_{h}.json"
            sets_obj = None
            gid = 0
            if sets_path.exists():
                try:
                    sets_obj = json.loads(sets_path.read_text(encoding="utf-8", errors="replace"))
                    gid = _as_int(sets_obj.get("GameId"))
                except (OSError, json.JSONDecodeError):
                    sets_obj = None
                    gid = 0
            if not sets_obj or gid <= 0:
                sets_obj, gid = api.fetch_sets(h)
            info = sets_info(sets_obj)
            session_obj, _ = api.fetch_session(h, gid)
            if h in uploaded_hashes:
                session_obj = wait_session_local(api, h, gid, initial=session_obj)
            extra, changed = api.upload_local_unlocks(h, session_obj)
            local_extra += extra
            if changed:
                session_obj = wait_session_local(api, h, gid)
            unlocked, unlocked_hc = session_unlocked(session_obj)
            print(
                f"  {info['title'] or '(sin titulo)'} [{h}] logros={info['achievements']} "
                f"desbloqueados={len(unlocked)} hardcore={len(unlocked_hc)}"
            )
        except SyncError as exc:
            print(f"  aviso: {exc}")
    if uploaded or local_extra:
        api.login(quiet=True)
    print(f"Logros locales subidos: {local_extra}")


def _resolve_game_hash(api: RetroAchievementsAPI, requested):
    if requested:
        if not HASH_RE.match(requested):
            raise SyncError(f"Hash no valido: {requested}")
        return requested.lower()
    log_path = api.cache_dir.parent / "retro-online.log"
    hashes = hashes_from_log(log_path, 1)
    if not hashes:
        raise SyncError("No hay hash en el registro; indica --game HASH")
    return hashes[0]


def cmd_reset(api: RetroAchievementsAPI, args):
    game_hash = _resolve_game_hash(api, args.game)
    if not (api.cache_dir / f"sets_{game_hash}.json").exists():
        raise SyncError(f"No hay cache para el juego {game_hash}")
    api.remove(f"unlocks_{game_hash}.txt")
    api.remove(f"progress_{game_hash}.bin")
    blank = {
        "Success": True,
        "Unlocks": [],
        "HardcoreUnlocks": [],
        "ServerNow": int(time.time()),
    }
    api.write_bytes(f"session_{game_hash}.json", json.dumps(blank, separators=(",", ":")).encode("utf-8"))

    lines = api.pending_lines()
    remaining = []
    removed = 0
    for line in lines:
        try:
            params = dict(urllib.parse.parse_qsl(line, keep_blank_values=True))
        except ValueError:
            remaining.append(line)
            continue
        if (params.get("m") or "").lower() == game_hash:
            removed += 1
        else:
            remaining.append(line)
    if removed:
        api.write_pending(remaining)
    print(
        f"Cache local reiniciada para {game_hash}: sin desbloqueos locales, "
        f"sesion vacia escrita, {removed} pendientes descartados."
    )
    print("La cuenta de RetroAchievements no se ha tocado; para rejugarlos en la cuenta, resetea el juego en la web de RA.")
    print("En la consola, vuelve a cargar el juego (o reinicia Retro Online) para aplicar la cache.")


# ---------------------------------------------------------------------------
# Entry point


def main(argv=None):
    parser = argparse.ArgumentParser(
        description="Sincronizacion offline de RetroAchievements para Retro Online"
    )
    parser.add_argument(
        "--dir",
        default=os.environ.get("RA_CACHE_DIR", "ra_cache"),
        help="Carpeta ra_cache (por defecto: RA_CACHE_DIR o ./ra_cache)",
    )
    parser.add_argument(
        "--account",
        default=None,
        help="Archivo ra_account.txt a usar en lugar de buscarlo junto a ra_cache",
    )
    sub = parser.add_subparsers(dest="command", required=True)

    sub.add_parser("status", help="Mostrar estado de la cache sin conectarse")

    p_login = sub.add_parser(
        "login", help="Obtener el Connect API token con usuario+contrasena (una vez)"
    )
    p_login.add_argument("--username", default=None, help="Usuario de RetroAchievements")
    p_login.add_argument(
        "--out", default=None, help="Archivo ra_account.txt de salida (por defecto junto a ra_cache)"
    )

    p_seed = sub.add_parser("seed", help="Descargar cache de uno o varios juegos")
    p_seed.add_argument("--game", action="append", help="Hash de ROM (32 hex); repetible")
    p_seed.add_argument(
        "--log", default=None, help="Registro de Retro Online del que sacar los ultimos hashes"
    )
    p_seed.add_argument(
        "--last", type=int, default=1, help="Cuantos hashes recientes usar con --log (por defecto 1)"
    )

    sub.add_parser("upload", help="Subir pendientes y logros locales")
    p_sync = sub.add_parser("sync", help="Subir logros pendientes y refrescar solo los juegos afectados")
    p_sync.add_argument("--all", action="store_true",
                        help="Revisar todos los juegos de la cache aunque no tengan desbloqueos")

    p_reset = sub.add_parser("reset", help="Reiniciar la cache local de un juego (sin tocar la cuenta RA)")
    p_reset.add_argument("--game", default=None, help="Hash de ROM; si se omite, usa el ultimo del registro")
    p_reset.add_argument("--last", type=int, default=1, help="No usado; se mantiene por simetria")

    args = parser.parse_args(argv)
    cache_dir = Path(args.dir).expanduser().resolve()
    account_path = Path(args.account).expanduser().resolve() if args.account else None
    if args.command != "status":
        cache_dir.mkdir(parents=True, exist_ok=True)
    api = RetroAchievementsAPI(cache_dir, account_path)
    try:
        if args.command == "login":
            cmd_login(api, args)
        elif args.command == "status":
            cmd_status(api, args)
        elif args.command == "seed":
            cmd_seed(api, args)
        elif args.command == "upload":
            cmd_upload(api, args)
        elif args.command == "sync":
            cmd_sync(api, args)
        elif args.command == "reset":
            cmd_reset(api, args)
    except SyncError as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
