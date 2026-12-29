#!/usr/bin/env python3
"""Scraper de caratulas para Retro Online.

Lee las ROMs de <sd>/roms/<sistema>, busca su caratula en el repositorio de
thumbnails de libretro (GitHub: libretro-thumbnails) y guarda un PNG optimizado
en <sd>/switch/retro-online/covers/<sistema>/<nombre-de-la-rom>.png, que es
donde Retro Online las busca (asi dos juegos con el mismo nombre en sistemas
distintos pueden tener caratulas distintas). La app sigue aceptando
covers/<nombre-de-la-rom>.png como respaldo de versiones anteriores.

Uso (desde Windows, con Python 3 y Pillow instalados):
    python tools\\scrape_covers.py
    python tools\\scrape_covers.py --force                # vuelve a descargar todo
    python tools\\scrape_covers.py --prefer snap          # capturas de juego en vez de caratulas
    python tools\\scrape_covers.py --roms-dir "D:\\roms" --covers-dir "D:\\switch\\retro-online\\covers"
    python tools\\scrape_covers.py --dry-run              # solo empareja y muestra el informe

Dependencias: Pillow (python -m pip install --user pillow). El resto es biblioteca estandar.
"""
from __future__ import annotations

import argparse
import concurrent.futures
import difflib
import io
import json
import re
import shutil
import sys
import time
import unicodedata
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path
from typing import Dict, List, Optional, Tuple

try:
    from PIL import Image
except ImportError:  # pragma: no cover
    print("ERROR: falta Pillow. Instalalo con:  python -m pip install --user pillow", file=sys.stderr)
    sys.exit(2)

ROM_EXTENSIONS = {".gb", ".gbc", ".dmg", ".nes", ".unf", ".sfc", ".smc", ".fig", ".swc", ".gba",
                  ".md", ".gen", ".smd", ".bin", ".vb", ".vboy", ".n64", ".z64", ".v64",
                  ".sms", ".gg", ".cue", ".chd", ".iso", ".mds", ".ccd", ".m3u", ".mgw", ".min"}
SNES_SUFFIXES = {".sfc", ".smc", ".fig", ".swc"}
# Extensiones aceptadas por sistema (las mismas que escanea la app).
SYSTEM_EXTENSIONS = {
    "gb": {".gb", ".dmg"},
    "gbc": {".gbc"},
    "nes": {".nes", ".unf"},
    "snes": {".sfc", ".smc", ".fig", ".swc"},
    "gba": {".gba"},
    "md": {".md", ".gen", ".smd", ".bin"},
    "vb": {".vb", ".vboy"},
    "n64": {".n64", ".z64", ".v64"},
    "sms": {".sms"},
    "gg": {".gg"},
    "sat": {".cue", ".chd", ".iso", ".mds", ".ccd", ".m3u"},
    "gw": {".mgw"},
    "pmini": {".min"},
}
SYSTEM_FOLDERS = {
    "gb": ["gb"],
    "gbc": ["gbc"],
    "nes": ["nes"],
    "snes": ["snes"],
    "gba": ["gba"],
    "md": ["megadrive", "genesis", "md"],
    "vb": ["vb", "virtualboy"],
    "n64": ["n64"],
    "sms": ["sms", "mastersystem"],
    "gg": ["gg", "gamegear"],
    "sat": ["saturn"],
    "gw": ["gw", "gameandwatch"],
    "pmini": ["pokemini", "min"],
}

# Titulos en ingles (traducciones fan / nombres occidentales) cuyo listado de
# libretro-thumbnails usa el titulo japones original. Clave: nombre de la ROM sin
# etiquetas [...]; valor: nombre exacto (sin .png) en el repositorio de thumbnails.
ALIASES = {
    # Game Boy
    "Castle of Ayakashi": "Ayakashi no Shiro (Japan)",
    "Frog for Whom the Bell Tolls, The": "Kaeru no Tame ni Kane wa Naru (Japan)",
    "Glory of Heracles, The - Snap Story": "Heracles no Eikou - Ugokidashita Kamigami (Japan)",
    "Little Master - Legend of Richban": "Little Master - Raikuban no Densetsu (Japan)",
    "Oni Chronicles - Genesis": "Kinin Koumaroku Oni (Japan)",
    "Samurai Lord Musashi, The": "Karakuri Kengou Den Musashi Lord (Japan)",
    "Super Robot Wars": "Super Robot Taisen (Japan)",
    "Wizardry Gaiden - Suffering of the Queen": "Wizardry Gaiden 1 - Joou no Junan (Japan) [T-En by Tangyi_Chang]",
    "Wizardry Gaiden II - Curse of the Ancient Emperor": "Wizardry Gaiden II - Kodai Koutei no Noroi (Japan)",
    "Wizardry Gaiden III - Scripture of the Dark": "Wizardry Gaiden III - Yami no Seiten (Japan)",
    # Game Boy Color
    "Arle's Adventure - Magical Jewels": "Arle no Bouken - Mahou no Jewel (Japan) (SGB Enhanced) (GB Compatible)",
    "Fishing King Adventure - Kite's Adventure": "Nushi Tsuri Adventure - Kite no Bouken (Japan) (Rumble Version)",
    "Mobile Monsters Telefang - Power Version": "Keitai Denjuu Telefang - Power Version (Japan) (GB Compatible)",
    "Mobile Monsters Telefang - Speed Version": "Keitai Denjuu Telefang - Speed Version (Japan) (GB Compatible)",
    "Network Adventure Bugsite - Alpha Version": "Network Boukenki Bugsite - Alpha Version (Japan)",
    "Network Adventure Bugsite - Beta Version": "Network Boukenki Bugsite - Beta Version (Japan)",
    "Sakura Wars GB - Go Forth, Young Cadet!": "Sakura Taisen GB - Geki Hana Gumi Nyuutai! (Japan)",
    "Sylvanian Families - The Fairyland Pendant": "Sylvanian Families - Otogi no Kuni no Pendant (Japan) (SGB Enhanced) (GB Compatible)",
    "Wizardry Empire - The Staff of Resurrection": "Wizardry Empire - Fukkatsu no Tsue (Japan)",
    "Wizardry II - Legacy of Llylgamyn": "Wizardry II - Llylgamyn no Isan (Japan) (En,Ja)",
    "Wizardry III - Knight of Diamonds": "Wizardry III - Diamond no Kishi (Japan) (En,Ja)",
    # NES
    "Legend of Zelda, The II - The Adventure of Link": "Zelda II - The Adventure of Link (USA)",
    # SNES (nombres abreviados, en espanol o con otro titulo comercial)
    "Addams3": "Addams Family Values (USA) (En,Fr,De)",
    "Aero the Acro-Bat 1": "Aero the Acro-Bat (USA)",
    "Alien vs Predator U ESP IPS": "Alien vs Predator (USA)",
    "Bomberman 1": "Super Bomberman (USA)",
    "Bomberman 2": "Super Bomberman 2 (USA)",
    "Bomberman 3": "Super Bomberman 3 (USA)",
    "DKC1": "Donkey Kong Country (USA)",
    "DKC3": "Donkey Kong Country 3 - Dixie Kong's Double Trouble! (USA) (En,Fr)",
    "Donkey Kong Country 2": "Donkey Kong Country 2 - Diddy's Kong Quest (USA) (En,Fr)",
    "Gradius 3": "Gradius III (USA)",
    "Mortal Kombat 1": "Mortal Kombat (USA)",
    "Mortal Kombat 2": "Mortal Kombat II (USA)",
    "Super Mario RPG esp": "Super Mario RPG - Legend of the Seven Stars (USA)",
    "UMK3": "Ultimate Mortal Kombat 3 (USA)",
    "Asterix & Obelix": "Asterix _ Obelix (Europe) (En,Fr,De,Es)",
    "Battletoads & Double Dragon - The Ultimate Team": "Battletoads-Double Dragon (USA)",
    "Captain Tsubasa 5": "Captain Tsubasa V - Hasha no Shougou Campione (Japan)",
    "Captain Tsubasa III": "Captain Tsubasa III - Koutei no Chousen (Japan)",
    "Captain Tsubasa III Koutei no Chousen J ESP IPS": "Captain Tsubasa III - Koutei no Chousen (Japan)",
    "Eric Cantona Football": "Eric Cantona Football Challenge (France) (En,Fr,De,Es,It,Nl,Sv)",
    "EWJ": "Earthworm Jim (USA)",
    "EWJIM2": "Earthworm Jim 2 (USA)",
    "FFIGHT3": "Final Fight 3 (USA)",
    "Final Fight 1": "Final Fight (USA)",
    "Final Fight Guy U ESP": "Final Fight Guy (USA)",
    "Flashback": "Flashback (Europe) (En,Fr,De)",
    "Goof Troop U ESP TSpa. SEMCO": "Goof Troop (USA)",
    "ISS": "International Superstar Soccer Deluxe (Europe)",
    "Legend U ESP IPS": "Legend (USA)",
    "Megaman 9 - Megaman & Bass": "Mega Man _ Bass (USA)",
    "Megaman VII": "Mega Man 7 (USA)",
    "Rockman & Forte": "Mega Man _ Bass (USA)",
    "Run Saber ESP": "Run Saber (USA)",
    "Smurfs 2": "Smurfs Travel the World, The (Europe) (En,Fr,De,Es)",
    "Sonic Blast Man ESP": "Sonic Blast Man (USA)",
    "Sparkster ESP Patch": "Sparkster (USA)",
    "Street Fighter II - The World Warrior": "Street Fighter II (USA)",
    "The Legend of Zelda - A Link to the Past": "Legend of Zelda, The - A Link to the Past (USA)",
    "The Lost Vikings": "Lost Vikings, The (USA)",
    "Tin Tin 2": "Tintin - Prisoners of the Sun (Europe) (En,Fr,De,Es)",
    "Warlock ESP": "Warlock (USA)",
    "Zelda": "Legend of Zelda, The - A Link to the Past (USA)",
    # Master System (No-Intro 2018 uso nombres abreviados que luego cambiaron)
    "Golvellius (USA, Europe)": "Golvellius - Valley of Doom (USA, Europe, Brazil) (En)",
    # Game Gear (nombres compuestos con ~ que libretro-thumbnails no usa)
    "Bare Knuckle ~ Streets of Rage (World)": "Streets of Rage (World)",
    "Bare Knuckle II ~ Streets of Rage 2 ~ Streets of Rage II (World)": "Streets of Rage 2 (World)",
    "GG Aleste II ~ Power Strike II (Japan, Europe)": "Power Strike II (Japan, Europe) (En)",
    "Ristar - The Shooting Star (World)": "Ristar (World)",
    # Game & Watch / Handheld Electronic Game (el repo sustituye & por _)
    "Tom & Jerry Popper (Gakken, LCD Card Game)": "Tom _ Jerry Popper (Gakken, LCD Card Game)",
}

# system key -> (repositorio principal, repositorio alternativo)
SYSTEMS = {
    "gb": ("Nintendo_-_Game_Boy", "Nintendo_-_Game_Boy_Color"),
    "gbc": ("Nintendo_-_Game_Boy_Color", "Nintendo_-_Game_Boy"),
    "nes": ("Nintendo_-_Nintendo_Entertainment_System", "Nintendo_-_Nintendo_Entertainment_System"),
    "snes": ("Nintendo_-_Super_Nintendo_Entertainment_System", "Nintendo_-_Super_Nintendo_Entertainment_System"),
    "gba": ("Nintendo_-_Game_Boy_Advance", "Nintendo_-_Game_Boy_Advance"),
    "md": ("Sega_-_Mega_Drive_-_Genesis", "Sega_-_Mega_Drive_-_Genesis"),
    "vb": ("Nintendo_-_Virtual_Boy", "Nintendo_-_Virtual_Boy"),
    "n64": ("Nintendo_-_Nintendo_64", "Nintendo_-_Nintendo_64"),
    "sms": ("Sega_-_Master_System_-_Mark_III", "Sega_-_Master_System_-_Mark_III"),
    "gg": ("Sega_-_Game_Gear", "Sega_-_Game_Gear"),
    "sat": ("Sega_-_Saturn", "Sega_-_Saturn"),
    "gw": ("Handheld_Electronic_Game", "Handheld_Electronic_Game"),
    "pmini": ("Nintendo_-_Pokemon_Mini", "Nintendo_-_Pokemon_Mini"),
}
KIND_DIRS = {
    "boxart": "Named_Boxarts",
    "snap": "Named_Snaps",
    "title": "Named_Titles",
}

USER_AGENT = "RetroOnlineCoverScraper/1.0 (+homebrew project)"
API_TREE = "https://api.github.com/repos/libretro-thumbnails/{repo}/git/trees/master?recursive=1"
RAW_BASE = "https://raw.githubusercontent.com/libretro-thumbnails/{repo}/master/{path}"


# ---------------------------------------------------------------------------
# Normalizacion y emparejamiento de nombres
# ---------------------------------------------------------------------------

_BRACKETS_RE = re.compile(r"\s*\[[^\]]*\]")
_PAREN_RE = re.compile(r"\(([^)]*)\)")


def strip_brackets(s: str) -> str:
    return re.sub(r"\s+", " ", _BRACKETS_RE.sub("", s)).strip()


def base_title(s: str) -> str:
    """Nombre del juego sin etiquetas entre parentesis: 'Foo (USA) (Rev 1)' -> 'Foo'."""
    return s.split(" (", 1)[0].strip()


def region_tokens(s: str) -> List[str]:
    return [p.strip().lower() for p in _PAREN_RE.findall(s)]


def normalize(s: str) -> str:
    s = unicodedata.normalize("NFKD", s)
    s = "".join(c for c in s if not unicodedata.combining(c))
    s = s.lower().replace("&", "and")
    s = re.sub(r"[^a-z0-9]+", " ", s)
    return re.sub(r"\s+", " ", s).strip()


def sort_candidates(cands: List[str], stem: str) -> List[str]:
    """Ordena candidatos con el mismo titulo base: misma region primero, luego nombre mas corto."""
    want = region_tokens(stem)
    want_regions = [t for t in want if any(k in t for k in ("usa", "europe", "japan", "world", "korea", "china", "asia", "australia", "france", "germany", "spain", "italy"))]

    def score(name: str) -> Tuple[int, int, int, int]:
        rt = region_tokens(name)
        region_hits = sum(1 for w in want_regions if w in rt)
        exact_region = 1 if (want_regions and rt and want_regions[0] == rt[0]) else 0
        return (-region_hits, -exact_region, len(name), len(name))

    return sorted(cands, key=score)


def find_in_index(stem: str, index: Dict[str, str]) -> Optional[Tuple[int, str, str]]:
    """Devuelve (nivel, nombre_en_indice, descripcion) o None.

    Niveles:
      0 nombre exacto
      1 quitando etiquetas [...]
      2 mismo titulo base + misma region (o variante mas cercana)
      3 nombre normalizado (sin puntuacion/acentos) tras quitar [...]
      4 titulo base parecido (difflib >= 0.90), prefiriendo misma region
    """
    names = list(index.keys())
    by_norm = index.get("__norm__", {})  # rellenado por build_index

    if stem in index and stem != "__norm__":
        return (0, stem, "exacto")

    s1 = strip_brackets(stem)
    if s1 in index:
        return (1, s1, "sin etiquetas [...]")

    # Nivel 2: mismo titulo base
    b = normalize(base_title(s1))
    if b:
        same_base = [n for n in names if not n.startswith("__") and normalize(base_title(n)) == b]
        if same_base:
            ordered = sort_candidates(same_base, s1)
            return (2, ordered[0], "mismo titulo, otra region/revision")

    # Nivel 3: normalizado exacto
    ns = normalize(s1)
    if ns in by_norm:
        cands = by_norm[ns]
        return (3, sort_candidates(cands, s1)[0], "nombre normalizado")

    # Nivel 4: titulo base parecido
    best: List[Tuple[float, str]] = []
    bases: Dict[str, List[str]] = {}
    for n in names:
        if n.startswith("__"):
            continue
        bases.setdefault(normalize(base_title(n)), []).append(n)
    for nb, group in bases.items():
        if not nb:
            continue
        # Comparacion rapida por prefijo comun antes de SequenceMatcher
        if b[:1] != nb[:1]:
            continue
        ratio = difflib.SequenceMatcher(None, b, nb).ratio()
        if ratio >= 0.90:
            best.append((ratio, sort_candidates(group, s1)[0]))
    if best:
        best.sort(key=lambda t: -t[0])
        return (4, best[0][1], "titulo parecido (%.0f%%)" % (best[0][0] * 100))
    return None


def build_index(paths: List[str], kind_dir: str) -> Dict[str, str]:
    prefix = kind_dir + "/"
    idx: Dict[str, str] = {}
    norm: Dict[str, List[str]] = {}
    for p in paths:
        if not p.startswith(prefix) or not p.lower().endswith(".png"):
            continue
        name = p[len(prefix):]
        if "/" in name:
            continue
        stem = name[:-4]
        idx[stem] = p
        norm.setdefault(normalize(stem), []).append(stem)
    idx["__norm__"] = norm  # type: ignore[assignment]
    return idx


# ---------------------------------------------------------------------------
# Cache de listados de GitHub y descargas
# ---------------------------------------------------------------------------

def fetch_url(url: str, timeout: float = 40.0, retries: int = 3) -> bytes:
    last_err: Optional[Exception] = None
    for attempt in range(retries):
        try:
            req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
            with urllib.request.urlopen(req, timeout=timeout) as r:
                return r.read()
        except urllib.error.HTTPError as e:
            if e.code == 404:
                raise
            last_err = e
        except Exception as e:  # red, timeout...
            last_err = e
        time.sleep(1.0 + attempt)
    raise RuntimeError(str(last_err))


def load_tree(repo: str, cache_dir: Path, refresh: bool = False) -> List[str]:
    cache_dir.mkdir(parents=True, exist_ok=True)
    cache_file = cache_dir / f"{repo}.json"
    if not refresh and cache_file.exists() and time.time() - cache_file.stat().st_mtime < 7 * 86400:
        try:
            return json.loads(cache_file.read_text(encoding="utf-8"))
        except Exception:
            pass
    url = API_TREE.format(repo=repo)
    try:
        data = json.loads(fetch_url(url).decode("utf-8"))
        paths = [e["path"] for e in data.get("tree", [])]
        if not paths:
            raise RuntimeError("arbol vacio")
        cache_file.write_text(json.dumps(paths), encoding="utf-8")
        return paths
    except Exception as e:
        if cache_file.exists():
            print(f"AVISO: no se pudo actualizar el listado de {repo} ({e}); uso la cache local.", file=sys.stderr)
            return json.loads(cache_file.read_text(encoding="utf-8"))
        raise RuntimeError(f"No se pudo obtener el listado de {repo}: {e}") from e


def download_thumbnail(repo: str, path: str) -> bytes:
    """Descarga un PNG del repo, siguiendo los enlaces simbolicos que usa libretro-thumbnails."""
    url = RAW_BASE.format(repo=repo, path=urllib.parse.quote(path))
    for _ in range(6):
        data = fetch_url(url)
        if data[:8] == b"\x89PNG\r\n\x1a\n":
            return data
        # Los enlaces simbolicos de git contienen el nombre del archivo destino.
        try:
            text = data.decode("utf-8").strip()
        except UnicodeDecodeError:
            text = ""
        if not text or len(text) > 300 or "\n" in text:
            raise RuntimeError(f"respuesta que no es PNG para {path}")
        if "/" in text:
            new_path = text
        else:
            kind = path.rsplit("/", 1)[0]
            new_path = f"{kind}/{text}"
        path = new_path
        url = RAW_BASE.format(repo=repo, path=urllib.parse.quote(path))
    raise RuntimeError(f"demasiados enlaces simbolicos para {path}")


def optimize_png(data: bytes, max_size: int) -> Tuple[bytes, Tuple[int, int], Tuple[int, int]]:
    """Devuelve (png_optimizado, tam_original, tam_final)."""
    img = Image.open(io.BytesIO(data))
    img.load()
    orig = img.size
    if img.mode not in ("RGB", "RGBA"):
        img = img.convert("RGBA" if "transparency" in img.info or img.mode in ("P", "LA") else "RGB")
    if max_size > 0 and max(img.size) > max_size:
        scale = max_size / float(max(img.size))
        new_size = (max(1, round(img.size[0] * scale)), max(1, round(img.size[1] * scale)))
        img = img.resize(new_size, Image.Resampling.LANCZOS)
    out = io.BytesIO()
    img.save(out, format="PNG", optimize=True)
    return out.getvalue(), orig, img.size


# ---------------------------------------------------------------------------
# Principal
# ---------------------------------------------------------------------------

def default_paths() -> Tuple[Path, Path]:
    project = Path(__file__).resolve().parent.parent      # ...\retro-online
    share = project.parent                                 # ...\homebrew folder
    roms = share / "sd" / "roms"
    covers = share / "sd" / "switch" / "retro-online" / "covers"
    return roms, covers


def main() -> int:
    roms_default, covers_default = default_paths()
    ap = argparse.ArgumentParser(description="Descarga caratulas de libretro-thumbnails para tus ROMs de GB, GBC, NES, SNES, GBA, Mega Drive, Virtual Boy, N64, Master System, Game Gear, Saturn, Game & Watch y Pokemon Mini.")
    ap.add_argument("--roms-dir", type=Path, default=roms_default, help="carpeta con subcarpetas gb, gbc, nes, snes, gba, megadrive, vb, n64, sms, gg, saturn, gw, pokemini (defecto: %(default)s)")
    ap.add_argument("--covers-dir", type=Path, default=covers_default, help="carpeta de salida de caratulas (defecto: %(default)s)")
    ap.add_argument("--prefer", choices=["boxart", "snap", "title"], default="boxart",
                    help="tipo de imagen preferida: caratula, captura de juego o pantalla de titulo (defecto: boxart)")
    ap.add_argument("--max-size", type=int, default=360, help="lado maximo en pixeles (0 = sin redimensionar; defecto: 360)")
    ap.add_argument("--force", action="store_true", help="vuelve a descargar aunque la caratula ya exista")
    ap.add_argument("--dry-run", action="store_true", help="solo empareja y muestra el resultado, sin descargar")
    ap.add_argument("--workers", type=int, default=8, help="descargas simultaneas (defecto: 8)")
    ap.add_argument("--refresh-cache", action="store_true", help="ignora la cache de listados de GitHub")
    ap.add_argument("--only", choices=list(SYSTEMS.keys()), help="procesa solo un sistema")
    ap.add_argument("--report", type=Path, help="archivo de informe (defecto: tools/covers_report.txt)")
    args = ap.parse_args()

    tools_dir = Path(__file__).resolve().parent
    cache_dir = tools_dir / ".thumb_cache"
    report_path = args.report or (tools_dir / "covers_report.txt")

    roms_root: Path = args.roms_dir
    covers_dir: Path = args.covers_dir
    covers_dir.mkdir(parents=True, exist_ok=True)

    systems = [args.only] if args.only else list(SYSTEMS.keys())

    def rom_dir_for(syskey: str) -> Optional[Path]:
        for folder in SYSTEM_FOLDERS.get(syskey, [syskey]):
            cand = roms_root / folder
            if cand.is_dir():
                return cand
        return None

    def is_rom_file(p: Path, syskey: str) -> bool:
        if not p.is_file() or p.name.startswith("."):
            return False
        suf = p.suffix.lower()
        if suf in SYSTEM_EXTENSIONS.get(syskey, {suf} if suf in ROM_EXTENSIONS else set()):
            return True
        # Extensionless SNES ROMs (copied from old flashcarts) are accepted
        # in roms/snes, the same way the app does.
        return syskey == "snes" and suf == ""

    # Detecta nombres de ROM repetidos entre sistemas (esos no se heredan del
    # viejo covers/<nombre>.png porque el fichero plano es ambiguo).
    stem_systems: Dict[str, set] = {}
    for sk in SYSTEMS:
        rd = rom_dir_for(sk)
        if rd is None:
            continue
        for p in rd.iterdir():
            if is_rom_file(p, sk):
                stem_systems.setdefault(p.stem, set()).add(sk)
    ambiguous_stems = {stem for stem, ks in stem_systems.items() if len(ks) > 1}

    # Listados e indices por repositorio
    trees: Dict[str, List[str]] = {}
    repos_needed = set()
    for syskey in systems:
        own, other = SYSTEMS[syskey]
        repos_needed.update([own, other])
    print("Obteniendo listados de libretro-thumbnails ...")
    for repo in sorted(repos_needed):
        trees[repo] = load_tree(repo, cache_dir, refresh=args.refresh_cache)
        print(f"  {repo}: {len(trees[repo])} entradas")

    index_cache: Dict[Tuple[str, str], Dict[str, str]] = {}

    def get_index(repo: str, kind: str) -> Dict[str, str]:
        key = (repo, kind)
        if key not in index_cache:
            index_cache[key] = build_index(trees[repo], KIND_DIRS[kind])
        return index_cache[key]

    kinds = ["boxart", "snap", "title"]
    if args.prefer != "boxart":
        kinds.remove(args.prefer)
        kinds.insert(0, args.prefer)

    tasks: List[dict] = []
    report_lines: List[str] = []

    for syskey in systems:
        rom_dir = rom_dir_for(syskey)
        if rom_dir is None:
            report_lines.append(f"AVISO: no existe la carpeta de ROMs {roms_root / syskey}")
            continue

        sys_covers = covers_dir / syskey
        if not args.dry_run:
            sys_covers.mkdir(parents=True, exist_ok=True)
        roms = sorted([p for p in rom_dir.iterdir() if is_rom_file(p, syskey)], key=lambda p: p.name.lower())
        own, other = SYSTEMS[syskey]
        for rom in roms:
            stem = rom.stem
            cover_path = sys_covers / f"{stem}.png"
            legacy_path = covers_dir / f"{stem}.png"
            task = {"system": syskey, "rom": rom, "stem": stem, "cover": cover_path, "legacy": legacy_path,
                    "ambiguous": stem in ambiguous_stems, "match": None,
                    "skip": (cover_path.exists() and not args.force and not args.dry_run)}
            if not task["skip"]:
                found = None
                # Hacks / mods have no entry in libretro-thumbnails: do not let
                # fuzzy matching pick a wrong game cover for them.
                is_hack = "[hack]" in rom.name.lower() or " hack " in rom.name.lower()
                clean = strip_brackets(stem)
                alias = None if is_hack else (ALIASES.get(clean) or ALIASES.get(base_title(clean)))
                search_stems: List[Tuple[str, bool]] = []
                if is_hack:
                    search_stems = []
                elif alias:
                    search_stems.append((alias, True))
                else:
                    search_stems.append((stem, False))
                for kind in kinds:
                    for repo in (own, other):
                        idx = get_index(repo, kind)
                        for cand_stem, via_alias in search_stems:
                            m = find_in_index(cand_stem, idx)
                            if m:
                                level, name, desc = m
                                if via_alias:
                                    desc = "alias -> " + desc
                                found = {"repo": repo, "kind": kind, "dir": KIND_DIRS[kind], "name": name + ".png",
                                         "level": level, "desc": desc, "cross": repo != own, "alias": via_alias}
                                break
                        if found:
                            break
                    if found:
                        break
                task["match"] = found
            tasks.append(task)

    def do_task(t: dict) -> dict:
        m = t["match"]
        res = dict(t)
        if t["skip"]:
            res["status"] = "existente"
            return res
        # Versiones anteriores guardaban covers/<rom>.png: si el nombre no esta
        # repetido entre sistemas se hereda tal cual (evita volver a descargar).
        if not m and not args.force and not args.dry_run and not t["ambiguous"] and not t["cover"].exists() \
                and t["legacy"].exists():
            try:
                t["cover"].parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(t["legacy"], t["cover"])
                res["status"] = "heredada"
                return res
            except OSError:
                pass
        if not m:
            res["status"] = "sin_resultado"
            return res
        path = f"{m['dir']}/{m['name']}"
        try:
            data = download_thumbnail(m["repo"], path)
            if args.dry_run:
                res["status"] = "dry"
                res["size"] = len(data)
                return res
            optimized, orig, final = optimize_png(data, args.max_size)
            tmp = t["cover"].parent / (t["cover"].name + ".tmp")
            tmp.write_bytes(optimized)
            if t["cover"].exists():
                t["cover"].unlink()
            tmp.replace(t["cover"])
            res["status"] = "ok"
            res["orig"] = orig
            res["final"] = final
            res["bytes"] = len(optimized)
            return res
        except Exception as e:  # noqa: BLE001
            res["status"] = "error"
            res["error"] = str(e)
            return res

    print(f"Procesando {len(tasks)} ROMs ({sum(1 for t in tasks if not t['skip'])} por buscar) ...")
    results: List[dict] = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, args.workers)) as ex:
        for r in ex.map(do_task, tasks):
            results.append(r)
            if r["status"] in ("ok", "error", "sin_resultado", "dry"):
                m = r.get("match")
                what = f"{m['kind']}:{m['repo']}/{m['name']} [{m['desc']}]" if m else "-"
                extra = ""
                if r["status"] == "ok":
                    extra = f" {r['orig'][0]}x{r['orig'][1]} -> {r['final'][0]}x{r['final'][1]}, {r['bytes']//1024} KB"
                elif r["status"] == "error":
                    extra = f" ERROR: {r['error']}"
                print(f"  [{r['system']}] {r['stem']} -> {r['status']}: {what}{extra}")

    # Informe
    counts: Dict[str, Dict[str, int]] = {}
    report_lines.append("Informe de scrapeo de caratulas - Retro Online")
    report_lines.append(time.strftime("Generado: %Y-%m-%d %H:%M:%S"))
    report_lines.append(f"ROMs: {roms_root}")
    report_lines.append(f"Caratulas: {covers_dir}")
    report_lines.append("")
    for syskey in systems:
        rs = [r for r in results if r["system"] == syskey]
        c: Dict[str, int] = {}
        for r in rs:
            c[r["status"]] = c.get(r["status"], 0) + 1
        counts[syskey] = c
        report_lines.append(f"== {syskey.upper()} ({len(rs)} ROMs): " +
                            ", ".join(f"{k}={v}" for k, v in sorted(c.items())))
        for r in rs:
            m = r.get("match")
            if r["status"] == "existente":
                report_lines.append(f"  [ya existia] {r['stem']}")
            elif r["status"] == "heredada":
                report_lines.append(f"  [heredada de covers/] {r['stem']}")
            elif r["status"] in ("ok", "dry"):
                cross = " (de la otra consola)" if m["cross"] else ""
                report_lines.append(f"  [OK {m['kind']}, {m['desc']}{cross}] {r['stem']}  <-  {m['repo']}/{m['dir']}/{m['name']}")
            elif r["status"] == "error":
                report_lines.append(f"  [ERROR] {r['stem']}  ({r.get('error')})")
            else:
                report_lines.append(f"  [SIN CARATULA] {r['stem']}")
        report_lines.append("")

    # Nombres repetidos entre sistemas (ya con caratula independiente por sistema)
    dups = [(stem, sorted(ks)) for stem, ks in sorted(stem_systems.items(), key=lambda kv: kv[0].lower()) if len(ks) > 1]
    if dups:
        report_lines.append("")
        report_lines.append("Nombres de ROM repetidos entre sistemas (cada sistema usa covers/<sistema>/<nombre>.png):")
        for stem, ks in dups:
            state = ", ".join(f"{k}={'si' if (covers_dir / k / (stem + '.png')).exists() else 'NO'}" for k in ks)
            report_lines.append(f"  {stem}: {' + '.join(ks)}  [{state}]")

    # Limpieza de .tmp huerfanos
    for p in covers_dir.rglob("*.png.tmp"):
        try:
            p.unlink()
        except OSError:
            pass

    report_path.write_text("\n".join(report_lines) + "\n", encoding="utf-8")
    print("\nResumen:")
    for syskey, c in counts.items():
        print(f"  {syskey.upper()}: " + ", ".join(f"{k}={v}" for k, v in sorted(c.items())))
    print(f"Informe: {report_path}")
    errors = sum(c.get("error", 0) for c in counts.values())
    missing = sum(c.get("sin_resultado", 0) for c in counts.values())
    print(f"Sin resultado: {missing}   Errores de descarga: {errors}")
    return 0 if errors == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
