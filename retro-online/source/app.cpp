#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#endif

#include "app.h"

#include <SDL_image.h>
#include <libretro.h>

#ifdef __SWITCH__
#include <switch.h>
#endif

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <exception>
#include <sstream>

#include "fs_utils.h"
#include "i18n.h"

namespace {

struct StateHeader {
    char magic[8];
    uint32_t version;
    uint32_t reserved;
    uint64_t romHash;
    uint64_t payloadSize;
};

const char kStateMagic[8] = {'R', 'O', 'S', 'T', 'A', 'T', 'E', '1'};
const uint32_t kStateVersion = 1;
// NSO-style rewind: up to 8 in-memory snapshots, one every ~2 s.
const int kMaxRewindSnaps = 8;
const uint64_t kRewindSnapIntervalMs = 2000;
const size_t kMaxRewindStateBytes = 4u * 1024u * 1024u;

std::string trim_spaces(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

#ifdef __SWITCH__
// Copies a file in chunks (used to install the staged update NRO while it is
// the running executable, which cannot be renamed or deleted on the Switch).
bool copy_file_stream(const std::string& src, const std::string& dst) {
    FILE* in = fopen(src.c_str(), "rb");
    if (!in) return false;
    FILE* out = fopen(dst.c_str(), "wb");
    if (!out) {
        fclose(in);
        return false;
    }
    char buf[256 * 1024];
    bool ok = true;
    for (;;) {
        const size_t got = fread(buf, 1, sizeof(buf), in);
        if (got > 0 && fwrite(buf, 1, got, out) != got) {
            ok = false;
            break;
        }
        if (got < sizeof(buf)) {
            if (ferror(in)) ok = false;
            break;
        }
    }
    if (fclose(out) != 0) ok = false;
    fclose(in);
    if (!ok) remove(dst.c_str());
    return ok;
}
#endif

std::string lower_path_basename(std::string path) {
    for (char& c : path) {
        if (c == '\\') c = '/';
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    const size_t slash = path.rfind('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::string slot_label(int slot) {
    if (slot < -1) return i18n::tr("slot.resume");
    if (slot < 0) return i18n::tr("slot.auto");
    return i18n::trf("slot.n", slot + 1);
}

// "Pokemon - Red Version (USA, Europe) (SGB Enhanced) [T-En ...]" -> "Pokemon - Red Version".
// No-Intro style file names make a much nicer library than the 8-16 byte
// title stored in the ROM header ("ADV OF ARLEBRBJ", "B-MAX-BLUE"...).
std::string title_from_filename(const std::string& stem) {
    std::string s = stem;
    auto erase_group = [&s](char open, char close) {
        for (;;) {
            size_t a = s.find(open);
            if (a == std::string::npos) break;
            size_t b = s.find(close, a + 1);
            if (b == std::string::npos) break;
            s.erase(a, b - a + 1);
        }
    };
    erase_group('[', ']');
    erase_group('(', ')');
    std::string out;
    bool lastSpace = true;
    for (char c : s) {
        if (c == ' ' || c == '\t') {
            if (!lastSpace) out.push_back(' ');
            lastSpace = true;
        } else {
            out.push_back(c);
            lastSpace = false;
        }
    }
    while (!out.empty() && (out.back() == ' ' || out.back() == '-' || out.back() == ':' || out.back() == ',')) out.pop_back();
    size_t first = out.find_first_not_of(' ');
    if (first == std::string::npos) return "";
    return out.substr(first);
}

// ROM folders: sdmc:/roms/gb and sdmc:/roms/gbc on the console. The host
// test build can override them with RETRO_ROM_DIRS (separated by ';').
std::vector<std::string> rom_dirs() {
    std::vector<std::string> out;
    const char* env = getenv("RETRO_ROM_DIRS");
    if (env && *env) {
        std::string s = env;
        size_t start = 0;
        while (start <= s.size()) {
            size_t p = s.find(';', start);
            if (p == std::string::npos) p = s.size();
            std::string d = s.substr(start, p - start);
            if (!d.empty()) out.push_back(d);
            if (p >= s.size()) break;
            start = p + 1;
        }
    } else {
        out.push_back("sdmc:/roms/gb");
        out.push_back("sdmc:/roms/gbc");
        out.push_back("sdmc:/roms/nes");
        out.push_back("sdmc:/roms/snes");
        out.push_back("sdmc:/roms/gba");
        out.push_back("sdmc:/roms/megadrive");
        out.push_back("sdmc:/roms/genesis");
        out.push_back("sdmc:/roms/md");
        out.push_back("sdmc:/roms/vb");
        out.push_back("sdmc:/roms/virtualboy");
        out.push_back("sdmc:/roms/n64");
        out.push_back("sdmc:/roms/sms");
        out.push_back("sdmc:/roms/mastersystem");
        out.push_back("sdmc:/roms/gg");
        out.push_back("sdmc:/roms/gamegear");
        out.push_back("sdmc:/roms/saturn");
        out.push_back("sdmc:/roms/gw");
        out.push_back("sdmc:/roms/gameandwatch");
        out.push_back("sdmc:/roms/pokemini");
        out.push_back("sdmc:/roms/min");
        out.push_back("sdmc:/roms/gc");
        out.push_back("sdmc:/roms/gamecube");
    }
    return out;
}

}  // namespace

// ============================================================================
// Setup / library
// ============================================================================

std::string App::configPath() const { return fsx::path_join(fsx::home_dir(), "config.ini"); }
std::string App::sessionLockPath() const { return fsx::path_join(fsx::home_dir(), "session.lock"); }

std::string App::savePathFor(const std::string& base, const char* ext) const {
    return fsx::path_join(fsx::path_join(fsx::home_dir(), "saves"), base + "." + ext);
}

std::string App::statePathFor(const std::string& base, int slot) const {
    // slot >= 0: manual suspend point ("slotN")
    // slot == -1: automatic suspend point ("auto", library X)
    // slot <= -2: quick resume state ("resume", auto-created when leaving a game)
    std::string name;
    if (slot < -1) name = base + ".resume";
    else if (slot < 0) name = base + ".auto";
    else name = base + ".slot" + std::to_string(slot);
    return fsx::path_join(fsx::path_join(fsx::home_dir(), "states"), name);
}

std::string App::thumbPathFor(const std::string& base, int slot) const {
    std::string name;
    if (slot < -1) name = base + ".thumbresume";
    else if (slot < 0) name = base + ".thumbauto";
    else name = base + ".thumb" + std::to_string(slot);
    return fsx::path_join(fsx::path_join(fsx::home_dir(), "states"), name);
}

bool App::hasAutoState(const GameEntry& g) const { return fsx::file_exists(statePathFor(g.base, -1)); }
bool App::hasResumeState(const GameEntry& g) const { return fsx::file_exists(statePathFor(g.base, -2)); }

// ---- Favorites and recently played lists -----------------------------------

std::string App::favoritesPath() const { return fsx::path_join(fsx::home_dir(), "favorites.txt"); }
std::string App::recentPath() const { return fsx::path_join(fsx::home_dir(), "recent.txt"); }

void App::loadFavorites() {
    favorites_.clear();
    std::vector<uint8_t> data;
    if (!fsx::read_file(favoritesPath(), data)) return;
    std::string text(reinterpret_cast<const char*>(data.data()), data.size());
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
        if (!line.empty()) favorites_.insert(line);
    }
    fsx::log_msg("library: %d favoritos cargados", (int)favorites_.size());
}

void App::saveFavorites() {
    std::string out;
    for (const std::string& b : favorites_) {
        out += b;
        out += "\n";
    }
    fsx::write_file_atomic(favoritesPath(), out.data(), out.size());
}

void App::toggleFavorite(const std::string& base) {
    bool added = false;
    auto it = favorites_.find(base);
    if (it == favorites_.end()) {
        favorites_.insert(base);
        added = true;
    } else {
        favorites_.erase(it);
    }
    saveFavorites();
    fsx::log_msg("library: favorito %s -> %s", base.c_str(), added ? "añadido" : "quitado");
    pushToast(i18n::tr(added ? "toast.fav_on" : "toast.fav_off"));
}

void App::loadRecent() {
    recent_.clear();
    std::vector<uint8_t> data;
    if (!fsx::read_file(recentPath(), data)) return;
    std::string text(reinterpret_cast<const char*>(data.data()), data.size());
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
        size_t tab = line.find('\t');
        if (tab == std::string::npos) continue;
        uint64_t ts = strtoull(line.substr(0, tab).c_str(), nullptr, 10);
        std::string base = line.substr(tab + 1);
        if (!base.empty()) recent_[base] = ts;
    }
    fsx::log_msg("library: %d entradas recientes cargadas", (int)recent_.size());
}

void App::saveRecent() {
    std::vector<std::pair<uint64_t, std::string>> entries;
    entries.reserve(recent_.size());
    for (const auto& kv : recent_) entries.emplace_back(kv.second, kv.first);
    std::sort(entries.begin(), entries.end(), [](const std::pair<uint64_t, std::string>& a,
                                                 const std::pair<uint64_t, std::string>& b) {
        return a.first > b.first;
    });
    std::string out;
    for (const auto& e : entries) {
        out += std::to_string(e.first);
        out += "\t";
        out += e.second;
        out += "\n";
    }
    fsx::write_file_atomic(recentPath(), out.data(), out.size());
}

void App::markRecent(const std::string& base) {
    recent_[base] = fsx::unix_now();
    saveRecent();
}

bool App::slotExists(const std::string& base, int slot) const { return fsx::file_exists(statePathFor(base, slot)); }

void App::setupPaths() {
    fsx::ensure_dir(fsx::home_dir());
    fsx::ensure_dir(fsx::path_join(fsx::home_dir(), "saves"));
    fsx::ensure_dir(fsx::path_join(fsx::home_dir(), "states"));
    fsx::ensure_dir(fsx::path_join(fsx::home_dir(), "covers"));
    fsx::ensure_dir(fsx::path_join(fsx::home_dir(), "system"));
    fsx::ensure_dir(fsx::path_join(fsx::home_dir(), "lang"));
    for (const std::string& d : rom_dirs()) fsx::ensure_dir(d);
    core_.setSystemDir(fsx::path_join(fsx::home_dir(), "system"));
    core_.setSaveDir(fsx::path_join(fsx::home_dir(), "saves"));
}

void App::loadTranslations() {
    i18n::reset();
    // 1) Built-in translations. On the console they live in romfs; the host
    //    harness can point RETRO_LANG_FILE to romfs/lang/strings.json.
    std::vector<std::string> candidates;
    const char* env = getenv("RETRO_LANG_FILE");
    if (env && *env) candidates.push_back(env);
    candidates.push_back("romfs:/lang/strings.json");
    candidates.push_back("romfs/lang/strings.json");
    candidates.push_back("../romfs/lang/strings.json");
    for (const std::string& c : candidates) {
        if (i18n::load_file(c)) {
            fsx::log_msg("i18n: traducciones cargadas de %s", c.c_str());
            break;
        }
    }
    // 2) Extra / overriding translations on the SD card: every *.json in
    //    <home>/lang is merged in file name order (new languages or overrides).
    std::string langDir = fsx::path_join(fsx::home_dir(), "lang");
    for (const std::string& f : fsx::list_dir(langDir)) {
        if (fsx::to_lower(fsx::path_ext(f)) != "json") continue;
        if (i18n::load_file(f)) fsx::log_msg("i18n: traducciones extra cargadas de %s", f.c_str());
        else fsx::log_msg("i18n: AVISO: no se pudo leer %s", f.c_str());
    }
    std::string list;
    for (const std::string& code : i18n::languages()) {
        if (!list.empty()) list += ", ";
        list += code + " (" + i18n::language_name(code) + ")";
    }
    fsx::log_msg("i18n: idiomas disponibles: %s", list.empty() ? "(ninguno)" : list.c_str());
}

void App::initConfig() {
    settings_ = Settings();
    settings_load(settings_, configPath());
    if (!i18n::has_language(settings_.language)) settings_.language = "es";
    i18n::set_language(settings_.language);
    audio_.setVolume(settings_.volume);
    loadFavorites();
    loadRecent();
}

int App::consoleGameCount(int id) const {
    if (id == CON_ALL) return static_cast<int>(games_.size());
    int n = 0;
    for (const GameEntry& g : games_) {
        if (g.consoleId() == id) ++n;
    }
    return n;
}

std::vector<int> App::availableConsoles() const {
    std::vector<int> out;
    out.push_back(CON_ALL);
    for (int id = 1; id < CON_COUNT; ++id) {
        if (consoleGameCount(id) > 0) out.push_back(id);
    }
    return out;
}

std::string App::consoleName(int id) const {
    static const char* const kKeys[CON_COUNT] = {
        "console.name.all", "console.name.gb", "console.name.gbc", "console.name.nes", "console.name.snes",
        "console.name.gba", "console.name.md", "console.name.vb",  "console.name.n64", "console.name.sms",
        "console.name.gg",  "console.name.sat", "console.name.gw",  "console.name.pmini", "console.name.gc"};
    if (id < 0 || id >= CON_COUNT) id = CON_ALL;
    return i18n::tr(kKeys[id]);
}

int App::settingsOwner() const {
    // Settings opened from the pause menu edit the running game's console;
    // settings opened from the library edit the active console filter (or the
    // global "Todas" profile when no filter is active).
    if (settingsOrigin_ == Screen::Pause && current_) return current_->consoleId();
    return settings_.library_filter;
}

void App::setConsoleFilter(int newFilter, const char* how) {
    if (newFilter < CON_ALL || newFilter >= CON_COUNT) newFilter = CON_ALL;
    if (newFilter != CON_ALL && consoleGameCount(newFilter) == 0) newFilter = CON_ALL;
    std::string keep;
    if (selected_ >= 0 && selected_ < static_cast<int>(filtered_.size())) keep = games_[filtered_[selected_]].base;
    settings_.library_filter = newFilter;
    // Each console has its own settings profile; "Todas" uses the global one.
    settings_applyProfile(settings_, newFilter);
    audio_.setVolume(settings_.volume);
    shader_.resetHistory();
    rebuildFiltered(keep);
    scrollY_ = 0.0f;
    settings_save(settings_, configPath());
    fsx::log_msg("library: consola -> %s (%s, %d juegos)", consoleKey(newFilter), how ? how : "?", (int)filtered_.size());
}

void App::cycleConsoleFilter(int dir, const char* how) {
    std::vector<int> av = availableConsoles();
    if (av.empty()) return;
    int pos = 0;
    for (int i = 0; i < static_cast<int>(av.size()); ++i) {
        if (av[i] == settings_.library_filter) pos = i;
    }
    int next = (pos + dir + static_cast<int>(av.size())) % static_cast<int>(av.size());
    setConsoleFilter(av[next], how);
}

void App::resetConsoleMenuSelection() {
    std::vector<int> av = availableConsoles();
    consoleMenuIndex_ = 0;
    for (int i = 0; i < static_cast<int>(av.size()); ++i) {
        if (av[i] == settings_.library_filter) consoleMenuIndex_ = i;
    }
}

void App::openConsoleMenu() {
    consoleMenuOpen_ = true;
    resetConsoleMenuSelection();
    fsx::log_msg("library: menu consola abierto (%d opciones)", (int)availableConsoles().size());
}

void App::closeConsoleMenu() { consoleMenuOpen_ = false; }

void App::selectConsoleMenuItem(int index) {
    std::vector<int> av = availableConsoles();
    if (av.empty()) {
        closeConsoleMenu();
        return;
    }
    if (index < 0) index = 0;
    if (index >= static_cast<int>(av.size())) index = static_cast<int>(av.size()) - 1;
    const int chosen = av[index];
    closeConsoleMenu();
    sidebarFocus_ = false; // after choosing, focus returns to the cover grid
    setConsoleFilter(chosen, "menu");
}

bool App::sanitizeConsoleFilter() {
    if (settings_.library_filter != CON_ALL && consoleGameCount(settings_.library_filter) == 0) {
        settings_.library_filter = CON_ALL;
        settings_applyProfile(settings_, CON_ALL);
        audio_.setVolume(settings_.volume);
        shader_.resetHistory();
        fsx::log_msg("library: la consola del filtro no tiene juegos -> Todas");
        return true;
    }
    return false;
}

void App::rebuildFiltered(const std::string& keepBase) {
    filtered_.clear();
    for (int i = 0; i < static_cast<int>(games_.size()); ++i) {
        const GameEntry& g = games_[i];
        if (libraryMode_ == 1 && !hasAutoState(g)) continue;        // "Puntos de suspension"
        if (settings_.favorites_only && !isFavorite(g.base)) continue; // "Solo favoritos"
        if (settings_.library_filter != CON_ALL && g.consoleId() != settings_.library_filter) continue;
        filtered_.push_back(i);
    }
    // Favourites always first. Inside each group: A-Z or most recently played
    // first (games never played come after the played ones, alphabetically).
    const bool byRecent = settings_.sort_mode == 1;
    const auto& recent = recent_;
    std::stable_sort(filtered_.begin(), filtered_.end(), [this, byRecent, &recent](int ia, int ib) {
        const GameEntry& a = games_[ia];
        const GameEntry& b = games_[ib];
        bool fa = isFavorite(a.base);
        bool fb = isFavorite(b.base);
        if (fa != fb) return fa;
        if (byRecent) {
            auto ta = recent.find(a.base);
            auto tb = recent.find(b.base);
            uint64_t ra = ta != recent.end() ? ta->second : 0;
            uint64_t rb = tb != recent.end() ? tb->second : 0;
            if (ra != rb) return ra > rb;
        }
        return fsx::to_lower(a.title) < fsx::to_lower(b.title);
    });
    selected_ = 0;
    if (!keepBase.empty()) {
        for (int i = 0; i < static_cast<int>(filtered_.size()); ++i) {
            if (games_[filtered_[i]].base == keepBase) {
                selected_ = i;
                break;
            }
        }
    }
    if (selected_ >= static_cast<int>(filtered_.size())) selected_ = std::max(0, static_cast<int>(filtered_.size()) - 1);
    selPop_ = 1.0f;
    manualScroll_ = false;
    libInertia_ = false;
    libInertiaVel_ = 0.0f;
}

void App::rescanLibrary() {
    std::string keep = settings_.last_rom;
    if (selected_ >= 0 && selected_ < static_cast<int>(filtered_.size())) {
        keep = games_[filtered_[selected_]].base;
    }
    for (auto& g : games_) {
        if (g.cover) gfx_.destroyTexture(g.cover);
    }
    games_.clear();
    current_ = nullptr;
    currentIndex_ = -1;

    for (const std::string& dir : rom_dirs()) {
        // In sdmc:/roms/snes also accept extensionless ROMs copied from old
        // flashcarts (same rule as tools/scrape_covers.py).
        const std::string dirName = fsx::to_lower(fsx::path_basename(dir));
        bool snesDir = dirName == "snes";
        // Saturn disc folders: .bin files belong to their .cue sheets there
        // and must not be listed as Mega Drive ROMs; .iso means a Saturn disc.
        bool satDir = (dirName == "saturn" || dirName == "segasaturn" || dirName == "sat");
        // GameCube disc images live in sdmc:/roms/gc (or gamecube); they are
        // handed to the external Dolphin NX launcher instead of a libretro core.
        bool gcDir = (dirName == "gc" || dirName == "gamecube" || dirName == "ngc");
        for (const std::string& path : fsx::list_dir(dir)) {
            std::string ext = fsx::to_lower(fsx::path_ext(path));
            bool nes = (ext == "nes" || ext == "unf");
            bool snes = (ext == "sfc" || ext == "smc" || ext == "fig" || ext == "swc" || (snesDir && ext.empty()));
            bool gba = (ext == "gba");
            bool sms = (ext == "sms");
            bool gg = (ext == "gg");
            bool md = (ext == "md" || ext == "gen" || ext == "smd" || (ext == "bin" && !satDir));
            bool vb = (ext == "vb" || ext == "vboy");
            bool n64 = (ext == "n64" || ext == "z64" || ext == "v64");
            bool sat = (ext == "chd" || ext == "cue" || ext == "m3u" || ext == "mds" || ext == "ccd" ||
                        (satDir && ext == "iso"));
            bool gw = (ext == "mgw");
            bool pmini = (ext == "min");
            bool gc = (ext == "gcm" || ext == "rvz" || ext == "ciso" || ext == "gcz" || ext == "wia" ||
                       (gcDir && ext == "iso"));
            if (!nes && !snes && !gba && !md && !sms && !gg && !vb && !n64 && !sat && !gw && !pmini && !gc &&
                ext != "gb" && ext != "gbc" && ext != "dmg")
                continue;
            uint8_t hdr[0x150];
            memset(hdr, 0, sizeof(hdr));
            FILE* f = fopen(path.c_str(), "rb");
            if (!f) continue;
            size_t got = fread(hdr, 1, sizeof(hdr), f);
            fclose(f);

            GameEntry g;
            g.path = path;
            g.file = fsx::path_basename(path);
            g.base = fsx::path_stem(path);
            g.ext = ext;
            g.size = fsx::file_size(path);
            if (gc) {
                // GameCube disc images: raw ISO/GCM (1.35 GB, magic at 0x1C)
                // or Dolphin containers (RVZ/WIA/CISO/GCZ, compressed).
                if (g.size < 1024u * 1024u || g.size > 8ull * 1024ull * 1024ull * 1024ull) continue;
                if (ext == "iso" || ext == "gcm") {
                    if (got < 0x20 || hdr[0x1C] != 0xC2 || hdr[0x1D] != 0x33 || hdr[0x1E] != 0x9F ||
                        hdr[0x1F] != 0x3D)
                        continue;
                }
                g.gc = true;
                g.cgb = false;
                g.nes = false;
                std::string nice = title_from_filename(g.base);
                g.title = nice.size() >= 2 ? nice : g.base;
                games_.push_back(std::move(g));
                continue;
            }
            if (nes) {
                // iNES ("NES\x1a") or UNIF ("UNIF") header; reject other files.
                if (got < 16) continue;
                bool ines = memcmp(hdr, "NES\x1a", 4) == 0;
                bool unif = memcmp(hdr, "UNIF", 4) == 0;
                if (!ines && !unif) continue;
                g.nes = true;
                g.cgb = false;
                std::string nice = title_from_filename(g.base);
                g.title = nice.size() >= 2 ? nice : g.base;
                games_.push_back(std::move(g));
                continue;
            }
            if (md || sms || gg || vb || n64 || sat || gw || pmini) {
                // Mega Drive (.md/.gen/.smd/.bin), Master System (.sms), Game
                // Gear (.gg), Virtual Boy (.vb/.vboy), Nintendo 64
                // (.n64/.z64/.v64), Saturn discs (.cue/.chd/.iso/.mds/.ccd/
                // .m3u), Game & Watch (.mgw) and Pokemon Mini (.min): basic
                // sanity checks.
                if (md && (g.size < 0x200 || g.size > 64u * 1024u * 1024u)) continue;
                if ((sms || gg) && (g.size < 0x100 || g.size > 8u * 1024u * 1024u)) continue;
                if (vb && (got < 0x100 || g.size > 32u * 1024u * 1024u)) continue;
                if (n64) {
                    if (g.size < 0x1000) continue;
                    // z64 (big endian), v64 (byte-swapped) or n64 (word-swapped) magic.
                    const bool okMagic =
                        (hdr[0] == 0x80 && hdr[1] == 0x37 && hdr[2] == 0x12 && hdr[3] == 0x40) ||
                        (hdr[0] == 0x37 && hdr[1] == 0x80 && hdr[2] == 0x40 && hdr[3] == 0x12) ||
                        (hdr[0] == 0x40 && hdr[1] == 0x12 && hdr[2] == 0x37 && hdr[3] == 0x80);
                    if (!okMagic) continue;
                }
                if (sat && (g.size < 0x100 || g.size > 4ull * 1024ull * 1024ull * 1024ull)) continue;
                if (gw && (got < 16 || g.size > 32u * 1024u * 1024u)) continue;
                // PokeMini only accepts ROMs in this range (see its loader).
                if (pmini && (g.size <= 0x2100 || g.size > 0x200000)) continue;
                g.md = md;
                g.sms = sms;
                g.gg = gg;
                g.vb = vb && !md && !sms && !gg;
                g.n64 = n64 && !md && !sms && !gg && !vb;
                g.sat = sat && !md && !sms && !gg && !vb && !n64;
                g.gw = gw && !md && !sms && !gg && !vb && !n64 && !sat;
                g.pmini = pmini && !md && !sms && !gg && !vb && !n64 && !sat && !gw;
                g.cgb = false;
                g.nes = false;
                std::string nice = title_from_filename(g.base);
                g.title = nice.size() >= 2 ? nice : g.base;
                games_.push_back(std::move(g));
                continue;
            }
            if (snes || gba) {
                // Loose SNES (.sfc/.smc) and GBA (.gba) ROMs: basic size sanity check.
                if ((snes && got < sizeof(hdr)) || (gba && got < 0xC0)) continue;
                g.snes = snes;
                g.gba = gba && !snes;
                g.cgb = false;
                g.nes = false;
                std::string nice = title_from_filename(g.base);
                g.title = nice.size() >= 2 ? nice : g.base;
                games_.push_back(std::move(g));
                continue;
            }
            if (got != sizeof(hdr)) continue;
            bool cgbFlag = (hdr[0x143] & 0x80) != 0;
            g.cgb = cgbFlag;
            g.nes = false;
            int maxLen = cgbFlag ? 15 : 16;
            std::string title;
            for (int i = 0; i < maxLen; ++i) {
                uint8_t c = hdr[0x134 + i];
                if (c == 0) break;
                title.push_back((c >= 32 && c < 127) ? static_cast<char>(c) : ' ');
            }
            title = trim_spaces(title);
            if (title.empty()) title = g.base;
            std::string nice = title_from_filename(g.base);
            g.title = nice.size() >= 2 ? nice : title;
            games_.push_back(std::move(g));
        }
    }
    std::sort(games_.begin(), games_.end(), [](const GameEntry& a, const GameEntry& b) {
        return fsx::to_lower(a.title) < fsx::to_lower(b.title);
    });
    const bool filterFixed = sanitizeConsoleFilter();
    rebuildFiltered(keep);
    scrollY_ = 0.0f;
    if (filterFixed) settings_save(settings_, configPath());
    fsx::log_msg("library: %d ROMs encontradas en total (GB=%d GBC=%d NES=%d SNES=%d GBA=%d MD=%d VB=%d N64=%d "
                 "SMS=%d GG=%d SAT=%d GW=%d PMINI=%d GC=%d)",
                 (int)games_.size(), consoleGameCount(CON_GB), consoleGameCount(CON_GBC), consoleGameCount(CON_NES),
                 consoleGameCount(CON_SNES), consoleGameCount(CON_GBA), consoleGameCount(CON_MD),
                 consoleGameCount(CON_VB), consoleGameCount(CON_N64), consoleGameCount(CON_SMS),
                 consoleGameCount(CON_GG), consoleGameCount(CON_SAT), consoleGameCount(CON_GW),
                 consoleGameCount(CON_PMINI), consoleGameCount(CON_GC));
}

// ============================================================================
// Core glue
// ============================================================================

void App::applyCoreVariables() {
    if (loadingCore_ == CORE_N64) {
        // Mupen64Plus-Next + GLideN64 (same option profile as NS2xN64-Enhanced:
        // 640x480 internal RGBA8 FBO, HLE RSP, single-threaded renderer).
        core_.setVariable("mupen64plus-rdp-plugin", "gliden64");
        core_.setVariable("mupen64plus-rsp-plugin", "hle");
        core_.setVariable("mupen64plus-43screensize", "640x480");
        core_.setVariable("mupen64plus-aspect", "4:3");
        core_.setVariable("mupen64plus-EnableNativeResFactor", "1");
        core_.setVariable("mupen64plus-EnableNativeResTexrects", "Disabled");
        core_.setVariable("mupen64plus-EnableTexCoordBounds", "False");
        core_.setVariable("mupen64plus-EnableCopyColorToRDRAM", "Off");
        core_.setVariable("mupen64plus-ThreadedRenderer", "False");
        core_.setVariable("mupen64plus-MultiSampling", "0");
        core_.setVariable("mupen64plus-FXAA", "0");
        core_.setVariable("mupen64plus-EnableFBEmulation", "True");
        core_.setVariable("mupen64plus-FrameDuping", "True");
        core_.setVariable("mupen64plus-BilinearMode", "standard");
        core_.setVariable("mupen64plus-EnableLODEmulation", "True");
        core_.setVariable("mupen64plus-EnableShadersStorage", "False");
        core_.setVariable("mupen64plus-txHiresEnable", "False");
        core_.setVariable("mupen64plus-GLideN64IniBehaviour", "late");
        core_.setVariable("mupen64plus-pak1", "memory");
        // Alternate mapping: JOYPAD_B=A, JOYPAD_Y=B, JOYPAD_L2=Z,
        // JOYPAD_SELECT=L, JOYPAD_R2=R, JOYPAD_X/A/L/R = C-up/down/left/right.
        core_.setVariable("mupen64plus-alt-map", "enabled");
        core_.setVariable("mupen64plus-cpucore", "dynamic_recompiler"); // overridden in CoreHost::load if JIT fails
        return;
    }
    if (loadingCore_ == CORE_GENESIS) {
        // Genesis Plus GX (Mega Drive / Genesis): auto-detect the system,
        // crop overscan borders, single-field rendering and no extra filters
        // (the app applies its own shaders/scaling).
        core_.setVariable("genesis_plus_gx_system_hw", "auto");
        core_.setVariable("genesis_plus_gx_region_detect", "auto");
        core_.setVariable("genesis_plus_gx_overscan", "disabled");
        core_.setVariable("genesis_plus_gx_left_border", "disabled");
        core_.setVariable("genesis_plus_gx_aspect_ratio", "auto");
        core_.setVariable("genesis_plus_gx_render", "single field");
        core_.setVariable("genesis_plus_gx_blargg_ntsc_filter", "disabled");
        core_.setVariable("genesis_plus_gx_lcd_filter", "disabled");
        core_.setVariable("genesis_plus_gx_frameskip", "disabled");
        core_.setVariable("genesis_plus_gx_audio_filter", "disabled");
        core_.setVariable("genesis_plus_gx_overclock", "100");
        core_.setVariable("genesis_plus_gx_force_dtack", "enabled");
        core_.setVariable("genesis_plus_gx_addr_error", "enabled");
        return;
    }
    if (loadingCore_ == CORE_GW || loadingCore_ == CORE_POKEMINI || loadingCore_ == CORE_SATURN) {
        // Game & Watch (gw-libretro), Pokemon Mini (PokeMini) and Saturn
        // (Yabause) keep the defaults registered by each core through the
        // legacy SET_VARIABLES path (first value of each option is default).
        if (loadingCore_ == CORE_GW) return;
        if (loadingCore_ == CORE_POKEMINI) {
            // 60 Hz cadence (stable on the 60 Hz console panel), 4x internal
            // scale (384x256, 3:2 like the 96x64 LCD), LCD dot-matrix filter.
            core_.setVariable("pokemini_60hz_mode", "enabled");
            core_.setVariable("pokemini_video_scale", "4x");
            core_.setVariable("pokemini_lcdfilter", "dotmatrix");
            return;
        }
        // Yabause: software renderer, no frameskip, real BIOS if present in
        // system/ (saturn_bios.bin / sega_101.bin / mpr-17933.bin).
        core_.setVariable("yabause_frameskip", "disabled");
        core_.setVariable("yabause_force_hle_bios", "disabled");
        core_.setVariable("yabause_addon_cartridge", "none");
        return;
    }
    if (loadingCore_ == CORE_BEETLE_VB) {
        // Beetle VB (Virtual Boy): plain mono/anaglyph view with the black &
        // red palette; no VR/GL.
        core_.setVariable("vb_3dmode", "anaglyph");
        core_.setVariable("vb_anaglyph_preset", "disabled");
        core_.setVariable("vb_sidebyside_separation", "0");
        core_.setVariable("vb_color_mode", "black & red");
        core_.setVariable("vb_cpu_emulation", "accurate");
        core_.setVariable("vb_right_analog_to_digital", "disabled");
        core_.setVariable("vb_opposite_directions", "disabled");
        core_.setVariable("vb_vr", "disabled");
        return;
    }
    if (loadingCore_ == CORE_SNES9X) {
        // Snes9x (SNES / Super Famicom). Defaults come from the core options;
        // these are the options the app standardises.
        core_.setVariable("snes9x_region", "auto");
        core_.setVariable("snes9x_aspect", "4:3");
        core_.setVariable("snes9x_up_down_allowed", "disabled");
        core_.setVariable("snes9x_audio_interpolation", "gaussian");
        return;
    }
    if (loadingCore_ == CORE_MGBA) {
        // mGBA (Game Boy Advance): HLE BIOS (no BIOS file needed), no frameskip.
        core_.setVariable("mgba_use_bios", "OFF");
        core_.setVariable("mgba_skip_bios", "ON");
        core_.setVariable("mgba_idle_optimization", "Detect and Remove");
        core_.setVariable("mgba_frameskip", "disabled");
        core_.setVariable("mgba_allow_opposing_directions", "OFF");
        core_.setVariable("mgba_color_correction", "OFF");
        core_.setVariable("mgba_interframe_blending", "OFF");
        core_.setVariable("mgba_audio_low_pass_filter", "disabled");

        // Game Link (GBA) over UDP, same mode/port/server IP settings as the GB
        // core. Only modes 1 (server = master) and 2 (client = slave) apply:
        // the local-wireless LDN modes 3/4 belong to the Game Boy core.
        const int port = std::max(56400, std::min(settings_.link_port, 56409));
        const int mode = settings_.link_mode;
        const bool gbaLink = (mode == 1 || mode == 2);
        core_.setVariable("mgba_link_mode", !gbaLink ? "off" : mode == 1 ? "server" : "client");
        core_.setVariable("mgba_link_port", std::to_string(port));
        const int* octets = settings_.link_ip;
        for (int o = 0; o < 4; ++o) {
            int v = std::max(0, std::min(octets[o], 255));
            int digits[3] = {v / 100, (v / 10) % 10, v % 10};
            for (int d = 0; d < 3; ++d) {
                core_.setVariable("mgba_link_server_ip_" + std::to_string(o * 3 + d + 1),
                                  std::to_string(digits[d]));
            }
        }
        if (mode >= 1 && mode <= 4) {
            if (gbaLink) {
                fsx::log_msg("core: enlace modo=%s puerto=%d ip_servidor=%s ip_local=%s",
                             mode == 1 ? "servidor" : "cliente", port, linkTargetIp().c_str(),
                             localIp().empty() ? "?" : localIp().c_str());
            } else {
                fsx::log_msg("core: enlace GBA: modo %d no disponible (use servidor o cliente)", mode);
            }
        }
        return;
    }
    if (loadingCore_ == CORE_FCEUMM) {
        // FCEUmm (NES/Famicom). Defaults are also registered by the core's
        // option definitions; these are the options the app standardises.
        core_.setVariable("fceumm_region", "Auto");
        core_.setVariable("fceumm_overscan", "disabled");
        core_.setVariable("fceumm_aspect", "8:7 PAR"); // geometry aspect only
        core_.setVariable("fceumm_palette", "default");
        core_.setVariable("fceumm_ramstate", "fill $ff");
        core_.setVariable("fceumm_sndrate_hint", "Auto");
        core_.setVariable("fceumm_sndquality", "High");
        core_.setVariable("fceumm_sndvolume", "10"); // 100 %; app volume is applied by AudioOut
        core_.setVariable("fceumm_sndlowpass", "disabled");
        core_.setVariable("fceumm_turbo_enable", "Both");
        core_.setVariable("fceumm_swapduty", "disabled");
        core_.setVariable("fceumm_removetrianglenoise", "disabled");
        core_.setVariable("fceumm_reducedmcpopping", "disabled");
        core_.setVariable("fceumm_sndstereodelay", "disabled");
        core_.setVariable("fceumm_apu_1", "enabled");
        core_.setVariable("fceumm_apu_2", "enabled");
        core_.setVariable("fceumm_apu_3", "enabled");
        core_.setVariable("fceumm_apu_4", "enabled");
        core_.setVariable("fceumm_apu_5", "enabled");
        return;
    }
    const PalettePreset& p = kPalettes[std::max(0, std::min(settings_.color_preset, kPaletteCount - 1))];
    static const char* kCorr[] = {"GBC only", "always", "disabled"};
    int ci = std::max(0, std::min(settings_.color_correction, kColorCorrCount - 1));

    core_.setVariable("gambatte_gb_colorization", p.colorization);
    core_.setVariable("gambatte_gb_internal_palette", p.palette);
    core_.setVariable("gambatte_gbc_color_correction", kCorr[ci]);
    core_.setVariable("gambatte_gbc_color_correction_mode", "accurate");
    core_.setVariable("gambatte_dark_filter_level", "0");
    core_.setVariable("gambatte_gb_hwmode", "auto");
    core_.setVariable("gambatte_audio_resampler", "sinc");
    core_.setVariable("gambatte_up_down_allowed", "disabled");
    core_.setVariable("gambatte_turbo_period", "4");
    core_.setVariable("gambatte_rumble_level", "0");
    core_.setVariable("gambatte_gb_bootloader", "disabled");
    core_.setVariable("gambatte_use_official_bootloader", "disabled");
    core_.setVariable("gambatte_mix_frames", "disabled");

    // Game Link: LAN/internet (modes 1/2) or local wireless LDN (modes 3 =
    // create room, 4 = find room). Both reuse the core's
    // TCP server/client: the room's access point (mode 3) listens and the
    // station (mode 4) connects to the room IPv4 read from ldn (ldnHostIp_).
    // Each IP octet is sent as three one-digit core options.
    const int port = std::max(56400, std::min(settings_.link_port, 56409));
    const int mode = settings_.link_mode;
    core_.setVariable("gambatte_show_gb_link_settings", "enabled");
    core_.setVariable("gambatte_gb_link_mode", (mode == 1 || mode == 3) ? "Network Server"
                                                     : (mode == 2 || mode == 4) ? "Network Client"
                                                                                : "Not Connected");
    core_.setVariable("gambatte_gb_link_network_port", std::to_string(port));
    const int* octets = (mode == 4) ? ldnHostIp_ : settings_.link_ip;
    for (int o = 0; o < 4; ++o) {
        int v = std::max(0, std::min(octets[o], 255));
        int digits[3] = {v / 100, (v / 10) % 10, v % 10};
        for (int d = 0; d < 3; ++d) {
            core_.setVariable("gambatte_gb_link_network_server_ip_" + std::to_string(o * 3 + d + 1),
                              std::to_string(digits[d]));
        }
    }
    if (mode != 0) {
        char srv[32];
        snprintf(srv, sizeof(srv), "%d.%d.%d.%d", octets[0], octets[1], octets[2], octets[3]);
        const std::string local = (mode >= 3) ? ldnMyIp_ : localIp();
        fsx::log_msg("core: enlace modo=%s puerto=%d ip_servidor=%s ip_local=%s",
                     mode == 1 ? "servidor" : mode == 2 ? "cliente" : mode == 3 ? "local-sala" : "local-buscar",
                     port, mode >= 3 ? srv : linkTargetIp().c_str(), local.empty() ? "?" : local.c_str());
    }
}

const char* App::linkModeKey(int mode) const {
    static const char* kKeys[5] = {"link.mode.0", "link.mode.1", "link.mode.2", "link.mode.3", "link.mode.4"};
    return kKeys[mode >= 0 && mode <= 4 ? mode : 0];
}

std::string App::ldnStatusText() const {
    const int mode = settings_.link_mode;
    if (mode < 3 || !ldn_.active()) return "-";
    if (mode == 3) return i18n::tr(ldn_.peerJoined() ? "ldn.state.host_peer" : "ldn.state.host_wait");
    return i18n::trf("ldn.state.joined", ldn_.hostIp().c_str());
}

std::string App::linkTargetIp() const {
    char buf[32];
    snprintf(buf, sizeof(buf), "%d.%d.%d.%d", settings_.link_ip[0], settings_.link_ip[1], settings_.link_ip[2],
             settings_.link_ip[3]);
    return buf;
}

bool App::netplaySupported(const GameEntry& g) const {
    const int id = g.consoleId();
    return id == CON_NES || id == CON_SNES || id == CON_MD || id == CON_SMS || id == CON_GG || id == CON_SAT;
}

uint16_t App::buildLocalPadMask(const bool* held) const {
    uint16_t mask = 0;
    auto set = [&mask](int id, bool on) {
        if (on) mask = static_cast<uint16_t>(mask | (1u << id));
    };
    set(RETRO_DEVICE_ID_JOYPAD_UP, input_.held(UB_UP));
    set(RETRO_DEVICE_ID_JOYPAD_DOWN, input_.held(UB_DOWN));
    set(RETRO_DEVICE_ID_JOYPAD_LEFT, input_.held(UB_LEFT));
    set(RETRO_DEVICE_ID_JOYPAD_RIGHT, input_.held(UB_RIGHT));
    const bool smsGg = current_ && (current_->sms || current_->gg);
    if (smsGg) {
        // Master System / Game Gear: button 1 = JOYPAD_B, button 2 = JOYPAD_A.
        set(RETRO_DEVICE_ID_JOYPAD_B, held[GA_GB_A]);
        set(RETRO_DEVICE_ID_JOYPAD_A, held[GA_GB_B]);
    } else {
        set(RETRO_DEVICE_ID_JOYPAD_A, held[GA_GB_A]);
        set(RETRO_DEVICE_ID_JOYPAD_B, held[GA_GB_B]);
    }
    set(RETRO_DEVICE_ID_JOYPAD_START, held[GA_START]);
    set(RETRO_DEVICE_ID_JOYPAD_SELECT, held[GA_SELECT]);
    set(RETRO_DEVICE_ID_JOYPAD_X, held[GA_TURBO_A]);
    set(RETRO_DEVICE_ID_JOYPAD_Y, held[GA_TURBO_B]);
    set(RETRO_DEVICE_ID_JOYPAD_L, held[GA_L]);
    set(RETRO_DEVICE_ID_JOYPAD_R, held[GA_R]);
    if (core_.isSaturn()) {
        set(RETRO_DEVICE_ID_JOYPAD_L2, held[GA_Z]);
        set(RETRO_DEVICE_ID_JOYPAD_R2, held[GA_SELECT]);
    }
    return mask;
}

void App::applyPadMask(int port, uint16_t mask) {
    for (unsigned id = 0; id < 16; ++id) core_.setButton(port, id, ((mask >> id) & 1) != 0);
}

void App::paceFrame() {
    double now = fsx::now_us() / 1000000.0;
    if (now < nextFrame_) {
        double wait = nextFrame_ - now;
        if (wait > 0.0020) SDL_Delay(static_cast<Uint32>(wait * 1000.0 - 1.0));
        while (fsx::now_us() / 1000000.0 < nextFrame_) {
            // short spin for the last millisecond
        }
    } else if (now - nextFrame_ > 0.25) {
        nextFrame_ = now;
    }
    nextFrame_ += 1.0 / core_.fps();
}

std::string App::localIp() const {
    uint64_t now = fsx::monotonic_ms();
    if (localIpCacheMs_ != 0 && now - localIpCacheMs_ < 5000) return localIpCache_;
    localIpCacheMs_ = now;
    localIpCache_.clear();
#ifdef __SWITCH__
    u32 ip = 0;
    bool ok = false;
    if (R_SUCCEEDED(nifmInitialize(NifmServiceType_User))) {
        ok = R_SUCCEEDED(nifmGetCurrentIpAddress(&ip));
        nifmExit();
    }
    if (!ok && R_SUCCEEDED(nifmInitialize(NifmServiceType_System))) {
        ok = R_SUCCEEDED(nifmGetCurrentIpAddress(&ip));
        nifmExit();
    }
    if (ok && ip != 0) {
        const unsigned char* b = reinterpret_cast<const unsigned char*>(&ip);
        char buf[32];
        snprintf(buf, sizeof(buf), "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
        localIpCache_ = buf;
    }
#elif defined(_WIN32)
    char host[256];
    if (gethostname(host, sizeof(host)) == 0) {
        struct hostent* he = gethostbyname(host);
        if (he) {
            for (char** p = he->h_addr_list; p && *p; ++p) {
                struct in_addr a;
                memcpy(&a, *p, sizeof(a));
                unsigned char* b = reinterpret_cast<unsigned char*>(&a);
                if (b[0] == 127 || a.s_addr == 0) continue;
                char buf[32];
                snprintf(buf, sizeof(buf), "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
                localIpCache_ = buf;
                break;
            }
        }
    }
#endif
    return localIpCache_;
}

void App::audioSink(const int16_t* frames, size_t count) { audio_.push(frames, count); }

void App::audioSinkTrampoline(const int16_t* frames, size_t count, void* user) {
    static_cast<App*>(user)->audioSink(frames, count);
}

void App::pushToast(const std::string& msg, uint64_t ms) {
    toast_ = msg;
    toastUntil_ = fsx::monotonic_ms() + ms;
}

void App::updateKeepAwake(bool active) {
#ifdef __SWITCH__
    if (active && !keepAwakeApplied_) {
        bool previous = false;
        keepAwakePrevValid_ = R_SUCCEEDED(appletIsAutoSleepDisabled(&previous));
        keepAwakePrev_ = keepAwakePrevValid_ ? previous : false;
        const Result rc = appletSetAutoSleepDisabled(true);
        if (R_SUCCEEDED(rc)) {
            keepAwakeApplied_ = true;
            keepAwakeLastReportMs_ = 0;
            fsx::log_msg("sleep: modo espera desactivado mientras MTP esta conectado");
        } else {
            fsx::log_msg("sleep: ERROR appletSetAutoSleepDisabled(1) 0x%08X", static_cast<unsigned>(rc));
        }
    } else if (!active && keepAwakeApplied_) {
        const bool restore = keepAwakePrevValid_ ? keepAwakePrev_ : false;
        const Result rc = appletSetAutoSleepDisabled(restore);
        keepAwakeApplied_ = false;
        fsx::log_msg("sleep: modo espera restaurado (%s, rc=0x%08X)",
                     restore ? "auto-sleep ya estaba desactivado" : "auto-sleep activado", static_cast<unsigned>(rc));
    }
    if (active && keepAwakeApplied_) {
        const uint64_t now = fsx::monotonic_ms();
        if (keepAwakeLastReportMs_ == 0 || now - keepAwakeLastReportMs_ >= 15000) {
            keepAwakeLastReportMs_ = now;
            appletReportUserIsActive();
        }
    }
#else
    (void)active;
#endif
}

// Builds a 1280x720 RGBA game capture (no UI overlays) for the achievement
// toast thumbnail and the console gallery.
bool App::captureUnlockScreenshot(RaUnlockNotice& notice) {
    if (!current_ || !core_.loaded() || !core_.pixels()) return false;
    const int fw = core_.frameWidth(), fh = core_.frameHeight();
    if (fw <= 0 || fh <= 0) return false;

    const int W = 1280, H = 720;
    std::vector<uint8_t> shot(static_cast<size_t>(W) * H * 4);
    for (size_t i = 0; i < shot.size(); i += 4) {
        shot[i] = 20;
        shot[i + 1] = 20;
        shot[i + 2] = 24;
        shot[i + 3] = 255;
    }

    float vw = W, vh = H;
    switch (settings_.scale_mode) {
        case 0:
            if (core_.isN64()) {
                vh = H;
                vw = vh * 4.0f / 3.0f;
            } else {
                const int k = std::max(1, H / fh);
                vw = static_cast<float>(fw * k);
                vh = static_cast<float>(fh * k);
            }
            break;
        case 1:
            vh = H;
            if (core_.isNes())
                vw = vh * (static_cast<float>(fw) * 8.0f / 7.0f) / static_cast<float>(fh);
            else if (core_.isSnes())
                vw = vh * 4.0f / 3.0f;
            else
                vw = vh * static_cast<float>(fw) / static_cast<float>(fh);
            break;
        case 2:
            vh = H;
            vw = vh * 4.0f / 3.0f;
            break;
        default:
            vw = W;
            vh = H;
            break;
    }
    vw = std::max(1.0f, std::min(vw, static_cast<float>(W)));
    vh = std::max(1.0f, std::min(vh, static_cast<float>(H)));
    const int dw = std::max(1, static_cast<int>(std::lround(vw)));
    const int dh = std::max(1, static_cast<int>(std::lround(vh)));
    const int dx = (W - dw) / 2, dy = (H - dh) / 2;

    const uint32_t* src = core_.pixels();
    const int spitch = std::max(1, core_.framePitch() / 4);
    for (int y = 0; y < dh; ++y) {
        int sy = static_cast<int>(static_cast<int64_t>(y) * fh / dh);
        if (sy >= fh) sy = fh - 1;
        const uint32_t* srow = src + static_cast<size_t>(sy) * spitch;
        uint8_t* drow = shot.data() + (static_cast<size_t>(dy + y) * W + dx) * 4;
        for (int x = 0; x < dw; ++x) {
            int sx = static_cast<int>(static_cast<int64_t>(x) * fw / dw);
            if (sx >= fw) sx = fw - 1;
            const uint32_t px = srow[sx];
            uint8_t* d = drow + static_cast<size_t>(x) * 4;
            d[0] = static_cast<uint8_t>((px >> 16) & 0xFF);
            d[1] = static_cast<uint8_t>((px >> 8) & 0xFF);
            d[2] = static_cast<uint8_t>(px & 0xFF);
            d[3] = 255;
        }
    }

    // Square thumbnail: center crop 720x720 and scale to 96x96 (nearest).
    const int T = 96;
    std::vector<uint8_t> thumb(static_cast<size_t>(T) * T * 4);
    const int cropX = (W - H) / 2;
    for (int y = 0; y < T; ++y) {
        const int sy = y * H / T;
        const uint8_t* srow = shot.data() + (static_cast<size_t>(sy) * W + cropX) * 4;
        uint8_t* drow = thumb.data() + static_cast<size_t>(y) * T * 4;
        for (int x = 0; x < T; ++x) {
            const int sx = x * H / T;
            memcpy(drow + static_cast<size_t>(x) * 4, srow + static_cast<size_t>(sx) * 4, 4);
        }
    }
    notice.thumb = std::move(thumb);
    notice.thumb_w = T;
    notice.thumb_h = T;
    saveGalleryScreenshot(shot);
    return true;
}

bool App::saveGalleryScreenshot(const std::vector<uint8_t>& rgba) {
#ifdef __SWITCH__
    Result rc = capssuInitialize();
    if (R_SUCCEEDED(rc)) {
        rc = capssuSaveScreenShot(rgba.data(), rgba.size(), AlbumReportOption_Disable,
                                  AlbumImageOrientation_Unknown0, nullptr);
        capssuExit();
        if (R_SUCCEEDED(rc)) {
            fsx::log_msg("ra: captura guardada en el Album de la Switch");
            return true;
        }
        fsx::log_msg("ra: capssuSaveScreenShot fallo 0x%08X", static_cast<unsigned>(rc));
    } else {
        fsx::log_msg("ra: capssuInitialize fallo 0x%08X", static_cast<unsigned>(rc));
    }
#endif
    // Desktop harness and Switch fallback when caps:su is unavailable: PNG.
    static int seq = 0;
    const std::string dir = fsx::path_join(fsx::home_dir(), "screenshots");
    fsx::ensure_dir(dir);
    char name[64];
    snprintf(name, sizeof(name), "ra_%llu_%d.png", static_cast<unsigned long long>(time(nullptr)), ++seq);
    const std::string path = fsx::path_join(dir, name);
    SDL_Surface* surf = SDL_CreateRGBSurfaceWithFormatFrom(const_cast<uint8_t*>(rgba.data()), 1280, 720, 32,
                                                           1280 * 4, SDL_PIXELFORMAT_RGBA32);
    if (!surf) {
        fsx::log_msg("ra: ERROR creando superficie para captura: %s", SDL_GetError());
        return false;
    }
    const bool ok = IMG_SavePNG(surf, path.c_str()) == 0;
    const char* err = ok ? "" : IMG_GetError();
    SDL_FreeSurface(surf);
    if (ok) fsx::log_msg("ra: captura guardada en %s", path.c_str());
    else fsx::log_msg("ra: ERROR guardando captura PNG: %s", err);
    return ok;
}

bool App::mappedHeld(int action) const {
    if (action < 0 || action >= GA_COUNT) return false;
    return input_.rawHeld(settings_.btn[action]);
}

void App::syncActionPrev() {
    for (int i = 0; i < GA_COUNT; ++i) actionPrev_[i] = mappedHeld(i);
    rewindPrev_ = mappedHeld(GA_REWIND);
}

void App::setAudioSinkEnabled(bool on) {
    if (on == audioSinkOn_) return;
    audioSinkOn_ = on;
    if (on) core_.setAudioSink(&App::audioSinkTrampoline, this);
    else core_.setAudioSink(nullptr, nullptr);
}

void App::refreshBatterySnapshots() {
    size_t sz = 0;
    uint8_t* p = core_.saveRam(sz);
    if (p && sz) lastBattery_.assign(p, p + sz);
    else lastBattery_.clear();
    p = core_.rtc(sz);
    if (p && sz) lastRtc_.assign(p, p + sz);
    else lastRtc_.clear();
}

void App::flushBattery(bool force) {
    if (!core_.loaded() || !current_) return;
    size_t sz = 0;
    uint8_t* sram = core_.saveRam(sz);
    if (sram && sz > 0) {
        bool changed = lastBattery_.size() != sz || memcmp(lastBattery_.data(), sram, sz) != 0;
        if (changed || force) {
            if (!fsx::write_file_atomic(savePathFor(current_->base, "sav"), sram, sz)) {
                fsx::log_msg("app: fallo al escribir la bateria de %s", current_->base.c_str());
            }
            lastBattery_.assign(sram, sram + sz);
        }
    }
    uint8_t* r = core_.rtc(sz);
    if (r && sz > 0) {
        bool changed = lastRtc_.size() != sz || memcmp(lastRtc_.data(), r, sz) != 0;
        if (changed || force) {
            if (!fsx::write_file_atomic(savePathFor(current_->base, "rtc"), r, sz)) {
                fsx::log_msg("app: fallo al escribir el RTC de %s", current_->base.c_str());
            }
            lastRtc_.assign(r, r + sz);
        }
    }
    lastFlushMs_ = fsx::monotonic_ms();
}

std::vector<uint8_t> App::captureThumbRgb() {
    // Thumbnails always use the fixed 160x144 RGB24 format of the pause cards
    // (Game Boy frames are already 160x144; other systems are sampled down
    // with nearest-neighbour scaling). Used by save states and rewind snaps.
    const int TW = 160, TH = 144;
    std::vector<uint8_t> rgb;
    const uint32_t* px = core_.pixels();
    if (!px) return rgb;
    int w = core_.frameWidth();
    int h = core_.frameHeight();
    int pitch = core_.framePitch() / 4;
    if (w <= 0 || h <= 0 || pitch <= 0) return rgb;
    rgb.resize(static_cast<size_t>(TW) * TH * 3);
    for (int y = 0; y < TH; ++y) {
        int sy = y * h / TH;
        for (int x = 0; x < TW; ++x) {
            int sx = x * w / TW;
            uint32_t c = px[sy * pitch + sx];
            uint8_t* d = &rgb[(y * TW + x) * 3];
            d[0] = static_cast<uint8_t>((c >> 16) & 0xFF);
            d[1] = static_cast<uint8_t>((c >> 8) & 0xFF);
            d[2] = static_cast<uint8_t>(c & 0xFF);
        }
    }
    return rgb;
}

void App::saveThumb(const std::string& base, int slot) {
    std::vector<uint8_t> rgb = captureThumbRgb();
    if (rgb.empty()) return;
    fsx::write_file_atomic(thumbPathFor(base, slot), rgb.data(), rgb.size());
}

void App::clearRewindThumbTextures() {
    for (SDL_Texture* t : rewindThumbTex_) {
        if (t) SDL_DestroyTexture(t);
    }
    rewindThumbTex_.clear();
}

void App::clearRewindPreviewTexture() {
    if (rewindPreviewTex_) {
        SDL_DestroyTexture(rewindPreviewTex_);
        rewindPreviewTex_ = nullptr;
    }
    rewindPreviewSel_ = -1;
}

void App::clearRewindSnaps() {
    clearRewindThumbTextures();
    clearRewindPreviewTexture();
    rewindSnaps_.clear();
    rewindOverlayOpen_ = false;
    rewindIndex_ = 0;
    lastRewindSnapMs_ = 0;
}

void App::openRewindOverlay() {
    if (rewindSnaps_.empty()) return;
    if (ra_.hardcoreActive()) {
        pushToast(i18n::tr("ra.hardcore_block_rewind"), 2600);
        return;
    }
    rewindOverlayOpen_ = true;
    rewindOpenMs_ = fsx::monotonic_ms();
    rewindIndex_ = static_cast<int>(rewindSnaps_.size()) - 1;
    clearRewindThumbTextures();
    clearRewindPreviewTexture();
    for (const RewindSnapshot& s : rewindSnaps_) {
        SDL_Surface* surf = SDL_CreateRGBSurfaceWithFormatFrom(
            const_cast<uint8_t*>(s.thumb.data()), 160, 144, 24, 160 * 3, SDL_PIXELFORMAT_RGB24);
        SDL_Texture* tex = surf ? gfx_.createTextureFromSurface(surf) : nullptr;
        if (surf) SDL_FreeSurface(surf);
        if (tex) SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
        rewindThumbTex_.push_back(tex);
    }
    audio_.pause();
    fsx::log_msg("rewind: abierto (%d instantaneas)", static_cast<int>(rewindSnaps_.size()));
}

void App::closeRewindOverlay(bool resumeAudio) {
    if (!rewindOverlayOpen_) return;
    clearRewindThumbTextures();
    clearRewindPreviewTexture();
    rewindOverlayOpen_ = false;
    if (resumeAudio && screen_ == Screen::Game && current_ && core_.loaded()) {
        audio_.resume();
        nextFrame_ = fsx::now_us() / 1000000.0;
    }
}

void App::restoreRewindSnapshot(int index) {
    if (index < 0 || index >= static_cast<int>(rewindSnaps_.size())) return;
    const int count = static_cast<int>(rewindSnaps_.size());
    const uint64_t ageMs =
        rewindOpenMs_ > rewindSnaps_[index].timeMs ? rewindOpenMs_ - rewindSnaps_[index].timeMs : 0;
    std::vector<uint8_t> state = rewindSnaps_[index].state;
    if (!core_.unserialize(state.data(), state.size())) {
        fsx::log_msg("rewind: el nucleo rechazo la instantanea %d", index);
        pushToast(i18n::tr("toast.state_rejected"));
        return;
    }
    refreshBatterySnapshots();
    // RetroAchievements re-evaluates memory from the restored point (softcore).
    ra_.notifyCoreReset();
    // Keep the chosen snapshot and older ones; newer ones are now "the future".
    rewindSnaps_.resize(index + 1);
    clearRewindThumbTextures();
    clearRewindPreviewTexture();
    rewindOverlayOpen_ = false;
    lastRewindSnapMs_ = fsx::monotonic_ms();
    shader_.resetHistory();
    frameCounter_ = 0;
    nextFrame_ = fsx::now_us() / 1000000.0;
    audio_.resume();
    syncActionPrev();
    fsx::log_msg("rewind: restaurado indice %d/%d (hace %.1f s, %u bytes)", index, count, ageMs / 1000.0,
                 (unsigned)state.size());
    pushToast(i18n::tr("toast.rewound"), 1400);
}

SDL_Texture* App::loadThumbTexture(const std::string& base, int slot) {
    if (!core_.loaded()) return nullptr;
    const int TW = 160, TH = 144;
    std::vector<uint8_t> raw;
    if (!fsx::read_file(thumbPathFor(base, slot), raw)) return nullptr;
    if (raw.size() != static_cast<size_t>(TW) * TH * 3) return nullptr;
    std::vector<uint8_t> rgba(raw.size() / 3 * 4);
    for (size_t i = 0; i < raw.size() / 3; ++i) {
        rgba[i * 4 + 0] = raw[i * 3 + 0];
        rgba[i * 4 + 1] = raw[i * 3 + 1];
        rgba[i * 4 + 2] = raw[i * 3 + 2];
        rgba[i * 4 + 3] = 255;
    }
    return gfx_.createTextureFromRGBA(rgba.data(), TW, TH);
}

void App::clearSlotThumbs() {
    for (int i = 0; i < 6; ++i) {
        if (thumbTex_[i]) {
            SDL_DestroyTexture(thumbTex_[i]);
            thumbTex_[i] = nullptr;
        }
    }
}

bool App::writeSaveState(int slot, bool showToast) {
    if (!current_ || !core_.loaded()) return false;
    if (ra_.hardcoreActive()) {
        fsx::log_msg("app: estado %d bloqueado por modo hardcore de RetroAchievements", slot);
        if (showToast) pushToast(i18n::tr("ra.hardcore_block"), 3000);
        return false;
    }
    std::vector<uint8_t> payload;
    if (!core_.serialize(payload) || payload.empty()) {
        pushToast(i18n::tr("toast.serialize_fail"));
        fsx::log_msg("app: serialize fallo para ranura %d", slot);
        return false;
    }
    StateHeader hdr;
    memset(&hdr, 0, sizeof(hdr));
    memcpy(hdr.magic, kStateMagic, 8);
    hdr.version = kStateVersion;
    hdr.romHash = romHash_;
    hdr.payloadSize = payload.size();
    std::vector<uint8_t> buf(sizeof(StateHeader) + payload.size());
    memcpy(buf.data(), &hdr, sizeof(hdr));
    memcpy(buf.data() + sizeof(hdr), payload.data(), payload.size());
    if (!fsx::write_file_atomic(statePathFor(current_->base, slot), buf.data(), buf.size())) {
        pushToast(i18n::tr("toast.state_write_fail"));
        return false;
    }
    saveThumb(current_->base, slot);
    fsx::log_msg("app: estado guardado ranura %d (%u bytes) para %s", slot, (unsigned)payload.size(),
                 current_->base.c_str());
    if (showToast) pushToast(i18n::trf("toast.state_saved", slot_label(slot).c_str()));
    return true;
}

bool App::readSaveState(int slot, std::vector<uint8_t>& payload) {
    if (!current_) return false;
    if (ra_.hardcoreActive()) {
        fsx::log_msg("app: carga de estado %d bloqueada por modo hardcore de RetroAchievements", slot);
        return false;
    }
    std::vector<uint8_t> buf;
    if (!fsx::read_file(statePathFor(current_->base, slot), buf)) return false;
    if (buf.size() < sizeof(StateHeader)) return false;
    StateHeader hdr;
    memcpy(&hdr, buf.data(), sizeof(hdr));
    if (memcmp(hdr.magic, kStateMagic, 8) != 0 || hdr.version != kStateVersion) {
        fsx::log_msg("app: ranura %d con cabecera invalida", slot);
        return false;
    }
    if (hdr.romHash != romHash_) {
        fsx::log_msg("app: la ranura %d pertenece a otra ROM", slot);
        return false;
    }
    if (buf.size() != sizeof(StateHeader) + hdr.payloadSize) return false;
    payload.assign(buf.begin() + sizeof(StateHeader), buf.end());
    return true;
}

// ============================================================================
// Transitions
// ============================================================================

void App::launchDolphinNx(GameEntry& g) {
    // GameCube images are not run by a libretro core inside Retro Online:
    // the selected ISO/container is handed to the external Dolphin NX NRO
    // through hbmenu's chainload (envSetNextLoad) with `--game <path>`.
    manualScroll_ = false;
    libTouchActive_ = false;
    libDragging_ = false;
    libInertia_ = false;
    libInertiaVel_ = 0.0f;
    fsx::log_msg("launch: GameCube '%s' -> Dolphin NX (%s)", g.title.c_str(), g.path.c_str());
#if defined(RETRO_HOST_TEST)
    // Desktop harness: no hbmenu/chainload; log the exact next-load request.
    const std::string nro = "sdmc:/switch/dolphin/dolphin-nx2.nro";
    const std::string args = "\"" + nro + "\" --game \"" + g.path + "\"";
    fsx::log_msg("launch: [host] Dolphin NX next-load: %s", args.c_str());
    settings_.last_rom = g.base;
    markRecent(g.base);
    settings_save(settings_, configPath());
    pushToast(i18n::trf("toast.dolphin_launching", g.title.c_str()), 3200);
#elif defined(__SWITCH__)
#ifdef __SWITCH2__
    const char* const preferred = "sdmc:/switch/dolphin/dolphin-nx2.nro";
    const char* const fallback = "sdmc:/switch/dolphin/dolphin.nro";
#else
    const char* const preferred = "sdmc:/switch/dolphin/dolphin.nro";
    const char* const fallback = "sdmc:/switch/dolphin/dolphin-nx2.nro";
#endif
    std::string nro;
    if (fsx::file_exists(preferred)) nro = preferred;
    else if (fsx::file_exists(fallback)) nro = fallback;
    if (nro.empty()) {
        fsx::log_msg("launch: Dolphin NX no encontrado; se esperaba %s", preferred);
        pushToast(i18n::tr("toast.dolphin_missing"), 4200);
        return;
    }
    if (!envHasNextLoad()) {
        fsx::log_msg("launch: entorno sin NextLoad; abre Retro Online desde hbmenu para encadenar Dolphin NX");
        pushToast(i18n::tr("toast.dolphin_no_chainload"), 4200);
        return;
    }
    if (g.path.find('"') != std::string::npos) {
        fsx::log_msg("launch: la ruta contiene comillas y no se puede pasar a Dolphin NX");
        pushToast(i18n::tr("toast.dolphin_launch_fail"), 4200);
        return;
    }
    const std::string args = "\"" + nro + "\" --game \"" + g.path + "\"";
    const Result rc = envSetNextLoad(nro.c_str(), args.c_str());
    if (R_FAILED(rc)) {
        fsx::log_msg("launch: envSetNextLoad fallo 0x%08X", static_cast<unsigned>(rc));
        pushToast(i18n::tr("toast.dolphin_launch_fail"), 4200);
        return;
    }
    settings_.last_rom = g.base;
    markRecent(g.base);
    settings_save(settings_, configPath());
    fsx::log_msg("launch: Dolphin NX -> %s (args=%s); saliendo para chainload", nro.c_str(), args.c_str());
    quit_ = true;
#endif
}

void App::launchGame(int entryIndex, bool resume) {
    if (entryIndex < 0 || entryIndex >= static_cast<int>(games_.size())) return;
    manualScroll_ = false;
    libTouchActive_ = false;
    libDragging_ = false;
    libInertia_ = false;
    libInertiaVel_ = 0.0f;
    GameEntry& g = games_[entryIndex];
    if (g.gc) {
        launchDolphinNx(g);
        return;
    }
    if (g.n64 && !kN64CoreBuilt) {
        fsx::log_msg("launch: Nintendo 64 no incluido en esta compilacion (%s)", g.path.c_str());
        pushToast(i18n::tr("toast.n64_unsupported"), 3200);
        return;
    }
    loadingCore_ = g.coreKind();
    fsx::log_msg("launch: inicio '%s' -> %s (sistema=%s, reanudar=%d)", g.title.c_str(), g.path.c_str(),
                 consoleKey(g.consoleId()), resume ? 1 : 0);
    fsx::log_memory("antes de lanzar");

    auto abortLaunch = [this](const std::string& msg) {
        fsx::log_msg("launch: ABORTADO - %s", msg.c_str());
        audio_.pause();
        core_.setAudioSink(nullptr, nullptr);
        audioSinkOn_ = false;
        ra_.gameStopped();
        core_.unload();
        romData_.clear();
        romData_.shrink_to_fit();
        current_ = nullptr;
        currentIndex_ = -1;
        loadingCore_ = CORE_GAMBATTE;
        ldn_.stop();
        ldnMyIp_.clear();
        ldnPrevPeer_ = false;
        netplay_.stop();
        netplaySession_ = false;
        netplayInputsBegun_ = false;
        netplayOverlay_.clear();
        clearRewindSnaps();
        // Back in the library: restore the active console filter profile.
        settings_applyProfile(settings_, settings_.library_filter);
        audio_.setVolume(settings_.volume);
        shader_.resetHistory();
        pushToast(msg);
    };

    try {
        fsx::log_msg("launch: [1/9] leyendo ROM");
        if (g.sat) {
            // Saturn disc images can be hundreds of MB: Yabause opens them by
            // path (info->path), so only the first 64 KiB are read here for
            // the resume-state hash instead of loading the whole image.
            romData_.clear();
            if (FILE* f = fopen(g.path.c_str(), "rb")) {
                romData_.resize(64u * 1024u);
                size_t got = fread(romData_.data(), 1, romData_.size(), f);
                fclose(f);
                romData_.resize(got);
            }
            if (romData_.empty() || g.size == 0) {
                romData_.clear();
                romData_.shrink_to_fit();
                fsx::log_msg("launch: no se pudo leer el disco (%s)", g.path.c_str());
                pushToast(i18n::tr("toast.rom_read_fail"));
                return;
            }
        } else if (!fsx::read_file(g.path, romData_) || romData_.size() < 0x150) {
            romData_.clear();
            romData_.shrink_to_fit();
            fsx::log_msg("launch: no se pudo leer la ROM (%s)", g.path.c_str());
            pushToast(i18n::tr("toast.rom_read_fail"));
            return;
        }
        fsx::log_memory("despues de leer ROM");
        fsx::log_msg("launch: [2/9] calculando hash de la ROM");
        romHash_ = fsx::fnv1a(romData_.data(), romData_.size());
        if (g.sat) romHash_ ^= g.size * 0x9E3779B97F4A7C15ull;
        fsx::log_msg("launch: [2/9] ROM leida (%u bytes, hash=%016llx)", (unsigned)romData_.size(),
                     (unsigned long long)romHash_);

        // The running game uses the settings profile of its own console.
        settings_applyProfile(settings_, g.consoleId());
        audio_.setVolume(settings_.volume);
        shader_.resetHistory();
        // Local wireless Game Link: create or join the LDN room first;
        // the core's TCP link then runs over the room's IPv4 network.
        if ((g.consoleId() == CON_GB || g.consoleId() == CON_GBC) && settings_.link_mode >= 3) {
            fsx::log_msg("launch: [2b/9] enlace local: preparando (modo=%d protocolo=%d)", settings_.link_mode,
                         settings_.link_ldn_protocol);
            ldn_.stop();
            ldn_.setProtocol(settings_.link_ldn_protocol);
            std::string lerr, myIp, roomIp;
            const bool host = settings_.link_mode == 3;
            fsx::log_msg("launch: llamando a ldn %s...", host ? "startHost" : "startJoin");
            const bool ok = host ? ldn_.startHost(&myIp, &lerr) : ldn_.startJoin(&roomIp, &myIp, &lerr);
            fsx::log_msg("launch: ldn %s -> %s%s%s", host ? "startHost" : "startJoin", ok ? "OK" : "FALLO",
                         ok ? "" : ": ", ok ? "" : lerr.c_str());
            if (!ok) {
                fsx::log_msg("launch: enlace local FALLO: %s", lerr.c_str());
                abortLaunch(i18n::trf("toast.link_ldn_fail", lerr.c_str()));
                return;
            }
            ldnMyIp_ = myIp;
            if (!host) {
                int a = 0, b = 0, c = 0, d = 0;
                if (sscanf(roomIp.c_str(), "%d.%d.%d.%d", &a, &b, &c, &d) == 4) {
                    ldnHostIp_[0] = a;
                    ldnHostIp_[1] = b;
                    ldnHostIp_[2] = c;
                    ldnHostIp_[3] = d;
                }
            }
            ldnPrevPeer_ = ldn_.peerJoined();
            ldnRefreshMs_ = fsx::monotonic_ms();
            fsx::log_msg("launch: enlace local %s (mi_ip=%s sala=%s)", host ? "sala creada" : "unido a sala",
                         myIp.c_str(), host ? myIp.c_str() : roomIp.c_str());
        } else {
            ldnMyIp_.clear();
            ldnPrevPeer_ = false;
        }
        fsx::log_msg("launch: [2c/9] applyCoreVariables");
        applyCoreVariables();
        fsx::log_msg("launch: [3/9] audio.begin + core.load");
        audio_.begin(32768.0);
        std::string err;
        core_.setControllerLayout(g.consoleId(), input_.padCount());
        if (!core_.load(romData_, g.path, g.coreKind(), err)) {
            abortLaunch(i18n::tr("toast.core_fail"));
            return;
        }
        fsx::log_memory("despues de core.load");
        current_ = &g;
        currentIndex_ = entryIndex;
        lastLaunchResumed_ = false;

        fsx::log_msg("launch: [4/9] ajustando audio al nucleo (%.1f Hz)", core_.sampleRate());
        audio_.begin(core_.sampleRate());
        audioSinkOn_ = false;
        setAudioSinkEnabled(true);

        fsx::log_msg("launch: [5/9] cargando bateria/RTC");
        size_t sz = 0;
        uint8_t* sram = core_.saveRam(sz);
        fsx::log_msg("launch: save RAM=%u bytes, RTC=%u bytes", (unsigned)sz, (unsigned)0);
        if (sram && sz > 0) {
            std::vector<uint8_t> d;
            if (fsx::read_file(savePathFor(g.base, "sav"), d) && d.size() == sz) memcpy(sram, d.data(), sz);
        }
        uint8_t* rtc = core_.rtc(sz);
        if (rtc && sz > 0) {
            std::vector<uint8_t> d;
            if (fsx::read_file(savePathFor(g.base, "rtc"), d) && d.size() == sz) memcpy(rtc, d.data(), sz);
        }
        refreshBatterySnapshots();

        // Online 2-player netplay: for NES/SNES/MD/SMS/GG/Saturn,
        // connection mode Servidor (anfitrion = jugador 1) / Cliente (jugador 2).
        netplaySession_ = false;
        netplayInputsBegun_ = false;
        netplayCapturedFrame_ = -1;
        netplayFrame_ = 0;
        netplayOverlay_.clear();
        netplayWaitLogged_ = false;
        netplay_.stop();
        if (netplaySupported(g)) {
            if (settings_.link_mode == 1 || settings_.link_mode == 2) {
                const bool host = settings_.link_mode == 1;
                const int port = std::max(56400, std::min(settings_.link_port, 56409));
                size_t npSram = 0;
                uint8_t* npSramPtr = core_.saveRam(npSram);
                std::string npErr;
                const std::string ipArg = host ? std::string("0.0.0.0") : linkTargetIp();
                if (!netplay_.start(host ? Netplay::Role::Host : Netplay::Role::Guest, ipArg, port, g.consoleId(),
                                    g.coreKind(), romHash_, g.size, core_.fps(), npSramPtr, npSram, npErr)) {
                    fsx::log_msg("netplay: no se pudo iniciar: %s", npErr.c_str());
                    abortLaunch(i18n::trf("toast.netplay_start_fail", npErr.c_str()));
                    return;
                }
                netplaySession_ = true;
                fsx::log_msg("netplay: modo %s puerto=%d destino=%s ip_local=%s sram=%u B", host ? "servidor (jugador 1)"
                                                                                                 : "cliente (jugador 2)",
                             port, host ? "-" : linkTargetIp().c_str(),
                             host ? (localIp().empty() ? "?" : localIp().c_str()) : "-", (unsigned)npSram);
            } else if (settings_.link_mode >= 3) {
                fsx::log_msg("netplay: modo %d no disponible (use servidor o cliente)", settings_.link_mode);
            } else {
                fsx::log_msg("netplay: desactivado (un jugador)");
            }
        }

        fsx::log_msg("launch: [6/9] textura del fotograma");
        {
            // The texture must match the core's frame size (160x144 for
            // Gambatte, 256x240 for FCEUmm); recreate it when switching systems.
            int fw = core_.frameWidth(), fh = core_.frameHeight();
            if (frameTex_) {
                int tw = 0, th = 0;
                SDL_QueryTexture(frameTex_, nullptr, nullptr, &tw, &th);
                if (tw != fw || th != fh) {
                    SDL_DestroyTexture(frameTex_);
                    frameTex_ = nullptr;
                }
            }
            if (!frameTex_) {
                frameTex_ = SDL_CreateTexture(ren_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, fw, fh);
                if (!frameTex_) {
                    fsx::log_msg("launch: SDL_CreateTexture fallo: %s", SDL_GetError());
                    abortLaunch(i18n::tr("toast.texture_fail"));
                    return;
                }
                SDL_SetTextureBlendMode(frameTex_, SDL_BLENDMODE_NONE);
                fsx::log_msg("launch: frameTex creada (%p, %dx%d)", (void*)frameTex_, fw, fh);
            }
        }

        // A normal launch (A) automatically loads the quick resume state (slot -2)
        // that was created the last time the game was left, if enabled in Settings.
        // (Mupen64Plus-Next refuses retro_unserialize until its emulation
        // coroutine has run once, so N64 gets two warm-up frames before loading.)
        if (core_.isN64()) {
            fsx::log_msg("launch: precalentamiento N64 previo al estado");
            core_.clearButtons();
            core_.runFrame();
            core_.runFrame();
        }
        int resumeSlot = 0;
        if (ra_.hardcoreActive()) {
            // Hardcore RetroAchievements: never restore a save state (it would
            // also allow replaying unlocks); start from a clean power-on.
            fsx::log_msg("launch: RetroAchievements hardcore activo; se inicia sin estado de reanudacion");
        } else if (linkActive() || netplaySession_) {
            // A linked/netplay session must start fresh on both consoles:
            // loading a local quick-resume state would desynchronise them.
            if (netplaySession_) {
                fsx::log_msg("launch: multijugador online (%s) activo; se inicia sin estado de reanudacion",
                             settings_.link_mode == 1 ? "anfitrion, jugador 1" : "invitado, jugador 2");
            } else {
                fsx::log_msg("launch: enlace %s activo; se inicia sin estado de reanudacion",
                             settings_.link_mode == 1 ? "servidor" : settings_.link_mode == 2 ? "cliente"
                                                      : settings_.link_mode == 3 ? "local-sala" : "local-buscar");
            }
        } else if (resume) {
            resumeSlot = -1;
        } else if (settings_.auto_resume && hasResumeState(g)) {
            resumeSlot = -2;
        }
        if (resumeSlot != 0) {
            std::vector<uint8_t> payload;
            const bool stateRead = readSaveState(resumeSlot, payload);
            const bool stateRestored = stateRead && core_.unserialize(payload.data(), payload.size());
            if (stateRestored) {
                lastLaunchResumed_ = true;
                refreshBatterySnapshots();
                fsx::log_msg("launch: %s restaurado para %s",
                             resumeSlot == -1 ? "punto de suspension automatico" : "estado de reanudacion",
                             g.base.c_str());
            } else if (stateRead) {
                fsx::log_msg("launch: estado %s leido (%u bytes) pero el nucleo lo rechazo para %s",
                             resumeSlot == -1 ? "automatico" : "de reanudacion", (unsigned)payload.size(),
                             g.base.c_str());
            } else {
                fsx::log_msg("launch: %s no disponible o incompatible para %s",
                             resumeSlot == -1 ? "punto de suspension automatico" : "estado de reanudacion",
                             g.base.c_str());
            }
        } else if (!linkActive() && !netplaySession_) {
            fsx::log_msg("launch: inicio desde el principio (%s)",
                         settings_.auto_resume ? "sin estado de reanudacion" : "reanudar al abrir desactivado");
        }

        clearRewindSnaps();
        rewindPrev_ = false;
        shader_.resetHistory();
        frameCounter_ = 0;
        fpsFrames_ = 0;
        fpsLastMs_ = fsx::monotonic_ms();
        fpsAvg_ = 0.0;
        fastForward_ = false;
        pauseComboPrev_ = input_.rawHeld(BTN_ZL) && input_.rawHeld(BTN_ZR);
        dpadLogged_ = false;
        playersLoggedMask_ = 0;
        linkConnectedPrev_ = false;
        firstUpdateLoggedMs_ = 0;
        lastFlushMs_ = fsx::monotonic_ms();

        fsx::log_msg("launch: [7/9] fotogramas de precalentamiento");
        if (netplaySession_) {
            // Both consoles must run exactly the same frames from the start:
            // the lockstep netplay loop runs the first frame once connected.
            fsx::log_msg("launch: multijugador online: sin precalentamiento (arranque sincronizado)");
        } else {
            core_.clearButtons();
            core_.runFrame();
            fsx::log_msg("launch: precalentamiento 1/2 OK");
            core_.runFrame();
            fsx::log_msg("launch: precalentamiento 2/2 OK");
        }

        fsx::log_msg("launch: [8/9] audio.resume");
        audio_.setVolume(settings_.volume);
        audio_.resume();
        nextFrame_ = fsx::now_us() / 1000000.0;
        syncActionPrev();
        screen_ = Screen::Game;
        settings_.last_rom = g.base;
        markRecent(g.base);
        settings_save(settings_, configPath());
        fsx::log_msg("launch: [9/9] OK - '%s' en marcha (%s)", g.title.c_str(),
                     lastLaunchResumed_ ? (resume ? "suspend point automatico" : "reanudacion automatica") : "inicio nuevo");
        fsx::log_msg("input: mandos conectados=%d (#1=%s, #2=%s)%s", input_.padCount(), input_.padName(0),
                     input_.padName(1), (g.nes || g.snes || g.isGenesis() || g.n64)
                                            ? ""
                                            : " (solo NES/SNES/Mega Drive/Master System/Game Gear/N64 usan el 2.o mando)");
        fsx::log_memory("juego lanzado");
        if (netplaySession_) {
            const int port = std::max(56400, std::min(settings_.link_port, 56409));
            if (settings_.link_mode == 1) {
                const std::string lip = localIp();
                pushToast(i18n::trf("toast.netplay_host", lip.empty() ? "?" : lip.c_str(), port), 4000);
            } else {
                pushToast(i18n::trf("toast.netplay_client", linkTargetIp().c_str(), port), 4000);
            }
        } else if (linkActive()) {
            if (settings_.link_mode == 1)
                pushToast(i18n::trf("toast.link_server", std::max(56400, std::min(settings_.link_port, 56409))), 4000);
            else if (settings_.link_mode == 2)
                pushToast(i18n::trf("toast.link_client", linkTargetIp().c_str(), settings_.link_port), 4000);
            else if (settings_.link_mode == 3)
                pushToast(i18n::tr("toast.link_ldn_host"), 4200);
            else
                pushToast(i18n::tr("toast.link_ldn_join"), 4200);
        } else if (resume) {
            pushToast(lastLaunchResumed_ ? i18n::tr("toast.resumed") : i18n::tr("toast.no_auto"));
        } else if (lastLaunchResumed_) {
            pushToast(i18n::tr("toast.continuing"));
        }
        // RetroAchievements: after the core + any resume state are ready, hash
        // the ROM and start the asynchronous game load (or store it so RA can
        // pick it up if enabled later from the pause menu).
        ra_.gameStarted(g.consoleId(), romData_);
        fsx::log_memory("despues de iniciar RetroAchievements");
    } catch (const std::exception& e) {
        fsx::log_msg("launch: EXCEPCION: %s", e.what());
        abortLaunch(i18n::trf("toast.launch_error", e.what()));
    } catch (...) {
        fsx::log_msg("launch: EXCEPCION desconocida");
        abortLaunch(i18n::tr("toast.launch_error_unknown"));
    }
}

void App::leaveGameToLibrary(bool saveAuto) {
    fsx::log_msg("app: saliendo del juego (guardar_auto=%d)", saveAuto ? 1 : 0);
    const bool wasNetplay = netplaySession_;
    if (netplay_.isOpen()) {
        netplay_.stop();
        fsx::log_msg("netplay: sesion cerrada");
    }
    if (current_ && core_.loaded()) {
        flushBattery(false);
        if (saveAuto) {
            if (ra_.hardcoreActive()) {
                fsx::log_msg("app: RetroAchievements hardcore activo; no se guardan estados automaticos de %s",
                             current_->base.c_str());
            } else if (linkActive() || wasNetplay) {
                // Linked/netplay sessions only save battery data: the local
                // suspend points hold extra state and are not portable.
                fsx::log_msg("app: %s activo; no se guardan estados automaticos de %s",
                             wasNetplay ? "multijugador online" : "enlace", current_->base.c_str());
            } else {
                // Automatic suspend point (library X "Reanudar") + quick resume state
                // that the next normal launch (A) will load automatically.
                writeSaveState(-1, false);
                writeSaveState(-2, false);
                fsx::log_msg("app: estados automaticos guardados (auto + resume) para %s", current_->base.c_str());
            }
        }
    }
    audio_.pause();
    core_.setAudioSink(nullptr, nullptr);
    audioSinkOn_ = false;
    clearSlotThumbs();
    ra_.gameStopped();
    core_.unload();
    if (ldn_.active()) fsx::log_msg("ldn: cerrando sala local");
    ldn_.stop();
    ldnMyIp_.clear();
    ldnPrevPeer_ = false;
    clearRewindSnaps();
    shader_.resetHistory();
    romData_.clear();
    romData_.shrink_to_fit();
    current_ = nullptr;
    currentIndex_ = -1;
    loadingCore_ = CORE_GAMBATTE;
    linkConnectedPrev_ = false;
    fastForward_ = false;
    netplay_.stop();
    netplaySession_ = false;
    netplayInputsBegun_ = false;
    netplayCapturedFrame_ = -1;
    netplayFrame_ = 0;
    netplayOverlay_.clear();
    netplayWaitLogged_ = false;
    // Back in the library, edits made in Settings during the game were already
    // saved to the game's console profile; restore the library filter profile.
    settings_applyProfile(settings_, settings_.library_filter);
    audio_.setVolume(settings_.volume);
    shader_.resetHistory();
    settings_save(settings_, configPath());
    screen_ = Screen::Library;
    rebuildFiltered(settings_.last_rom);
    fsx::log_memory("de vuelta en la biblioteca");
}

void App::buildPauseBackground() {
    // Blurred, slightly darkened copy of the current frame used behind the
    // pause menu (like the console's suspend-point screen).
    const uint32_t* src = core_.pixels();
    int w = core_.frameWidth(), h = core_.frameHeight();
    if (!src || w <= 0 || h <= 0 || w > 1024 || h > 1024) {
        pauseBg_.clear();
        return;
    }
    pauseBg_.assign(static_cast<size_t>(w) * h, 0);
    for (size_t i = 0; i < pauseBg_.size(); ++i) pauseBg_[i] = src[i] & 0x00FFFFFFu;

    // Three separable box-blur passes (radius 2) in place with ping-pong buffer.
    std::vector<uint32_t> tmp(pauseBg_.size());
    const int R = 2;
    for (int pass = 0; pass < 3; ++pass) {
        // horizontal
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                int r = 0, g = 0, b = 0, cnt = 0;
                for (int dx = -R; dx <= R; ++dx) {
                    int xx = x + dx;
                    if (xx < 0 || xx >= w) continue;
                    uint32_t c = pauseBg_[static_cast<size_t>(y) * w + xx];
                    r += (c >> 16) & 0xFF;
                    g += (c >> 8) & 0xFF;
                    b += c & 0xFF;
                    ++cnt;
                }
                tmp[static_cast<size_t>(y) * w + x] = (static_cast<uint32_t>(r / cnt) << 16) |
                                                      (static_cast<uint32_t>(g / cnt) << 8) |
                                                      static_cast<uint32_t>(b / cnt);
            }
        }
        // vertical
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                int r = 0, g = 0, b = 0, cnt = 0;
                for (int dy = -R; dy <= R; ++dy) {
                    int yy = y + dy;
                    if (yy < 0 || yy >= h) continue;
                    uint32_t c = tmp[static_cast<size_t>(yy) * w + x];
                    r += (c >> 16) & 0xFF;
                    g += (c >> 8) & 0xFF;
                    b += c & 0xFF;
                    ++cnt;
                }
                pauseBg_[static_cast<size_t>(y) * w + x] = (static_cast<uint32_t>(r / cnt) << 16) |
                                                           (static_cast<uint32_t>(g / cnt) << 8) |
                                                           static_cast<uint32_t>(b / cnt);
            }
        }
    }
    if (pauseBgTex_) {
        int tw = 0, th = 0;
        SDL_QueryTexture(pauseBgTex_, nullptr, nullptr, &tw, &th);
        if (tw != w || th != h) {
            SDL_DestroyTexture(pauseBgTex_);
            pauseBgTex_ = nullptr;
        }
    }
    pauseBgW_ = w;
    pauseBgH_ = h;
    if (!pauseBgTex_) {
        pauseBgTex_ = SDL_CreateTexture(ren_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
    }
    if (pauseBgTex_) {
        SDL_SetTextureBlendMode(pauseBgTex_, SDL_BLENDMODE_NONE);
        SDL_UpdateTexture(pauseBgTex_, nullptr, pauseBg_.data(), w * static_cast<int>(sizeof(uint32_t)));
    }
}

void App::refreshSlotThumb(int slot) {
    if (slot < 0 || slot >= kManualSlots) return;
    int idx = slot + 1;
    if (thumbTex_[idx]) {
        SDL_DestroyTexture(thumbTex_[idx]);
        thumbTex_[idx] = nullptr;
    }
    if (current_) thumbTex_[idx] = loadThumbTexture(current_->base, slot);
}

void App::loadSlotThumbs() {
    clearSlotThumbs();
    if (!current_) return;
    for (int slot = 0; slot < kManualSlots; ++slot) thumbTex_[slot + 1] = loadThumbTexture(current_->base, slot);
}

void App::enterPause() {
    fsx::log_msg("app: pausa");
    if (netplaySession_) netplay_.setLocalPaused(true);
    flushBattery(false);
    // Stop any fast-forward in progress before freezing the frame.
    if (fastForward_) {
        fastForward_ = false;
        setAudioSinkEnabled(true);
    }
    rewindOverlayOpen_ = false;
    clearRewindThumbTextures();
    audio_.pause();
    pauseIndex_ = 0;
    pauseSidebar_ = true;
    slotIndex_ = 0;
    buildPauseBackground();
    loadSlotThumbs();
    screen_ = Screen::Pause;
}

void App::resumeFromPause() {
    fsx::log_msg("app: reanudando desde pausa");
    if (netplaySession_) netplay_.setLocalPaused(false);
    clearSlotThumbs();
    audio_.resume();
    nextFrame_ = fsx::now_us() / 1000000.0;
    lastRewindSnapMs_ = fsx::monotonic_ms();
    syncActionPrev();
    // If ZL+ZR are still held on resume, do not open the menu again until released.
    pauseComboPrev_ = input_.rawHeld(BTN_ZL) && input_.rawHeld(BTN_ZR);
    screen_ = Screen::Game;
}

void App::openSettings(Screen origin) {
    settingsOrigin_ = origin;
    settingsSidebar_ = true;
    settingsTab_ = 0;
    settingsIndex_ = 0;
    capturing_ = false;
    repeatDir_ = 0;
    screen_ = Screen::Settings;
}

void App::closeSettings() {
    capturing_ = false;
    repeatDir_ = 0;
    settings_save(settings_, configPath());
    if (settingsOrigin_ == Screen::Pause) {
        screen_ = Screen::Pause;
    } else {
        // The FTP/MTP servers (or the SD card itself) may have added or removed
        // ROMs while Settings was open: rescan so the library is up to date.
        if (ftp_.running() || settings_.ftp_enabled || mtp_.running() || settings_.mtp_enabled) rescanLibrary();
        screen_ = Screen::Library;
    }
}

void App::openConfirm(const std::string& title, const std::string& msg, std::function<void()> onYes,
                      Screen returnTo) {
    confirmTitle_ = title;
    confirmMsg_ = msg;
    confirmAction_ = std::move(onYes);
    confirmReturn_ = returnTo;
    screen_ = Screen::Confirm;
}

void App::startRemap(int action) {
    capturing_ = true;
    captureAction_ = action;
    captureDeadline_ = fsx::monotonic_ms() + 6000;
}

void App::openLogs() {
    logLines_.clear();
    const float kMaxW = 706.0f; // pixels available for log text at FONT_BODY 15
    auto pushWrapped = [this, kMaxW](std::string rest) {
        if (rest.empty()) {
            logLines_.push_back("");
            return;
        }
        bool firstPart = true;
        while (!rest.empty()) {
            float w = gfx_.textWidth(FONT_BODY, 15, rest);
            if (w <= kMaxW) {
                logLines_.push_back(rest);
                break;
            }
            // Binary search the longest prefix that fits.
            size_t lo = 1, hi = rest.size(), best = 1;
            while (lo <= hi) {
                size_t mid = lo + (hi - lo) / 2;
                if (gfx_.textWidth(FONT_BODY, 15, rest.substr(0, mid)) <= kMaxW) {
                    best = mid;
                    lo = mid + 1;
                } else {
                    hi = mid - 1;
                }
            }
            size_t cut = best;
            if (cut < rest.size()) {
                size_t sp = rest.rfind(' ', cut);
                if (sp != std::string::npos && sp > cut / 2) cut = sp;
            }
            std::string part = rest.substr(0, cut);
            while (!part.empty() && part.back() == ' ') part.pop_back();
            logLines_.push_back(firstPart ? part : ("    " + part));
            rest = rest.substr(cut);
            while (!rest.empty() && rest.front() == ' ') rest.erase(rest.begin());
            firstPart = false;
        }
    };
    FILE* f = fopen(fsx::log_path().c_str(), "rb");
    if (f) {
        char buf[2048];
        while (fgets(buf, sizeof(buf), f)) {
            size_t n = strlen(buf);
            while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) buf[--n] = '\0';
            pushWrapped(std::string(buf));
        }
        fclose(f);
    }
    if (logLines_.empty()) logLines_.push_back(i18n::tr("logs.empty"));
    logScroll_ = std::max(0, static_cast<int>(logLines_.size()) - kLogVisibleLines);
    screen_ = Screen::Logs;
    fsx::log_msg("app: visor de registro abierto (%d lineas)", (int)logLines_.size());
}

void App::closeLogs() {
    screen_ = Screen::Settings;
    settingsSidebar_ = false;
    settingsTab_ = 5;
    settingsIndex_ = 4;
}

// ============================================================================
// RetroAchievements integration
// ============================================================================

void App::syncRetroAchievements() {
    std::string host = settings_.ra_host;
    const char* envHost = getenv("RETRO_RA_HOST");
    if (envHost && *envHost) host = envHost;
    ra_.applyConfig(settings_.ra_enabled, settings_.ra_username, settings_.ra_token, settings_.ra_hardcore,
                    settings_.ra_unofficial, host);
}

bool App::importRaAccountFile() {
    // Allows configuring RetroAchievements without typing the token with the
    // controller: copy ra_account.txt (or ra_token.txt) via MTP/FTP to the app
    // folder or the SD root. Format: user and token lines, or key=value lines.
    std::vector<std::string> candidates;
    candidates.push_back(fsx::path_join(fsx::home_dir(), "ra_account.txt"));
    candidates.push_back(fsx::path_join(fsx::home_dir(), "ra_token.txt"));
#ifdef __SWITCH__
    candidates.push_back("sdmc:/ra_account.txt");
    candidates.push_back("sdmc:/ra_token.txt");
#endif
    std::string text;
    std::string usedPath;
    for (const std::string& p : candidates) {
        std::vector<uint8_t> data;
        if (fsx::read_file(p, data) && !data.empty()) {
            text.assign(reinterpret_cast<const char*>(data.data()), data.size());
            usedPath = p;
            break;
        }
    }
    if (usedPath.empty()) {
        fsx::log_msg("ra: no se encontro ra_account.txt ni ra_token.txt");
        return false;
    }
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF)
        text.erase(0, 3);

    std::string user, token;
    std::vector<std::string> positional;
    std::istringstream in(text);
    std::string raw;
    while (std::getline(in, raw)) {
        std::string line = trim_spaces(raw);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) {
            positional.push_back(line);
            continue;
        }
        std::string key = trim_spaces(line.substr(0, eq));
        std::string val = trim_spaces(line.substr(eq + 1));
        for (char& c : key) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (val.size() >= 2 && ((val.front() == '"' && val.back() == '"') ||
                                (val.front() == '\'' && val.back() == '\'')))
            val = val.substr(1, val.size() - 2);
        if (val.empty()) continue;
        if (key == "user" || key == "username" || key == "usuario" || key == "nombre") {
            user = val;
        } else if (key == "token" || key == "api" || key == "api_key" || key == "apikey" || key == "clave" ||
                   key == "token_api") {
            token = val;
        }
    }
    if (user.empty() && token.empty()) {
        if (positional.size() >= 2) {
            user = positional[0];
            token = positional[1];
        } else if (positional.size() == 1) {
            // A single line is the token when the username is already known;
            // otherwise treat it as the username (some other line must hold the token).
            if (!settings_.ra_username.empty()) token = positional[0];
            else user = positional[0];
        }
    }
    if (user.empty()) user = settings_.ra_username;
    if (token.empty()) token = settings_.ra_token;
    if (user.empty() || token.empty()) {
        fsx::log_msg("ra: archivo de cuenta incompleto (%s): hacen falta usuario y token", usedPath.c_str());
        return false;
    }
    settings_.ra_username = user;
    settings_.ra_token = token;
    settings_.ra_enabled = true;
    settings_save(settings_, configPath());
    fsx::log_msg("ra: cuenta importada de %s (usuario='%s', token=%u chars, RetroAchievements activado)",
                 usedPath.c_str(), user.c_str(), (unsigned)token.size());
    return true;
}

void App::onRetroAchievementsReset() {
    if (!core_.loaded() || !current_) return;
    fsx::log_msg("app: reinicio del nucleo solicitado por RetroAchievements (hardcore)");
    core_.reset();
    clearRewindSnaps();
    lastRewindSnapMs_ = 0;
    shader_.resetHistory();
    core_.clearButtons();
    nextFrame_ = fsx::now_us() / 1000000.0;
    if (screen_ == Screen::Game) {
        audio_.begin(core_.sampleRate());
        audioSinkOn_ = false;
        setAudioSinkEnabled(true);
        audio_.resume();
    }
    pushToast(i18n::tr("ra.toast.reset"), 3600);
}

bool App::editTextValue(const char* header, const char* guide, const std::string& current, size_t maxLen,
                        bool password, std::string& out) {
#ifdef __SWITCH__
    SwkbdConfig kbd;
    if (R_FAILED(swkbdCreate(&kbd, 0))) {
        fsx::log_msg("ra: swkbdCreate fallo");
        return false;
    }
    swkbdConfigMakePresetDefault(&kbd);
    if (header && *header) swkbdConfigSetHeaderText(&kbd, header);
    if (guide && *guide) swkbdConfigSetGuideText(&kbd, guide);
    if (!current.empty()) swkbdConfigSetInitialText(&kbd, current.c_str());
    swkbdConfigSetStringLenMax(&kbd, static_cast<u32>(maxLen));
    swkbdConfigSetStringLenMin(&kbd, 0);
    if (password) swkbdConfigSetPasswordFlag(&kbd, 1);
    char buf[256] = {};
    const Result rc = swkbdShow(&kbd, buf, sizeof(buf));
    swkbdClose(&kbd);
    if (R_FAILED(rc)) {
        fsx::log_msg("ra: teclado cancelado o fallo (0x%08X)", static_cast<unsigned>(rc));
        return false;
    }
    out.assign(buf);
    return true;
#else
    (void)header;
    (void)guide;
    (void)current;
    (void)maxLen;
    (void)password;
    (void)out;
    fsx::log_msg("ra: entrada de texto no disponible en el arnes de escritorio (editar config.ini)");
    return false;
#endif
}

void App::refreshAchievementList() {
    achievementTitle_ = ra_.gameTitle();
    if (achievementTitle_.empty() && current_) achievementTitle_ = current_->title;
    achievementSummary_ = ra_.progressText();
    achievementList_ = ra_.achievements();
    const int n = static_cast<int>(achievementList_.size());
    if (achievementSel_ >= n) achievementSel_ = std::max(0, n - 1);
    if (achievementSel_ < 0) achievementSel_ = 0;
}

void App::openAchievements(Screen from) {
    achievementsReturn_ = from;
    achievementSel_ = 0;
    achievementTop_ = 0;
    refreshAchievementList();
    screen_ = Screen::Achievements;
    fsx::log_msg("ra: pantalla de logros abierta (%d logros, '%s')", static_cast<int>(achievementList_.size()),
                 achievementTitle_.c_str());
}

void App::closeAchievements() {
    if (achievementsReturn_ == Screen::Settings) {
        settingsSidebar_ = false;
        screen_ = Screen::Settings;
    } else {
        screen_ = Screen::Pause;
    }
}

void App::updateAchievements() {
    const int n = static_cast<int>(achievementList_.size());
    const float y0 = 176.0f, rowH = 58.0f;
    const int visible = 8;
    if (n == 0) {
        if (tapThisFrame_ || input_.pressed(UB_B) || input_.pressed(UB_A) || input_.pressed(UB_START)) {
            tapThisFrame_ = false;
            closeAchievements();
        }
        return;
    }
    if (tapThisFrame_) {
        tapThisFrame_ = false;
        const float x = tapVx_, y = tapVy_;
        if (x > static_cast<float>(Gfx::VW) - 180.0f && y > 650.0f) {
            closeAchievements();
            return;
        }
        const int row = static_cast<int>(std::floor((y - y0) / rowH));
        if (row >= 0 && row < visible && achievementTop_ + row < n && y >= y0) {
            achievementSel_ = achievementTop_ + row;
        }
        return;
    }
    if (input_.pressed(UB_B)) {
        closeAchievements();
        return;
    }
    if (input_.pressed(UB_Y)) {
        openConfirm(i18n::tr("ra.reset_local.title"), i18n::tr("ra.reset_local.msg"), [this]() {
            if (ra_.resetLocalGameProgress()) {
                // The game is reloaded asynchronously from the now-empty cache;
                // refresh the list as soon as rcheevos finishes loading it.
                achievementReloadPending_ = true;
                pushToast(i18n::tr("ra.reset_local.done"), 3200);
            } else {
                pushToast(i18n::tr("ra.reset_local.fail"), 3200);
            }
            screen_ = Screen::Achievements;
        }, Screen::Achievements);
        return;
    }
    if (input_.pressed(UB_UP)) achievementSel_ = (achievementSel_ + n - 1) % n;
    if (input_.pressed(UB_DOWN)) achievementSel_ = (achievementSel_ + 1) % n;
    if (input_.pressed(UB_L)) achievementSel_ = std::max(0, achievementSel_ - visible);
    if (input_.pressed(UB_R)) achievementSel_ = std::min(n - 1, achievementSel_ + visible);
    if (achievementSel_ < achievementTop_) achievementTop_ = achievementSel_;
    if (achievementSel_ >= achievementTop_ + visible) achievementTop_ = achievementSel_ - visible + 1;
    if (achievementTop_ > std::max(0, n - visible)) achievementTop_ = std::max(0, n - visible);
    if (achievementTop_ < 0) achievementTop_ = 0;
}

void App::quitApp() {
    fsx::log_msg("app: salida solicitada por el usuario");
    settings_save(settings_, configPath());
    quit_ = true;
}

bool App::pendingUpdate() const {
    const std::string p = fsx::path_join(fsx::home_dir(), "retro-online.nro.new");
    return fsx::file_exists(p) && fsx::file_size(p) >= 1024u * 1024u;
}

bool App::runningFromNextNro() const {
    return lower_path_basename(selfPath_) == "retro-online.next.nro";
}

// Runs very early when the app was started from retro-online.next.nro (the
// temporary update NRO). The running file cannot be renamed or deleted, but the
// canonical retro-online.nro is no longer locked: copy the temporary NRO over
// it (via a temp file) and chainload the canonical path. The caller should then
// exit so hbmenu starts the installed NRO. Returns true when exiting to restart.
bool App::finishNextInstallIfNeeded() {
#ifdef __SWITCH__
    const std::string dir = fsx::home_dir();
    const std::string canonical = fsx::path_join(dir, "retro-online.nro");
    const std::string next = fsx::path_join(dir, "retro-online.next.nro");
    const std::string old = fsx::path_join(dir, "retro-online.nro.old");
    const std::string tmp = fsx::path_join(dir, "retro-online.nro.installing");
    const std::string marker = fsx::path_join(dir, "retro-online.update-done");

    if (!runningFromNextNro()) {
        if (fsx::file_exists(marker)) {
            fsx::log_msg("update: limpiando restos de la actualizacion anterior");
            if (fsx::file_exists(next)) {
                const int rc = remove(next.c_str());
                fsx::log_msg("update: borrar %s -> %d (errno=%d)", next.c_str(), rc, errno);
            }
            remove(tmp.c_str());
            remove(marker.c_str());
        }
        return false;
    }

    if (!fsx::file_exists(next) || fsx::file_size(next) < 1024u * 1024u) {
        fsx::log_msg("update: ERROR NRO temporal ausente o demasiado pequeno (%s)", next.c_str());
        return false;
    }
    const uint64_t sz = fsx::file_size(next);
    fsx::log_msg("update: ejecutando NRO temporal de actualizacion ('%s', %llu bytes)", selfPath_.c_str(),
                 (unsigned long long)sz);

    // 1) Copy the running temporary NRO to a non-running temp file.
    remove(tmp.c_str());
    if (!copy_file_stream(next, tmp) || fsx::file_size(tmp) != sz) {
        fsx::log_msg("update: ERROR al copiar el NRO temporal (errno=%d)", errno);
        remove(tmp.c_str());
        return false;
    }

    // 2) Apart (or remove) the old canonical NRO. It is not running now, so
    //    these operations should succeed even though they fail while running it.
    remove(old.c_str());
    if (fsx::file_exists(canonical)) {
        if (rename(canonical.c_str(), old.c_str()) == 0) {
            fsx::log_msg("update: NRO canonico anterior apartado como %s", old.c_str());
        } else {
            fsx::log_msg("update: rename(%s -> %s) fallo (errno=%d); intentando borrar",
                         canonical.c_str(), old.c_str(), errno);
            if (remove(canonical.c_str()) != 0) {
                fsx::log_msg("update: ERROR no se pudo retirar el NRO canonico (errno=%d)", errno);
                remove(tmp.c_str());
                return false;
            }
        }
    }
    if (fsx::file_exists(canonical)) {
        fsx::log_msg("update: ERROR el NRO canonico sigue existiendo");
        remove(tmp.c_str());
        return false;
    }

    // 3) Put the copied NRO in the canonical path.
    if (rename(tmp.c_str(), canonical.c_str()) != 0) {
        fsx::log_msg("update: ERROR rename(%s -> %s) fallo (errno=%d)", tmp.c_str(), canonical.c_str(), errno);
        if (fsx::file_exists(old)) rename(old.c_str(), canonical.c_str());
        remove(tmp.c_str());
        return false;
    }
    fsx::log_msg("update: NRO canonico actualizado (%llu bytes)", (unsigned long long)fsx::file_size(canonical));
    {
        char stamp[32];
        const int n = snprintf(stamp, sizeof(stamp), "%llu\n", (unsigned long long)fsx::unix_now());
        fsx::write_file_atomic(marker, stamp, static_cast<size_t>(n > 0 ? n : 0));
    }

    // 4) Chainload the canonical NRO. The temporary one is cleaned up by the
    //    canonical start (it cannot be deleted while it is executing).
    if (!envHasNextLoad()) {
        fsx::log_msg("update: entorno sin NextLoad; el NRO actualizado se usara al reabrir la app");
        return false;
    }
    const std::string args = "\"" + canonical + "\"";
    const Result rc = envSetNextLoad(canonical.c_str(), args.c_str());
    fsx::log_msg("update: envSetNextLoad(%s, %s) -> 0x%08X", canonical.c_str(), args.c_str(),
                 static_cast<unsigned>(rc));
    if (R_FAILED(rc)) {
        fsx::log_msg("update: no se pudo encadenar el NRO canonico; se usara al reabrir la app");
        return false;
    }
    fsx::log_msg("update: reiniciando en el NRO canonico actualizado");
    return true;
#else
    (void)selfPath_;
    return false;
#endif
}

void App::checkPendingUpdate() {
    if (updatePrompted_) return;
    const uint64_t now = fsx::monotonic_ms();
    if (lastUpdateCheckMs_ != 0 && now < lastUpdateCheckMs_ + 1500) return;
    lastUpdateCheckMs_ = now;
    if (!pendingUpdate()) return;
    updatePrompted_ = true;
    fsx::log_msg("update: retro-online.nro.new detectado; ofreciendo reinicio");
    openConfirm(i18n::tr("update.confirm.title"), i18n::tr("update.confirm.msg"),
                [this]() { applyUpdateAndRestart(); }, Screen::Library);
}

void App::applyUpdateAndRestart() {
    const std::string dir = fsx::home_dir();
    const std::string nro = fsx::path_join(dir, "retro-online.nro");
    const std::string nroNew = fsx::path_join(dir, "retro-online.nro.new");
    const std::string nroOld = fsx::path_join(dir, "retro-online.nro.old");
    const uint64_t sz = fsx::file_size(nroNew);
    fsx::log_msg("update: aplicando actualizacion (%llu bytes)", (unsigned long long) sz);
    if (!fsx::file_exists(nroNew) || sz < 1024u * 1024u) {
        pushToast(i18n::tr("toast.update.none"), 3000);
        return;
    }
    settings_save(settings_, configPath());
#ifdef __SWITCH__
    // On Switch the running NRO cannot be renamed or deleted (fs error 0x2002).
    // Instead, stage the update as a sibling .nro, chainload it through hbmenu,
    // and let its first startup install itself over retro-online.nro.
    const std::string next = fsx::path_join(dir, "retro-online.next.nro");
    remove(next.c_str());
    bool staged = false;
    if (rename(nroNew.c_str(), next.c_str()) == 0) {
        staged = true;
    } else {
        fsx::log_msg("update: rename(%s -> %s) fallo (errno=%d); copiando", nroNew.c_str(), next.c_str(), errno);
        if (copy_file_stream(nroNew, next) && fsx::file_size(next) == sz) {
            remove(nroNew.c_str());
            staged = true;
        } else {
            remove(next.c_str());
        }
    }
    if (!staged) {
        fsx::log_msg("update: ERROR no se pudo preparar el NRO temporal de actualizacion");
        pushToast(i18n::tr("toast.update.failed"), 4000);
        return;
    }
    fsx::log_msg("update: NRO nuevo preparado como %s (%llu bytes)", next.c_str(), (unsigned long long)sz);
    if (!envHasNextLoad()) {
        fsx::log_msg("update: entorno sin NextLoad; no se puede encadenar el NRO temporal");
        if (rename(next.c_str(), nroNew.c_str()) == 0)
            fsx::log_msg("update: NRO nuevo restaurado como .nro.new");
        else
            fsx::log_msg("update: no se pudo restaurar .nro.new (errno=%d)", errno);
        pushToast(i18n::tr("toast.update.failed"), 4000);
        return;
    }
    const std::string args = "\"" + next + "\"";
    const Result rc = envSetNextLoad(next.c_str(), args.c_str());
    fsx::log_msg("update: envSetNextLoad(%s, %s) -> 0x%08X", next.c_str(), args.c_str(),
                 static_cast<unsigned>(rc));
    if (R_FAILED(rc)) {
        fsx::log_msg("update: no se pudo encadenar el NRO temporal");
        if (rename(next.c_str(), nroNew.c_str()) == 0)
            fsx::log_msg("update: NRO nuevo restaurado como .nro.new");
        else
            fsx::log_msg("update: no se pudo restaurar .nro.new (errno=%d)", errno);
        pushToast(i18n::tr("toast.update.failed"), 4000);
        return;
    }
    fsx::log_msg("update: reiniciando en NRO temporal; se instalara en el arranque");
    quit_ = true;
    return;
#endif
    // Desktop harness (and any non-Switch build): the running executable is not
    // locked, so replace retro-online.nro directly.
    remove(nroOld.c_str());
    const bool haveOld = fsx::file_exists(nro);
    bool oldApart = !haveOld;
    if (haveOld) {
        if (rename(nro.c_str(), nroOld.c_str()) == 0) {
            oldApart = true;
            fsx::log_msg("update: NRO actual apartado como %s", nroOld.c_str());
        } else {
            fsx::log_msg("update: rename(%s -> %s) fallo (errno=%d)", nro.c_str(), nroOld.c_str(), errno);
        }
    }
    bool placed = false;
    if (rename(nroNew.c_str(), nro.c_str()) == 0) {
        placed = true;
    } else {
        fsx::log_msg("update: rename(%s -> %s) fallo (errno=%d)", nroNew.c_str(), nro.c_str(), errno);
        // Some filesystems refuse to rename over an existing entry: drop the
        // old file explicitly and retry once.
        if (oldApart || remove(nro.c_str()) == 0) {
            if (rename(nroNew.c_str(), nro.c_str()) == 0) placed = true;
            else fsx::log_msg("update: segundo intento de rename fallo (errno=%d)", errno);
        }
    }
    if (!placed) {
        fsx::log_msg("update: ERROR no se pudo colocar el NRO nuevo");
        if (oldApart && haveOld) {
            if (rename(nroOld.c_str(), nro.c_str()) == 0)
                fsx::log_msg("update: NRO antiguo restaurado");
            else
                fsx::log_msg("update: no se pudo restaurar el NRO antiguo (errno=%d)", errno);
        }
        pushToast(i18n::tr("toast.update.failed"), 4000);
        return;
    }
    fsx::log_msg("update: NRO nuevo colocado (%llu bytes)", (unsigned long long) sz);
    bool canRestart = true;
#ifdef __SWITCH__
    if (!envHasNextLoad()) {
        fsx::log_msg("update: entorno sin NextLoad; no se puede reiniciar automaticamente");
        canRestart = false;
    } else {
        const std::string args = "\"" + nro + "\"";
        const Result rc = envSetNextLoad(nro.c_str(), args.c_str());
        fsx::log_msg("update: envSetNextLoad(%s, %s) -> 0x%08X", nro.c_str(), args.c_str(), (unsigned)rc);
        if (R_FAILED(rc)) canRestart = false;
    }
#endif
    if (!canRestart) {
        fsx::log_msg("update: NRO instalado; se aplicara al reabrir la app");
        pushToast(i18n::tr("toast.update.pending_manual"), 5000);
        return;
    }
    fsx::log_msg("update: NRO instalado; reiniciando para cargar la nueva version");
    quit_ = true;
}

void App::handleException(const char* where, const std::string& what) {
    fsx::log_msg("EXCEPCION en %s: %s", where, what.c_str());
    try {
        if (screen_ == Screen::Game && core_.loaded()) {
            leaveGameToLibrary(false);
        }
        pushToast(i18n::trf("toast.error", what.c_str()), 5000);
    } catch (...) {
        fsx::log_msg("EXCEPCION dentro del manejo de excepciones");
    }
}

void App::shutdown() {
    fsx::log_msg("shutdown: iniciando cierre limpio");
    if (core_.loaded() && current_) {
        flushBattery(false);
        if (ra_.hardcoreActive()) {
            fsx::log_msg("shutdown: RetroAchievements hardcore activo; no se guardan estados automaticos de %s",
                         current_->base.c_str());
        } else if (!linkActive()) {
            writeSaveState(-1, false);
            writeSaveState(-2, false);
            fsx::log_msg("shutdown: estados automaticos guardados (auto + resume) para %s", current_->base.c_str());
        } else {
            fsx::log_msg("shutdown: enlace activo; solo se guarda la bateria de %s", current_->base.c_str());
        }
    }
    ra_.gameStopped();
    ra_.shutdown();
    core_.unload();
    ldn_.stop();
    ftp_.stop();
    mtp_.stop();
    settings_save(settings_, configPath());
    for (auto& g : games_) {
        if (g.cover) SDL_DestroyTexture(g.cover);
        g.cover = nullptr;
    }
    clearSlotThumbs();
    clearRewindSnaps();
    updateKeepAwake(false);
    if (frameTex_) {
        SDL_DestroyTexture(frameTex_);
        frameTex_ = nullptr;
    }
    if (raThumbTex_) {
        SDL_DestroyTexture(raThumbTex_);
        raThumbTex_ = nullptr;
    }
    shader_.shutdown();
    if (pauseBgTex_) {
        SDL_DestroyTexture(pauseBgTex_);
        pauseBgTex_ = nullptr;
    }
    audio_.shutdown();
    input_.shutdown();
    gfx_.shutdown();
    remove(sessionLockPath().c_str());
    fsx::log_msg("shutdown: cerrado limpio, session.lock eliminado");
}

// ============================================================================
// Update
// ============================================================================

void App::update() {
    // Keep the console awake while the MTP server is connected (optional).
    const bool mtpConnected = settings_.mtp_enabled && mtp_.running() && mtp_.state() == MtpServer::Connected;
    updateKeepAwake(settings_.mtp_keep_awake && mtpConnected);
    // RetroAchievements: hand completed HTTP responses to rcheevos on the main
    // thread and queue any unlock/game notifications as toasts.
    ra_.update();
    {
        std::string note;
        while (ra_.takeNotification(note)) raToastQueue_.push_back(note);
    }
    {
        RaUnlockNotice notice;
        while (ra_.takeUnlockNotice(notice)) {
            if (settings_.ra_screenshots && current_ && core_.loaded()) {
                captureUnlockScreenshot(notice);
            }
            raUnlockQueue_.push_back(std::move(notice));
        }
    }
    if (achievementReloadPending_ && ra_.gameLoaded()) {
        achievementReloadPending_ = false;
        if (screen_ == Screen::Achievements) {
            refreshAchievementList();
            achievementSel_ = 0;
            achievementTop_ = 0;
        }
    }
    {
        const uint64_t now = fsx::monotonic_ms();
        if ((raUnlockUntil_ == 0 || now >= raUnlockUntil_) && !raUnlockQueue_.empty()) {
            raUnlock_ = std::move(raUnlockQueue_.front());
            raUnlockQueue_.pop_front();
            raUnlockStart_ = now;
            raUnlockUntil_ = now + 5000;
            if (raThumbTex_) {
                SDL_DestroyTexture(raThumbTex_);
                raThumbTex_ = nullptr;
            }
            if (!raUnlock_.thumb.empty()) {
                raThumbTex_ = gfx_.createTextureFromRGBA(raUnlock_.thumb.data(), raUnlock_.thumb_w,
                                                         raUnlock_.thumb_h);
            }
        }
    }
    if (toastUntil_ != 0 && fsx::monotonic_ms() > toastUntil_) {
        toast_.clear();
        toastUntil_ = 0;
    }
    if ((toast_.empty() || fsx::monotonic_ms() >= toastUntil_) && !raToastQueue_.empty()) {
        pushToast(raToastQueue_.front(), 5200);
        raToastQueue_.pop_front();
    }
    // Online 2-player netplay: advance the connection/handshake in every
    // screen (so a peer leaving while we are in the pause menu is noticed).
    if (netplaySession_ && netplay_.isOpen()) {
        netplay_.poll(fsx::monotonic_ms());
        if (netplay_.hasEnded()) {
            const Netplay::EndReason r = netplay_.endReason();
            const char* key = "toast.netplay_error";
            if (r == Netplay::EndReason::PeerLeft) key = "toast.netplay_peer_left";
            else if (r == Netplay::EndReason::RomMismatch) key = "toast.netplay_rom_mismatch";
            else if (r == Netplay::EndReason::SramMismatch) key = "toast.netplay_sram_mismatch";
            else if (r == Netplay::EndReason::Timeout) key = "toast.netplay_timeout";
            fsx::log_msg("netplay: sesion terminada (motivo=%d)", static_cast<int>(r));
            netplay_.stop();
            leaveGameToLibrary(false);
            pushToast(i18n::tr(key), 3800);
            return;
        }
    }
    float tnx = 0.0f, tny = 0.0f;
    tapThisFrame_ = input_.takeTap(tnx, tny);
    if (tapThisFrame_) {
        tapVx_ = tnx * static_cast<float>(Gfx::VW);
        tapVy_ = tny * static_cast<float>(Gfx::VH);
    }
    if (screen_ == Screen::Settings && capturing_) {
        if (tapThisFrame_) {
            // Tapping cancels a remap capture; mapping is done with a controller button.
            capturing_ = false;
            repeatDir_ = 0;
            tapThisFrame_ = false;
        }
        handleCapture();
        return;
    }
    switch (screen_) {
        case Screen::Splash: updateSplash(); break;
        case Screen::Library: updateLibrary(); break;
        case Screen::Game: updateGame(); break;
        case Screen::Pause: updatePause(); break;
        case Screen::Settings: updateSettings(); break;
        case Screen::Confirm: updateConfirm(); break;
        case Screen::Logs: updateLogs(); break;
        case Screen::Achievements: updateAchievements(); break;
    }
}

void App::updateSplash() {
    uint64_t now = fsx::monotonic_ms();
    if (now - splashStartMs_ > 1500 || tapThisFrame_ || input_.pressed(UB_A) || input_.pressed(UB_B) ||
        input_.pressed(UB_START)) {
        tapThisFrame_ = false;
        screen_ = Screen::Library;
        fsx::log_msg("app: splash -> biblioteca (%d juegos)", (int)games_.size());
    }
}

void App::updateLibrary() {
    checkPendingUpdate();
    if (screen_ != Screen::Library) return;

    // ---- Console dropdown (opened with A on the badge or Y) ----
    if (consoleMenuOpen_) {
        std::vector<int> av = availableConsoles();
        if (av.size() <= 1) {
            closeConsoleMenu();
        } else {
            if (tapThisFrame_) {
                tapThisFrame_ = false;
                const float x = tapVx_, y = tapVy_;
                // Must match renderConsoleMenu() geometry.
                const float px = 120.0f, py = 20.0f, pw = 424.0f, headerH = 44.0f, rowH = 48.0f;
                const float listY = py + headerH;
                if (x >= px && x <= px + pw && y >= listY && y < listY + av.size() * rowH) {
                    int idx = static_cast<int>((y - listY) / rowH);
                    if (idx >= 0 && idx < static_cast<int>(av.size())) {
                        selectConsoleMenuItem(idx);
                        return;
                    }
                }
                closeConsoleMenu();
                fsx::log_msg("library: menu consola cerrado (toque fuera)");
                return;
            }
            int cnt = static_cast<int>(av.size());
            if (input_.pressed(UB_UP)) consoleMenuIndex_ = (consoleMenuIndex_ + cnt - 1) % cnt;
            if (input_.pressed(UB_DOWN)) consoleMenuIndex_ = (consoleMenuIndex_ + 1) % cnt;
            if (input_.pressed(UB_A) || input_.pressed(UB_START)) {
                selectConsoleMenuItem(consoleMenuIndex_);
                return;
            }
            if (input_.pressed(UB_B) || input_.pressed(UB_Y)) {
                closeConsoleMenu();
                fsx::log_msg("library: menu consola cerrado");
                return;
            }
            return;
        }
    }

    // ---- Touch drag / inertia scrolling over the cover grid ----
    const bool touching = input_.touching();
    const float touchVx = input_.touchX() * static_cast<float>(Gfx::VW);
    const float touchVy = input_.touchY() * static_cast<float>(Gfx::VH);
    const uint64_t nowMs = fsx::monotonic_ms();
    int rows = static_cast<int>((filtered_.size() + 3) / 4);
    auto maxScrollFor = [rows]() -> float {
        return std::max(0.0f, 20.0f + rows * 294.0f - 706.0f);
    };
    auto targetScrollForRow = [&maxScrollFor](int r) -> float {
        float t = r > 0 ? 20.0f + r * 294.0f - 170.0f : 0.0f;
        const float ms = maxScrollFor();
        if (t > ms) t = ms;
        if (t < 0.0f) t = 0.0f;
        return t;
    };
    auto clampScroll = [this, &maxScrollFor]() {
        const float ms = maxScrollFor();
        if (scrollY_ < 0.0f) scrollY_ = 0.0f;
        if (scrollY_ > ms) scrollY_ = ms;
    };
    auto finishTouchScroll = [this, rows, &targetScrollForRow]() {
        manualScroll_ = false;
        if (rows <= 0) return;
        int bestRow = 0;
        float bestDist = 1e9f;
        for (int r = 0; r < rows; ++r) {
            float d = fabsf(targetScrollForRow(r) - scrollY_);
            if (d < bestDist) {
                bestDist = d;
                bestRow = r;
            }
        }
        const int n = static_cast<int>(filtered_.size());
        const int idx = std::min(bestRow * 4 + (selected_ % 4), n - 1);
        selected_ = idx;
        selPop_ = 1.0f;
        fsx::log_msg("library: arrastre tactil -> fila %d (juego %d)", bestRow, idx);
    };

    if (!touching) {
        if (libTouchActive_) {
            libTouchActive_ = false;
            if (libDragging_) {
                libDragging_ = false;
                // A drag under Input's tap threshold can still arrive as a tap:
                // never let it launch/select a tile by accident.
                tapThisFrame_ = false;
                const bool canInertia = rows > 0 && static_cast<int>(filtered_.size()) > 0 &&
                                        fabsf(libDragVel_) > 180.0f && (nowMs - libDragLastMs_) < 90;
                if (canInertia) {
                    libInertia_ = true;
                    libInertiaVel_ = libDragVel_;
                    libInertiaLastMs_ = nowMs;
                } else {
                    finishTouchScroll();
                }
            } else if (manualScroll_) {
                // Touch stopped the inertia without dragging: snap to a row.
                finishTouchScroll();
            }
        }
    } else if (!libTouchActive_) {
        // Finger down: grab the list (stop inertia) and remember the origin.
        libTouchActive_ = true;
        libDragging_ = false;
        libInertia_ = false;
        libInertiaVel_ = 0.0f;
        libTouchStartY_ = touchVy;
        libTouchPrevX_ = touchVx;
        libTouchPrevY_ = touchVy;
        libDragVel_ = 0.0f;
        libDragLastMs_ = nowMs;
        libDragFromGrid_ = !sidebarFocus_ && !filtered_.empty() && touchVx >= 104.0f;
    } else if (libDragFromGrid_) {
        float dy = touchVy - libTouchPrevY_;
        uint64_t dtMs = nowMs > libDragLastMs_ ? nowMs - libDragLastMs_ : 0;
        if (!libDragging_ && fabsf(touchVy - libTouchStartY_) > 14.0f) {
            libDragging_ = true;
            manualScroll_ = true;
            libDragVel_ = 0.0f;
            // Include the movement before the threshold so the grid does not jump.
            dy = touchVy - libTouchStartY_;
            dtMs = 16;
        }
        if (libDragging_) {
            scrollY_ -= dy;
            clampScroll();
            if (dtMs > 0) {
                const float v = dy * 1000.0f / static_cast<float>(dtMs);
                libDragVel_ = libDragVel_ * 0.6f + v * 0.4f;
                libDragLastMs_ = nowMs;
            }
            libTouchPrevY_ = touchVy;
        }
    }

    if (libInertia_ && !touching) {
        float dt = static_cast<float>(nowMs > libInertiaLastMs_ ? nowMs - libInertiaLastMs_ : 0) / 1000.0f;
        if (dt > 0.05f) dt = 0.05f;
        libInertiaLastMs_ = nowMs;
        scrollY_ -= libInertiaVel_ * dt;
        const float ms = maxScrollFor();
        bool hitEnd = false;
        if (scrollY_ <= 0.0f) {
            scrollY_ = 0.0f;
            hitEnd = true;
        }
        if (scrollY_ >= ms) {
            scrollY_ = ms;
            hitEnd = true;
        }
        libInertiaVel_ *= powf(0.94f, dt * 60.0f);
        // Keep coasting on the first frame (dt may be 0 ms) until it slows down.
        if (hitEnd || fabsf(libInertiaVel_) < 60.0f) {
            libInertia_ = false;
            libInertiaVel_ = 0.0f;
            finishTouchScroll();
        }
    }

    // Animate the selected tile and smooth scrolling.
    selPop_ += (1.08f - selPop_) * 0.25f;
    int row = selected_ / 4;
    float target = rows > 0 ? targetScrollForRow(row) : 0.0f;
    if (!manualScroll_ && !libDragging_ && !libInertia_) {
        scrollY_ += (target - scrollY_) * 0.22f;
        if (fabsf(target - scrollY_) < 0.3f) scrollY_ = target;
    }

    auto currentBase = [this]() -> std::string {
        if (selected_ >= 0 && selected_ < static_cast<int>(filtered_.size())) return games_[filtered_[selected_]].base;
        return settings_.last_rom;
    };

    if (tapThisFrame_) {
        tapThisFrame_ = false;
        const float x = tapVx_, y = tapVy_;
        if (x < 104.0f) {
            // Sidebar: badge (opens the console dropdown) and the three icons.
            float dx = x - 52.0f, dy = y - 52.0f;
            if (dx * dx + dy * dy <= 34.0f * 34.0f) {
                openConsoleMenu();
                return;
            }
            const float iconY[3] = {474.0f, 540.0f, 606.0f};
            for (int i = 0; i < 3; ++i) {
                if (y >= iconY[i] - 30.0f && y <= iconY[i] + 30.0f && x >= 14.0f && x <= 90.0f) {
                    sidebarFocus_ = false;
                    repeatDir_ = 0;
                    if (i == 2) {
                        openSettings(Screen::Library);
                        return;
                    }
                    std::string keep = currentBase();
                    libraryMode_ = i;
                    rebuildFiltered(keep);
                    scrollY_ = 0.0f;
                    fsx::log_msg("library: modo sidebar (touch) -> %d (%d juegos)", libraryMode_,
                                 (int)filtered_.size());
                    return;
                }
            }
            return;
        }
        // Grid of covers: tap selects; tapping the selected cover launches it.
        if (y < 632.0f) {
            bool wasSidebar = sidebarFocus_;
            sidebarFocus_ = false;
            int n = static_cast<int>(filtered_.size());
            if (n == 0) {
                if (games_.empty()) {
                    rescanLibrary();
                    pushToast(i18n::tr(games_.empty() ? "toast.scan_empty" : "toast.scan_done"));
                }
                return;
            }
            int col = static_cast<int>((x - 104.0f) / 294.0f);
            int row = static_cast<int>((y - 20.0f + scrollY_) / 294.0f);
            if (col >= 0 && col < 4 && row >= 0) {
                int idx = row * 4 + col;
                if (idx >= 0 && idx < n) {
                    if (idx == selected_ && !wasSidebar) {
                        launchGame(filtered_[idx], false);
                    } else {
                        selected_ = idx;
                        selPop_ = 1.0f;
                    }
                }
            }
        }
        return;
    }

    if (sidebarFocus_) {
        // Sidebar items: 0 = console selector (top-left badge), 1 = Biblioteca,
        // 2 = Puntos de suspensión, 3 = Ajustes.
        if (input_.pressed(UB_UP)) sidebarIndex_ = (sidebarIndex_ + 3) % 4;
        if (input_.pressed(UB_DOWN)) sidebarIndex_ = (sidebarIndex_ + 1) % 4;
        if (sidebarIndex_ == 0) {
            // Console badge: Left/Right cycle the available consoles; A opens
            // the visual dropdown instead of cycling (A is "accept").
            if (input_.pressed(UB_LEFT)) {
                cycleConsoleFilter(-1, "flechas");
                return;
            }
            if (input_.pressed(UB_RIGHT)) {
                cycleConsoleFilter(1, "flechas");
                return;
            }
            if (input_.pressed(UB_A) || input_.pressed(UB_START)) {
                openConsoleMenu();
                return;
            }
            if (input_.pressed(UB_B)) sidebarFocus_ = false;
            return;
        }
        if (input_.pressed(UB_RIGHT) || input_.pressed(UB_B)) {
            sidebarFocus_ = false;
            return;
        }
        if (input_.pressed(UB_A)) {
            if (sidebarIndex_ == 3) {
                sidebarFocus_ = false;
                openSettings(Screen::Library);
                return;
            }
            std::string keep = currentBase();
            libraryMode_ = sidebarIndex_ - 1; // 1 -> Biblioteca (0), 2 -> Puntos (1)
            sidebarFocus_ = false;
            rebuildFiltered(keep);
            scrollY_ = 0.0f;
            fsx::log_msg("library: modo sidebar -> %d (%d juegos)", libraryMode_, (int)filtered_.size());
        }
        return;
    }

    if (input_.pressed(UB_B)) {
        quitApp();
        return;
    }
    if (input_.pressed(UB_START)) {
        openSettings(Screen::Library);
        return;
    }

    if (games_.empty()) {
        if (input_.pressed(UB_LEFT)) {
            sidebarFocus_ = true;
            sidebarIndex_ = 1; // Biblioteca
            return;
        }
        if (input_.pressed(UB_A)) {
            fsx::log_msg("library: reescaneando a peticion del usuario");
            rescanLibrary();
            if (games_.empty()) pushToast(i18n::tr("toast.scan_empty"));
            else pushToast(i18n::tr("toast.scan_done"));
        }
        return;
    }

    int n = static_cast<int>(filtered_.size());
    if (n == 0) {
        if (input_.pressed(UB_LEFT)) {
            sidebarFocus_ = true;
            sidebarIndex_ = libraryMode_ + 1;
        }
        if (input_.pressed(UB_Y)) openConsoleMenu();
        return;
    }

    int old = selected_;
    int col = selected_ % 4;
    if (input_.pressed(UB_LEFT)) {
        if (col == 0) {
            sidebarFocus_ = true;
            sidebarIndex_ = libraryMode_ + 1;
            return;
        }
        --selected_;
    }
    if (input_.pressed(UB_RIGHT)) {
        if (selected_ + 1 < n && col < 3) ++selected_;
    }
    if (input_.pressed(UB_UP)) {
        if (selected_ >= 4) selected_ -= 4;
    }
    if (input_.pressed(UB_DOWN)) {
        if (selected_ + 4 < n) selected_ += 4;
    }
    if (input_.pressed(UB_L)) selected_ = std::max(0, selected_ - 8);
    if (input_.pressed(UB_R)) selected_ = std::min(n - 1, selected_ + 8);
    if (selected_ != old && selected_ / 4 != old / 4) selPop_ = 1.0f;

    if (input_.pressed(UB_Y)) {
        openConsoleMenu();
        return;
    }
    if (input_.pressed(UB_ZL)) {
        // Mark / unmark the selected game as favourite (favourites always stay on top).
        std::string base = games_[filtered_[selected_]].base;
        toggleFavorite(base);
        rebuildFiltered(base);
        return;
    }
    if (input_.pressed(UB_A)) {
        launchGame(filtered_[selected_], false);
        return;
    }
    if (input_.pressed(UB_X)) {
        // X toggles A-Z / Recientes directly for the active console profile
        // (no need to open Settings > Biblioteca). A already auto-resumes.
        const std::string keep = currentBase();
        const int owner = settingsOwner();
        settings_.sort_mode = (settings_.sort_mode + 1) % 2;
        settings_commitProfile(settings_, owner);
        settings_save(settings_, configPath());
        rebuildFiltered(keep);
        scrollY_ = 0.0f;
        const char* sortTxt = i18n::tr(settings_.sort_mode == 0 ? "lib.sort.az" : "lib.sort.recent");
        pushToast(i18n::trf("toast.sort_changed", sortTxt), 1200);
        fsx::log_msg("library: orden -> %s (perfil %s)", settings_.sort_mode == 0 ? "A-Z" : "Recientes",
                     consoleKey(owner));
        return;
    }
}

void App::updateFps() {
    uint64_t now = fsx::monotonic_ms();
    ++fpsFrames_;
    if (now - fpsLastMs_ >= 1000) {
        fpsAvg_ = fpsFrames_ * 1000.0 / static_cast<double>(now - fpsLastMs_);
        fpsFrames_ = 0;
        fpsLastMs_ = now;
    }
}

void App::updateGame() {
    if (!current_ || !core_.loaded()) {
        screen_ = Screen::Library;
        return;
    }
    if (firstUpdateLoggedMs_ == 0) {
        firstUpdateLoggedMs_ = fsx::monotonic_ms();
        fsx::log_msg("game: updateGame() por primera vez");
        fsx::log_memory("primer updateGame");
    }

    // ---- NSO-style rewind overlay ----
    // While open the game is frozen; Left/Right (or touch) chooses one of the
    // periodic snapshots shown at the bottom; A restores it, B cancels.
    if (rewindOverlayOpen_) {
        const int rn = static_cast<int>(rewindSnaps_.size());
        const float cardW = 138.0f, gap = 8.0f, cardsY = 554.0f, cardH = 148.0f;
        const float totalW = rn * cardW + (rn > 0 ? (rn - 1) * gap : 0.0f);
        const float x0 = (Gfx::VW - totalW) * 0.5f;
        if (tapThisFrame_) {
            tapThisFrame_ = false;
            const float x = tapVx_, y = tapVy_;
            if (rn > 0 && y >= cardsY && y <= cardsY + cardH) {
                for (int i = 0; i < rn; ++i) {
                    const float cx = x0 + i * (cardW + gap);
                    if (x >= cx && x <= cx + cardW) {
                        rewindIndex_ = i;
                        restoreRewindSnapshot(i);
                        return;
                    }
                }
            }
            closeRewindOverlay(true);
            fsx::log_msg("rewind: cancelado (toque)");
            return;
        }
        if (input_.pressed(UB_LEFT) && rewindIndex_ > 0) --rewindIndex_;
        if (input_.pressed(UB_RIGHT) && rewindIndex_ + 1 < rn) ++rewindIndex_;
        if (input_.pressed(UB_A) || input_.pressed(UB_START)) {
            restoreRewindSnapshot(rewindIndex_);
            return;
        }
        if (input_.pressed(UB_B)) {
            closeRewindOverlay(true);
            fsx::log_msg("rewind: cancelado");
            return;
        }
        return;
    }

    bool held[GA_COUNT];
    for (int i = 0; i < GA_COUNT; ++i) held[i] = mappedHeld(i);
    memcpy(actionPrev_, held, sizeof(held));
    const bool rewindPressed = held[GA_REWIND] && !rewindPrev_;
    rewindPrev_ = held[GA_REWIND];

    // Pause menu: ZL + ZR pressed together (like the official NSO apps).
    // ZR keeps working as fast-forward while held; ZL opens the rewind timeline.
    const bool pauseCombo = input_.rawHeld(BTN_ZL) && input_.rawHeld(BTN_ZR);
    if (pauseCombo && !pauseComboPrev_) {
        pauseComboPrev_ = true;
        enterPause();
        return;
    }
    pauseComboPrev_ = pauseCombo;

    // On Nintendo 64, ZL/ZR are the N64 Z trigger (Z = either trigger, like
    // the official NSO app); rewind/fast-forward are disabled for that core.
    bool ff = held[GA_FASTFORWARD] && !core_.isN64() && !netplaySession_;
    if (ff && (core_.isSnes() || core_.isGba() || core_.isMd() || core_.isVb() || core_.isSaturn())) {
        // On SNES/GBA/Mega Drive/Virtual Boy/Saturn the L/R (and Saturn Z/L)
        // actions are real game buttons. If "fast forward" shares a physical
        // button with one of them, do not also trigger fast-forward from it.
        const int ffb = settings_.btn[GA_FASTFORWARD];
        if (ffb == settings_.btn[GA_L] || ffb == settings_.btn[GA_R]) ff = false;
        if (core_.isSaturn() && (ffb == settings_.btn[GA_Z] || ffb == settings_.btn[GA_SELECT])) ff = false;
    }

    if (ff != fastForward_) {
        fastForward_ = ff;
        if (ff) setAudioSinkEnabled(false);
        else {
            setAudioSinkEnabled(true);
            nextFrame_ = fsx::now_us() / 1000000.0;
            lastRewindSnapMs_ = fsx::monotonic_ms();
        }
    }

    if (rewindPressed && !core_.isN64() && !netplaySession_ && !rewindSnaps_.empty() && !ra_.hardcoreActive()) {
        openRewindOverlay();
        return;
    }

    if (netplaySession_) {
        // Online 2-player netplay: lockstep with input delay; the
        // host applies local inputs to port 0 and remote to port 1, the guest
        // the other way round. Only controller inputs travel over the network.
        const int npPort = std::max(56400, std::min(settings_.link_port, 56409));
        if (!netplay_.isRunning()) {
            if (netplay_.state() == Netplay::State::Listening) {
                const std::string lip = localIp();
                netplayOverlay_ = i18n::trf("game.netplay.host_wait", lip.empty() ? "?" : lip.c_str(), npPort);
            } else if (netplay_.state() == Netplay::State::Connecting) {
                netplayOverlay_ = i18n::trf("game.netplay.connecting", linkTargetIp().c_str(), npPort);
            } else {
                netplayOverlay_ = i18n::tr("game.netplay.handshake");
            }
            if (input_.pressed(UB_B)) {
                fsx::log_msg("netplay: cancelado antes de conectar");
                leaveGameToLibrary(false);
                pushToast(i18n::tr("toast.netplay_cancelled"), 2600);
                return;
            }
            // Poll the socket every ~1 ms until the frame deadline: the
            // handshake PING/PONG then measures the real RTT instead of one
            // quantised to the 60 Hz UI loop.
            const double target = nextFrame_;
            for (;;) {
                netplay_.poll(fsx::monotonic_ms());
                if (netplay_.hasEnded() || netplay_.isRunning()) break;
                double now = fsx::now_us() / 1000000.0;
                if (now >= target) break;
                double rem = target - now;
                if (rem > 0.0025) SDL_Delay(static_cast<Uint32>(rem * 1000.0 - 1.0));
                else SDL_Delay(1);
            }
            {
                double now = fsx::now_us() / 1000000.0;
                if (now - nextFrame_ > 0.25) nextFrame_ = now;
                nextFrame_ += 1.0 / core_.fps();
            }
            return;
        }
        if (netplay_.remotePaused()) {
            // The other player is in its pause menu: hold this console frozen.
            netplayOverlay_ = i18n::tr("game.netplay.remote_paused");
            netplayWaitLogged_ = false;
            paceFrame();
            return;
        }
        if (!netplayInputsBegun_) {
            std::vector<uint8_t> sramOverride;
            if (netplay_.takeSramOverride(sramOverride)) {
                size_t dstSize = 0;
                uint8_t* dst = core_.saveRam(dstSize);
                if (dst && dstSize == sramOverride.size()) {
                    memcpy(dst, sramOverride.data(), dstSize);
                    // Keep lastBattery_ as the guest's previous save on purpose:
                    // the periodic flush then writes the host's save to the
                    // guest's .sav file as well (host save is authoritative).
                    fsx::log_msg("netplay: SRAM del anfitrion aplicada (%u bytes)", (unsigned)dstSize);
                    pushToast(i18n::tr("toast.netplay_sram_applied"), 3200);
                } else {
                    fsx::log_msg("netplay: no se pudo aplicar la SRAM (destino %u, recibida %u)", (unsigned)dstSize,
                                 (unsigned)sramOverride.size());
                }
            }
            const uint16_t initialMask = buildLocalPadMask(held);
            netplay_.beginInputs(initialMask);
            netplayInputsBegun_ = true;
            netplayFrame_ = 0;
            netplayCapturedFrame_ = -1;
            nextFrame_ = fsx::now_us() / 1000000.0;
            fsx::log_msg("netplay: entradas iniciadas (jugador %d, retraso %d frames)", netplay_.playerIndex() + 1,
                         netplay_.inputDelay());
            pushToast(i18n::trf("toast.netplay_connected", netplay_.playerIndex() + 1), 3200);
        }
        if (netplayCapturedFrame_ != static_cast<int>(netplayFrame_)) {
            netplay_.captureAndSend(buildLocalPadMask(held));
            netplayCapturedFrame_ = static_cast<int>(netplayFrame_);
        }
        if (!netplay_.frameReady()) {
            // Remote input for this frame has not arrived yet: block and poll
            // for it instead of dropping the frame. A short wait just runs the
            // frame a few ms late with no overlay; waits longer than 100 ms
            // show the overlay and return to the UI loop so it can render and
            // keep processing input. Sustained waits make Netplay add one
            // frame of input buffer automatically.
            const uint64_t waitStart = fsx::monotonic_ms();
            bool ready = false;
            for (;;) {
                netplay_.poll(fsx::monotonic_ms());
                if (netplay_.frameReady()) {
                    ready = true;
                    break;
                }
                if (netplay_.hasEnded() || netplay_.remotePaused()) break;
                if (fsx::monotonic_ms() - waitStart >= 100) break;
                SDL_Delay(1);
            }
            const uint64_t waitedMs = fsx::monotonic_ms() - waitStart;
            if (waitedMs > 0 && ready) netplay_.reportStall(waitedMs);
            if (!ready) {
                if (!netplay_.hasEnded() && !netplay_.remotePaused()) {
                    netplayOverlay_ = i18n::tr("game.netplay.waiting_data");
                    if (!netplayWaitLogged_) {
                        netplayWaitLogged_ = true;
                        fsx::log_msg("netplay: esperando entrada remota para el fotograma %u", netplayFrame_);
                    }
                }
                return;
            }
            // Ran late after a micro-stall: re-anchor the pacing so the next
            // frames do not burst to catch up.
            const double nowAfterWait = fsx::now_us() / 1000000.0;
            if (nowAfterWait > nextFrame_ + 0.002) nextFrame_ = nowAfterWait;
        }
        netplayOverlay_.clear();
        netplayWaitLogged_ = false;
        uint16_t localMask = 0, remoteMask = 0;
        netplay_.takeInputs(localMask, remoteMask);
        const int localPort = netplay_.playerIndex(); // 0 = host (P1), 1 = guest (P2)
        core_.clearButtons();
        applyPadMask(localPort, localMask);
        applyPadMask(1 - localPort, remoteMask);
        ++netplayFrame_;
    } else {
    core_.clearButtons();
    if (core_.isN64()) {
        // Nintendo 64 mapping (Mupen64Plus-Next, mupen64plus-alt-map=enabled):
        //   per-console actions A/B/Z/L/R/Start/C-up/C-down (all remappable in
        //   Settings > Controles for the N64 profile), left stick -> N64 stick,
        //   right stick -> C buttons, D-pad -> D-pad.
        const int dead = 3200; // ~10 % stick dead zone
        auto axisVal = [dead](float v) -> int {
            int a = static_cast<int>(v * 32767.0f);
            if (a < -32768) a = -32768;
            if (a > 32767) a = 32767;
            return (a > -dead && a < dead) ? 0 : a;
        };
        auto sendPad = [&](int port, bool pad1) {
            auto btnHeld = [&](int action) {
                return pad1 ? input_.rawHeldPad(port, settings_.btn[action]) : input_.rawHeld(settings_.btn[action]);
            };
            auto raw = [&](int b) { return pad1 ? input_.rawHeldPad(port, b) : input_.rawHeld(b); };
            core_.setButton(port, RETRO_DEVICE_ID_JOYPAD_UP, raw(SDL_CONTROLLER_BUTTON_DPAD_UP));
            core_.setButton(port, RETRO_DEVICE_ID_JOYPAD_DOWN, raw(SDL_CONTROLLER_BUTTON_DPAD_DOWN));
            core_.setButton(port, RETRO_DEVICE_ID_JOYPAD_LEFT, raw(SDL_CONTROLLER_BUTTON_DPAD_LEFT));
            core_.setButton(port, RETRO_DEVICE_ID_JOYPAD_RIGHT, raw(SDL_CONTROLLER_BUTTON_DPAD_RIGHT));
            core_.setButton(port, RETRO_DEVICE_ID_JOYPAD_B, btnHeld(GA_GB_A));       // N64 A
            core_.setButton(port, RETRO_DEVICE_ID_JOYPAD_Y, btnHeld(GA_GB_B));       // N64 B
            core_.setButton(port, RETRO_DEVICE_ID_JOYPAD_START, btnHeld(GA_START));  // Start
            core_.setButton(port, RETRO_DEVICE_ID_JOYPAD_L2, btnHeld(GA_Z));         // N64 Z
            core_.setButton(port, RETRO_DEVICE_ID_JOYPAD_SELECT, btnHeld(GA_L));     // N64 L
            core_.setButton(port, RETRO_DEVICE_ID_JOYPAD_R2, btnHeld(GA_R));         // N64 R
            core_.setButton(port, RETRO_DEVICE_ID_JOYPAD_X, btnHeld(GA_TURBO_A));    // C-Up
            core_.setButton(port, RETRO_DEVICE_ID_JOYPAD_A, btnHeld(GA_TURBO_B));    // C-Down
            const int lx = axisVal(input_.stickX(port));
            const int ly = axisVal(input_.stickY(port));
            const int rx = axisVal(input_.rightStickX(port));
            const int ry = axisVal(input_.rightStickY(port));
            core_.setAxis(port, RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_X, lx);
            core_.setAxis(port, RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_Y, ly);
            core_.setAxis(port, RETRO_DEVICE_INDEX_ANALOG_RIGHT, RETRO_DEVICE_ID_ANALOG_X, rx);
            core_.setAxis(port, RETRO_DEVICE_INDEX_ANALOG_RIGHT, RETRO_DEVICE_ID_ANALOG_Y, ry);
            return lx || ly || rx || ry || btnHeld(GA_GB_A) || btnHeld(GA_GB_B) || btnHeld(GA_START) ||
                   btnHeld(GA_Z) || btnHeld(GA_L) || btnHeld(GA_R) || btnHeld(GA_TURBO_A) || btnHeld(GA_TURBO_B);
        };
        for (int p = 0; p < Input::kMaxPads; ++p) {
            if (p > 0 && !input_.connected(p)) continue;
            const bool any = sendPad(p, p > 0);
            if (any && !(playersLoggedMask_ & (1u << p))) {
                playersLoggedMask_ |= static_cast<uint8_t>(1u << p);
                fsx::log_msg("input: jugador %d activo (mando #%d: %s)", p + 1, p + 1, input_.padName(p));
            }
        }
    } else {
        // Generic pad mapping for players 1..4. Player 1 uses the UI-held
        // actions (keyboard fallback included); players 2..4 come from their
        // own controllers with the same per-console remappable layout.
        const bool smsGg = current_ && (current_->sms || current_->gg);
        const bool fourPads = input_.padCount() >= 3;
        auto applyPad = [&](int corePort, int pad, bool primary) -> bool {
            auto act = [&](int action) {
                return primary ? held[action] : input_.rawHeldPad(pad, settings_.btn[action]);
            };
            auto dpad = [&](UiButton ub, int sdlButton) {
                return primary ? input_.held(ub) : input_.rawHeldPad(pad, sdlButton);
            };
            const bool dUp = dpad(UB_UP, SDL_CONTROLLER_BUTTON_DPAD_UP);
            const bool dDown = dpad(UB_DOWN, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
            const bool dLeft = dpad(UB_LEFT, SDL_CONTROLLER_BUTTON_DPAD_LEFT);
            const bool dRight = dpad(UB_RIGHT, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
            core_.setButton(corePort, RETRO_DEVICE_ID_JOYPAD_UP, dUp);
            core_.setButton(corePort, RETRO_DEVICE_ID_JOYPAD_DOWN, dDown);
            core_.setButton(corePort, RETRO_DEVICE_ID_JOYPAD_LEFT, dLeft);
            core_.setButton(corePort, RETRO_DEVICE_ID_JOYPAD_RIGHT, dRight);
            if (primary && !dpadLogged_ && (dUp || dDown || dLeft || dRight)) {
                dpadLogged_ = true;
                fsx::log_msg("game: cruceta enviada al nucleo (arriba=%d abajo=%d izq=%d der=%d)", dUp ? 1 : 0,
                             dDown ? 1 : 0, dLeft ? 1 : 0, dRight ? 1 : 0);
            }
            const bool a = act(GA_GB_A), b = act(GA_GB_B);
            if (smsGg) {
                core_.setButton(corePort, RETRO_DEVICE_ID_JOYPAD_B, a); // button 1
                core_.setButton(corePort, RETRO_DEVICE_ID_JOYPAD_A, b); // button 2
            } else {
                core_.setButton(corePort, RETRO_DEVICE_ID_JOYPAD_A, a);
                core_.setButton(corePort, RETRO_DEVICE_ID_JOYPAD_B, b);
            }
            const bool start = act(GA_START), select = act(GA_SELECT);
            core_.setButton(corePort, RETRO_DEVICE_ID_JOYPAD_START, start);
            core_.setButton(corePort, RETRO_DEVICE_ID_JOYPAD_SELECT, select);
            bool any = dUp || dDown || dLeft || dRight || a || b || start || select;
            if (!core_.isVb()) {
                const bool x = act(GA_TURBO_A), y = act(GA_TURBO_B);
                core_.setButton(corePort, RETRO_DEVICE_ID_JOYPAD_X, x);
                core_.setButton(corePort, RETRO_DEVICE_ID_JOYPAD_Y, y);
                any = any || x || y;
            }
            if (core_.isSnes() || core_.isGba() || core_.isMd() || core_.isVb() || core_.isGw() ||
                core_.isPokeMini() || core_.isSaturn()) {
                const bool l = act(GA_L), r = act(GA_R);
                core_.setButton(corePort, RETRO_DEVICE_ID_JOYPAD_L, l);
                core_.setButton(corePort, RETRO_DEVICE_ID_JOYPAD_R, r);
                any = any || l || r;
            }
            if (core_.isSaturn()) {
                const bool z = act(GA_Z);
                core_.setButton(corePort, RETRO_DEVICE_ID_JOYPAD_L2, z);
                core_.setButton(corePort, RETRO_DEVICE_ID_JOYPAD_R2, select);
                any = any || z;
            }
            return any;
        };
        applyPad(0, 0, true);
        if (core_.isNes() || core_.isSnes() || core_.isMd()) {
            // NES: Four Score maps pads 1..4 to libretro ports 0..3.
            // SNES: Multitap on port 1 maps pads 1..4 to ports 0..3; port 2
            //       (libretro port 4) mirrors pad 2 for standard 2P games.
            // MD:   Teamplayer (3+ pads) maps pads 1..4 to ports 0..3 and
            //       port 2 (libretro port 4) mirrors pad 2; with 1-2 pads the
            //       two console ports are libretro ports 0..1.
            // SMS:  Master Tap (3+ pads) maps pads 1..4 to ports 0..3.
            for (int p = 1; p < Input::kMaxPads; ++p) {
                if (!input_.connected(p)) continue;
                if (current_ && current_->gg) break;
                const bool any = applyPad(p, p, false);
                if (p == 1 && (core_.isSnes() || (core_.isMd() && !(current_ && current_->sms)) ||
                               (core_.isMd() && current_ && current_->sms && fourPads))) {
                    if (core_.isSnes() || fourPads) applyPad(4, p, false);
                }
                if (any && !(playersLoggedMask_ & (1u << p))) {
                    playersLoggedMask_ |= static_cast<uint8_t>(1u << p);
                    fsx::log_msg("input: jugador %d activo (mando #%d: %s)", p + 1, p + 1, input_.padName(p));
                }
            }
        }
    }
    } // !netplaySession_

    int frames = ff ? 4 : 1;
    for (int i = 0; i < frames; ++i) {
        core_.runFrame();
        ra_.onFrame();
        ++frameCounter_;
        if (frameCounter_ == 1) {
            fsx::log_msg("game: primer retro_run() completado (pixeles=%p, %dx%d)", (const void*)core_.pixels(),
                         core_.frameWidth(), core_.frameHeight());
        }
    }
    updateFps();

    if (linkActive()) {
        if (settings_.link_mode >= 3) {
            const uint64_t nowMs = fsx::monotonic_ms();
            if (nowMs - ldnRefreshMs_ >= 500) {
                ldnRefreshMs_ = nowMs;
                ldn_.refresh();
                const bool peer = ldn_.peerJoined();
                if (peer != ldnPrevPeer_) {
                    ldnPrevPeer_ = peer;
                    fsx::log_msg("enlace local: %s (nodos=%d)",
                                 peer ? "la otra consola esta en la sala" : "la otra consola salio de la sala",
                                 ldn_.nodes());
                    pushToast(i18n::tr(peer ? "toast.link_ldn_peer" : "toast.link_ldn_lost"), 2600);
                }
            }
        }
        bool lc = core_.linkConnected();
        if (lc != linkConnectedPrev_) {
            linkConnectedPrev_ = lc;
            fsx::log_msg("enlace: %s", lc ? "conectado con la otra consola" : "desconectado");
            pushToast(i18n::tr(lc ? "toast.link_connected" : "toast.link_lost"), 3000);
        }
    }

    if (frameCounter_ > 0 && frameCounter_ % 600 == 0) {
        fsx::log_memory("juego en marcha");
    }

    // NSO-style rewind: capture a state + screenshot every ~2 s (kept in RAM).
    // N64 has no rewind; Saturn states exceed kMaxRewindStateBytes (~4.6 MB),
    // so serializing them every 2 s would only waste CPU (they are skipped).
    // Netplay disables rewind (restoring a local snapshot would desync).
    if (!ff && !core_.isN64() && !core_.isSaturn() && !netplaySession_ && !ra_.hardcoreActive()) {
        const uint64_t snapNowMs = fsx::monotonic_ms();
        if (lastRewindSnapMs_ == 0 || snapNowMs - lastRewindSnapMs_ >= kRewindSnapIntervalMs) {
            lastRewindSnapMs_ = snapNowMs;
            std::vector<uint8_t> st;
            if (core_.serialize(st) && !st.empty() && st.size() <= kMaxRewindStateBytes) {
                std::vector<uint8_t> th = captureThumbRgb();
                if (!th.empty()) {
                    RewindSnapshot snap;
                    snap.state = std::move(st);
                    snap.thumb = std::move(th);
                    const uint32_t* px = core_.pixels();
                    const int pw = core_.frameWidth(), ph = core_.frameHeight();
                    const int pitch = core_.framePitch() / 4;
                    if (px && pw > 0 && ph > 0 && pitch >= pw) {
                        snap.preview.resize(static_cast<size_t>(pw) * ph);
                        for (int y = 0; y < ph; ++y)
                            memcpy(&snap.preview[static_cast<size_t>(y) * pw], px + static_cast<size_t>(y) * pitch,
                                   static_cast<size_t>(pw) * sizeof(uint32_t));
                        snap.previewW = pw;
                        snap.previewH = ph;
                    }
                    snap.timeMs = snapNowMs;
                    rewindSnaps_.push_back(std::move(snap));
                    if (static_cast<int>(rewindSnaps_.size()) > kMaxRewindSnaps) rewindSnaps_.erase(rewindSnaps_.begin());
                }
            }
        }
    }

    uint64_t nowMs = fsx::monotonic_ms();
    if (nowMs - lastFlushMs_ > 5000) flushBattery(false);

    if (!ff) paceFrame();
}

void App::pauseActivate(int idx) {
    switch (idx) {
        case 0:
            resumeFromPause();
            break;
        case 1:
        case 2:
            if (netplaySession_) {
                pushToast(i18n::tr("toast.netplay_no_states"));
                break;
            }
            if (ra_.hardcoreActive()) {
                pushToast(i18n::tr("ra.hardcore_block"), 3000);
                break;
            }
            pauseSidebar_ = false;
            break;
        case 3:
            if (netplaySession_) {
                pushToast(i18n::tr("toast.netplay_no_states"));
                break;
            }
            openConfirm(i18n::tr("confirm.reset.title"), i18n::tr("confirm.reset.msg"),
                        [this]() {
                            fsx::log_msg("app: juego reiniciado");
                            // A reset starts a fresh game: discard the quick resume state so
                            // the next launch does not bring the old position back.
                            if (current_) {
                                remove(statePathFor(current_->base, -2).c_str());
                                remove(thumbPathFor(current_->base, -2).c_str());
                            }
                            core_.reset();
                            ra_.notifyCoreReset();
                            clearRewindSnaps();
                            lastRewindSnapMs_ = 0;
                            shader_.resetHistory();
                            core_.clearButtons();
                            nextFrame_ = fsx::now_us() / 1000000.0;
                            audio_.begin(core_.sampleRate());
                            audioSinkOn_ = false;
                            setAudioSinkEnabled(true);
                            core_.runFrame();
                            core_.runFrame();
                            audio_.resume();
                            clearSlotThumbs();
                            syncActionPrev();
                            screen_ = Screen::Game;
                            pushToast(i18n::tr("toast.reset_done"));
                        },
                        Screen::Pause);
            break;
        case 4:
            openAchievements(Screen::Pause);
            break;
        case 5:
            openSettings(Screen::Pause);
            break;
        case 6:
            leaveGameToLibrary(true);
            pushToast(i18n::tr(ra_.hardcoreActive() ? "toast.exited_hardcore" : "toast.saved_exit"));
            break;
        default:
            break;
    }
}

void App::slotActivate(int slot) {
    if (!current_) return;
    if (slot < 0 || slot >= kManualSlots) return;
    if (netplaySession_) {
        pushToast(i18n::tr("toast.netplay_no_states"));
        return;
    }
    if (ra_.hardcoreActive()) {
        pushToast(i18n::tr("ra.hardcore_block"), 3000);
        return;
    }
    slotIndex_ = slot;
    if (pauseIndex_ == 1) {
        // Load.
        if (!slotExists(current_->base, slot)) {
            pushToast(i18n::tr("toast.slot_empty"));
            return;
        }
        std::vector<uint8_t> payload;
        if (!readSaveState(slot, payload)) {
            pushToast(i18n::tr("toast.state_bad"));
            return;
        }
        fsx::log_msg("app: cargando estado ranura %d", slot);
        if (!core_.unserialize(payload.data(), payload.size())) {
            fsx::log_msg("app: el nucleo rechazo el estado de la ranura %d (%u bytes)", slot,
                         (unsigned)payload.size());
            pushToast(i18n::tr("toast.state_rejected"));
            return;
        }
        refreshBatterySnapshots();
        ra_.notifyCoreReset();
        clearRewindSnaps();
        lastRewindSnapMs_ = 0;
        shader_.resetHistory();
        frameCounter_ = 0;
        clearSlotThumbs();
        nextFrame_ = fsx::now_us() / 1000000.0;
        pauseSidebar_ = true;
        audio_.resume();
        syncActionPrev();
        screen_ = Screen::Game;
        pushToast(i18n::trf("toast.state_loaded", slot_label(slot).c_str()));
        return;
    }

    if (pauseIndex_ == 2) {
        // Create (save).
        if (slotExists(current_->base, slot)) {
            std::string msg = i18n::trf("confirm.overwrite.msg", slot_label(slot).c_str());
            openConfirm(i18n::tr("confirm.overwrite.title"), msg,
                        [this, slot]() {
                            if (writeSaveState(slot, true)) refreshSlotThumb(slot);
                            // Always leave the confirmation dialog, whether the write worked or not.
                            pauseSidebar_ = true;
                            screen_ = Screen::Pause;
                        },
                        Screen::Pause);
        } else {
            if (writeSaveState(slot, true)) {
                refreshSlotThumb(slot);
                pauseSidebar_ = true;
            }
        }
    }
}

void App::updatePause() {
    // Left column: 0 Continuar, 1 Cargar, 2 Crear, 3 Reiniciar, 4 Logros, 5 Ajustes, 6 Salir.
    // Right column: the 4 suspend point cards (focus when pauseSidebar_ == false).
    if (tapThisFrame_) {
        tapThisFrame_ = false;
        const float x = tapVx_, y = tapVy_;
        if (x < 650.0f) {
            // Left menu entries.
            const float startY = 200.0f, stepY = 64.0f;
            int item = static_cast<int>(std::floor((y - (startY - 6.0f)) / stepY));
            if (item >= 0 && item < kPauseItems) {
                float top = startY - 6.0f + item * stepY;
                if (y >= top && y <= top + 56.0f && x >= 16.0f) {
                    pauseIndex_ = item;
                    pauseSidebar_ = true;
                    repeatDir_ = 0;
                    pauseActivate(item);
                    return;
                }
            }
        } else {
            // Suspend point cards.
            const float cx = 700.0f, cw = 534.0f, ch = 118.0f, gap = 13.0f, y0 = 78.0f;
            int slot = static_cast<int>(std::floor((y - y0) / (ch + gap)));
            if (slot >= 0 && slot < kManualSlots) {
                float sy = y0 + slot * (ch + gap);
                if (x >= cx && x <= cx + cw && y >= sy && y <= sy + ch) {
                    pauseIndex_ = (pauseIndex_ == 2) ? 2 : 1;
                    slotIndex_ = slot;
                    pauseSidebar_ = false;
                    slotActivate(slot);
                    return;
                }
            }
        }
        // Top-left "P1 / Retro Online" area resumes (same as B).
        if (x < 330.0f && y < 130.0f) {
            resumeFromPause();
            return;
        }
        return;
    }

    if (pauseSidebar_) {
        if (input_.pressed(UB_B) || input_.pressed(UB_ZR)) {
            resumeFromPause();
            return;
        }
        if (input_.pressed(UB_UP)) pauseIndex_ = (pauseIndex_ + kPauseItems - 1) % kPauseItems;
        if (input_.pressed(UB_DOWN)) pauseIndex_ = (pauseIndex_ + 1) % kPauseItems;
        bool wantsSlots = pauseIndex_ == 1 || pauseIndex_ == 2;
        if (input_.pressed(UB_RIGHT) && wantsSlots) {
            pauseSidebar_ = false;
            return;
        }
        if (wantsSlots) slotIndex_ = std::min(slotIndex_, kManualSlots - 1);
        if (!input_.pressed(UB_A)) return;
        pauseActivate(pauseIndex_);
        return;
    }

    // Focus on the suspend point cards.
    if (input_.pressed(UB_B) || input_.pressed(UB_ZR) || input_.pressed(UB_LEFT)) {
        pauseSidebar_ = true;
        return;
    }
    if (input_.pressed(UB_UP)) slotIndex_ = (slotIndex_ + kManualSlots - 1) % kManualSlots;
    if (input_.pressed(UB_DOWN)) slotIndex_ = (slotIndex_ + 1) % kManualSlots;
    if (!input_.pressed(UB_A) || !current_) return;
    slotActivate(slotIndex_);
}

void App::updateConfirm() {
    if (tapThisFrame_) {
        tapThisFrame_ = false;
        const float bx = 320.0f, by = 232.0f, bw = 640.0f, bh = 256.0f;
        if (tapVy_ >= by + bh - 72.0f && tapVy_ <= by + bh - 6.0f) {
            if (tapVx_ >= bx + 18.0f && tapVx_ <= bx + 310.0f) {
                // A: yes / continue.
                auto fn = confirmAction_;
                confirmAction_ = nullptr;
                if (fn) fn();
            } else if (tapVx_ > bx + 310.0f && tapVx_ <= bx + bw - 18.0f) {
                // B: no / go back.
                screen_ = confirmReturn_;
                if (screen_ == Screen::Pause) pauseSidebar_ = true;
            }
        }
        return;
    }
    if (input_.pressed(UB_B)) {
        screen_ = confirmReturn_;
        if (screen_ == Screen::Pause) pauseSidebar_ = true;
        return;
    }
    if (input_.pressed(UB_A)) {
        auto fn = confirmAction_;
        confirmAction_ = nullptr;
        if (fn) fn();
    }
}

void App::updateLogs() {
    int total = static_cast<int>(logLines_.size());
    int maxScroll = std::max(0, total - kLogVisibleLines);
    if (tapThisFrame_) {
        tapThisFrame_ = false;
        const float x = tapVx_, y = tapVy_;
        if (x > static_cast<float>(Gfx::VW) - 180.0f && y > 650.0f) {
            closeLogs();
            return;
        }
        if (x >= 480.0f) {
            if (y < 360.0f) logScroll_ = std::max(0, logScroll_ - kLogVisibleLines);
            else logScroll_ = std::min(maxScroll, logScroll_ + kLogVisibleLines);
        }
        return;
    }
    if (input_.pressed(UB_UP)) logScroll_ = std::max(0, logScroll_ - 1);
    if (input_.pressed(UB_DOWN)) logScroll_ = std::min(maxScroll, logScroll_ + 1);
    if (input_.pressed(UB_L)) logScroll_ = std::max(0, logScroll_ - kLogVisibleLines);
    if (input_.pressed(UB_R)) logScroll_ = std::min(maxScroll, logScroll_ + kLogVisibleLines);
    if (input_.pressed(UB_B) || input_.pressed(UB_START)) closeLogs();
}

// ============================================================================
// Settings model
// ============================================================================

int App::languageIndex(const std::string& code) const {
    std::vector<std::string> langs = i18n::languages();
    for (int i = 0; i < static_cast<int>(langs.size()); ++i) {
        if (langs[i] == code) return i;
    }
    return 0;
}

const char* App::settingsTabName(int tab) const {
    static const char* kKeys[kSettingsTabs] = {"settings.tab.0", "settings.tab.1", "settings.tab.2",
                                                "settings.tab.3", "settings.tab.4", "settings.tab.5",
                                                "settings.tab.6", "settings.tab.7"};
    if (tab < 0 || tab >= kSettingsTabs) return "";
    return i18n::tr(kKeys[tab]);
}

int App::settingsItemCount(int tab) const {
    switch (tab) {
        case 0: return 5; // Pantalla: escala, shader, intensidad, ghosting, mostrar FPS
        case 1: return 2;
        case 2: return 1;
        case 3: return static_cast<int>(consoleActionList(settingsOwner()).size());
        case 4: return 2;
        case 5: return 11; // Sistema: idioma, reanudar, FTP, MTP, ver/borrar log, ultima sesion, dir. FTP, aplicar actualizacion, estado MTP, evitar espera con MTP
        case 7: return 11; // RetroAchievements: activar, usuario, token, hardcore, no oficiales, capturas, estado, progreso, ver logros, reconectar, importar archivo
        default: return 8; // Enlace: modo, puerto, 4 octetos de IP, IP local y estado local (LDN)
    }
}

std::string App::settingsItemLabel(int tab, int i) const {
    switch (tab) {
        case 0:
            switch (i) {
                case 0: return i18n::tr("settings.item.scale");
                case 1: return i18n::tr("settings.item.shader");
                case 2: return i18n::tr("settings.item.intensity");
                case 3: return i18n::tr("settings.item.ghost");
                case 4: return i18n::tr("settings.item.showfps");
                default: return i18n::tr("settings.item.ghost");
            }
        case 1:
            return i18n::tr(i == 0 ? "settings.item.palette" : "settings.item.colorcorr");
        case 2:
            return i18n::tr("settings.item.volume");
        case 3: {
            const auto& list = consoleActionList(settingsOwner());
            if (i < 0 || i >= static_cast<int>(list.size())) return "";
            return consoleActionLabel(settingsOwner(), list[i]);
        }
        case 4:
            return i18n::tr(i == 0 ? "settings.item.sort" : "settings.item.onlyfav");
        case 5:
            switch (i) {
                case 0: return i18n::tr("settings.item.language");
                case 1: return i18n::tr("settings.item.autoresume");
                case 2: return i18n::tr("settings.item.ftpserver");
                case 3: return i18n::tr("settings.item.mtpserver");
                case 4: return i18n::tr("settings.item.viewlog");
                case 5: return i18n::tr("settings.item.clearlog");
                case 6: return i18n::tr("settings.item.lastsession");
                case 7: return i18n::tr("settings.item.ftpaddr");
                case 8: return i18n::tr("settings.item.applyupdate");
                case 9: return i18n::tr("settings.item.mtpstatus");
                case 10: return i18n::tr("settings.item.keepawake");
                default: return i18n::tr("settings.item.mtpstatus");
            }
        case 7:
            switch (i) {
                case 0: return i18n::tr("ra.item.enabled");
                case 1: return i18n::tr("ra.item.username");
                case 2: return i18n::tr("ra.item.token");
                case 3: return i18n::tr("ra.item.hardcore");
                case 4: return i18n::tr("ra.item.unofficial");
                case 5: return i18n::tr("ra.item.screenshots");
                case 6: return i18n::tr("ra.item.status");
                case 7: return i18n::tr("ra.item.progress");
                case 8: return i18n::tr("ra.item.view");
                case 9: return i18n::tr("ra.item.reconnect");
                default: return i18n::tr("ra.item.import");
            }
        default:
            // Enlace
            switch (i) {
                case 0: return i18n::tr("settings.item.linkmode");
                case 1: return i18n::tr("settings.item.linkport");
                case 2: return i18n::tr("settings.item.linkip1");
                case 3: return i18n::tr("settings.item.linkip2");
                case 4: return i18n::tr("settings.item.linkip3");
                case 5: return i18n::tr("settings.item.linkip4");
                case 6: return i18n::tr("settings.item.linklocalip");
                default: return i18n::tr("settings.item.ldnstate");
            }
    }
}

std::string App::settingsItemValue(int tab, int i) const {
    switch (tab) {
        case 0:
            switch (i) {
                case 0: return i18n::tr(kScaleLabels[settings_.scale_mode]);
                case 1: return i18n::tr(kShaderLabels[settings_.shader]);
                case 2: {
                    char buf[16];
                    snprintf(buf, sizeof(buf), "%d%%", settings_.shader_intensity);
                    return buf;
                }
                case 3: return i18n::tr(kGhostLabels[settings_.ghost]);
                case 4: return i18n::tr(settings_.show_fps ? "common.yes" : "common.no");
                default: return i18n::tr(kGhostLabels[settings_.ghost]);
            }
        case 1:
            if (i == 0) return i18n::tr(kPalettes[settings_.color_preset].label);
            return i18n::tr(kColorCorrLabels[settings_.color_correction]);
        case 2: {
            char buf[16];
            snprintf(buf, sizeof(buf), "%d%%", settings_.volume);
            return buf;
        }
        case 3: {
            const auto& list = consoleActionList(settingsOwner());
            if (i < 0 || i >= static_cast<int>(list.size())) return "?";
            return controller_button_name(settings_.btn[list[i]]);
        }
        case 4:
            if (i == 0)
                return i18n::tr(settings_.sort_mode == 0 ? "settings.value.az" : "settings.value.recent");
            return i18n::tr(settings_.favorites_only ? "common.yes" : "common.no");
        case 5:
            switch (i) {
                case 0: return i18n::language_name(settings_.language);
                case 1: return i18n::tr(settings_.auto_resume ? "common.yes" : "common.no");
                case 2: return i18n::tr(settings_.ftp_enabled ? "common.on" : "common.off");
                case 3: return i18n::tr(settings_.mtp_enabled ? "common.on" : "common.off");
                case 4: return i18n::tr("common.open");
                case 5: return i18n::tr("common.delete");
                case 6: return i18n::tr(previousCrash_ ? "settings.value.crash" : "settings.value.clean");
                case 7: return ftpAddress();
                case 8: return i18n::tr(pendingUpdate() ? "settings.value.update.ready" : "settings.value.update.none");
                case 9: return mtpStatusText();
                case 10: return i18n::tr(settings_.mtp_keep_awake ? "common.yes" : "common.no");
                default: return mtpStatusText();
            }
        case 7:
            switch (i) {
                case 0: return i18n::tr(settings_.ra_enabled ? "common.on" : "common.off");
                case 1:
                    return settings_.ra_username.empty() ? std::string(i18n::tr("ra.value.notset"))
                                                         : settings_.ra_username;
                case 2:
                    return settings_.ra_token.empty() ? std::string(i18n::tr("ra.value.notset"))
                                                       : std::string(i18n::tr("ra.value.configured"));
                case 3: return i18n::tr(settings_.ra_hardcore ? "common.yes" : "common.no");
                case 4: return i18n::tr(settings_.ra_unofficial ? "common.yes" : "common.no");
                case 5: return i18n::tr(settings_.ra_screenshots ? "common.yes" : "common.no");
                case 6: return ra_.statusText();
                case 7: return ra_.progressText();
                case 8: return i18n::tr("common.open");
                case 9: return i18n::tr("ra.value.reconnect");
                default: return i18n::tr("ra.value.import");
            }
        default:
            switch (i) {
                case 0:
                    return i18n::tr(linkModeKey(settings_.link_mode));
                case 1: return std::to_string(settings_.link_port);
                case 2:
                case 3:
                case 4:
                case 5:
                    // Server IP octets: only used by the LAN/internet client (mode 2).
                    if (settings_.link_mode >= 3) return "-";
                    return std::to_string(settings_.link_ip[i - 2]);
                case 6: {
                    if (settings_.link_mode >= 3) return ldnMyIp_.empty() ? std::string("-") : ldnMyIp_;
                    std::string ip = localIp();
                    return ip.empty() ? std::string(i18n::tr("link.ip_unknown")) : ip;
                }
                default:
                    return ldnStatusText();
            }
    }
}

void App::afterSettingChanged(bool coreChanged) {
    // Store the effective values into the profile being edited: the running
    // game's console (settings opened from pause), the active console filter
    // (settings opened from the library) or the global "Todas" profile.
    settings_commitProfile(settings_, settingsOwner());
    settings_save(settings_, configPath());
    if (coreChanged && core_.loaded()) applyCoreVariables();
}

void App::settingsAdjust(int tab, int i, int dir) {
    bool coreChanged = false;
    bool resort = false;
    std::string keep;
    if (selected_ >= 0 && selected_ < static_cast<int>(filtered_.size()) &&
        filtered_[selected_] >= 0 && filtered_[selected_] < static_cast<int>(games_.size())) {
        keep = games_[filtered_[selected_]].base;
    }
    switch (tab) {
        case 0:
            if (i == 0) settings_.scale_mode = (settings_.scale_mode + dir + kScaleCount) % kScaleCount;
            else if (i == 1) settings_.shader = (settings_.shader + dir + kShaderCount) % kShaderCount;
            else if (i == 2) {
                int v = settings_.shader_intensity + dir * 10;
                if (v < 0) v = 100;
                if (v > 100) v = 0;
                settings_.shader_intensity = v;
            } else if (i == 3) {
                settings_.ghost = (settings_.ghost + dir + kGhostCount) % kGhostCount;
            } else if (i == 4) {
                settings_.show_fps = !settings_.show_fps;
            }
            shader_.resetHistory();
            break;
        case 1:
            if (i == 0) settings_.color_preset = (settings_.color_preset + dir + kPaletteCount) % kPaletteCount;
            else settings_.color_correction = (settings_.color_correction + dir + kColorCorrCount) % kColorCorrCount;
            coreChanged = true;
            break;
        case 2: {
            int v = settings_.volume + dir * 10;
            if (v < 0) v = 100;
            if (v > 100) v = 0;
            settings_.volume = v;
            audio_.setVolume(v);
            break;
        }
        case 4:
            if (i == 0) settings_.sort_mode = (settings_.sort_mode + dir + 2) % 2;
            else settings_.favorites_only = !settings_.favorites_only;
            resort = true;
            break;
        case 5:
            if (i == 0) {
                std::vector<std::string> langs = i18n::languages();
                if (!langs.empty()) {
                    int idx = languageIndex(settings_.language);
                    idx = (idx + dir + static_cast<int>(langs.size())) % static_cast<int>(langs.size());
                    settings_.language = langs[idx];
                    i18n::set_language(settings_.language);
                    pushToast(i18n::tr("toast.lang_changed"));
                }
            } else if (i == 1) {
                settings_.auto_resume = !settings_.auto_resume;
            } else if (i == 2) {
                settings_.ftp_enabled = !settings_.ftp_enabled;
                if (syncFtpServer()) {
                    pushToast(i18n::tr(settings_.ftp_enabled ? "toast.ftp_on" : "toast.ftp_off"), 1800);
                } else {
                    settings_.ftp_enabled = false;
                    pushToast(i18n::trf("toast.ftp_fail", ftp_.lastError().c_str()), 3200);
                }
            } else if (i == 3) {
                settings_.mtp_enabled = !settings_.mtp_enabled;
                if (syncMtpServer()) {
                    pushToast(i18n::tr(settings_.mtp_enabled ? "toast.mtp_on" : "toast.mtp_off"), 1800);
                } else {
                    settings_.mtp_enabled = false;
                    pushToast(i18n::trf("toast.mtp_fail", mtp_.lastError().c_str()), 3600);
                }
            } else if (i == 10) {
                settings_.mtp_keep_awake = !settings_.mtp_keep_awake;
                fsx::log_msg("settings: evitar espera con MTP=%d", settings_.mtp_keep_awake ? 1 : 0);
            }
            break;
        case 6:
            // Enlace: modo (0..4), puerto (56400..56409), IP del servidor (4 octetos, solo modos 1/2).
            if (i == 0) settings_.link_mode = (settings_.link_mode + dir + 5) % 5;
            else if (i == 1) settings_.link_port = 56400 + ((settings_.link_port - 56400 + dir + 10) % 10);
            else if (i >= 2 && i <= 5 && settings_.link_mode <= 2) {
                int k = i - 2;
                int v = settings_.link_ip[k] + dir;
                if (v < 0) v = 255;
                if (255 < v) v = 0;
                settings_.link_ip[k] = v;
            }
            coreChanged = true;
            break;
        case 7:
            if (i == 0) settings_.ra_enabled = !settings_.ra_enabled;
            else if (i == 3) settings_.ra_hardcore = !settings_.ra_hardcore;
            else if (i == 4) settings_.ra_unofficial = !settings_.ra_unofficial;
            else if (i == 5) {
                settings_.ra_screenshots = !settings_.ra_screenshots;
                fsx::log_msg("ra: capturas al desbloquear=%d", settings_.ra_screenshots ? 1 : 0);
            }
            break;
        default: break;
    }
    afterSettingChanged(coreChanged);
    if (tab == 7) syncRetroAchievements();
    if (resort) {
        rebuildFiltered(keep);
        scrollY_ = 0.0f;
    }
}

void App::settingsActivate(int tab, int i) {
    if (tab == 7) {
        if (i == 1) {
            std::string value = settings_.ra_username;
            if (editTextValue(i18n::tr("ra.edit.user_header"), i18n::tr("ra.edit.user_guide"), value, 40, false,
                              value)) {
                settings_.ra_username = trim_spaces(value);
                fsx::log_msg("ra: usuario configurado ('%s')", settings_.ra_username.c_str());
                afterSettingChanged(false);
                syncRetroAchievements();
            }
        } else if (i == 2) {
            std::string value = settings_.ra_token;
            if (editTextValue(i18n::tr("ra.edit.token_header"), i18n::tr("ra.edit.token_guide"), value, 64, true,
                              value)) {
                settings_.ra_token = trim_spaces(value);
                fsx::log_msg("ra: token configurado (%u caracteres)", (unsigned)settings_.ra_token.size());
                afterSettingChanged(false);
                syncRetroAchievements();
            }
        } else if (i == 8) {
            openAchievements(Screen::Settings);
        } else if (i == 9) {
            if (!settings_.ra_enabled) {
                pushToast(i18n::tr("ra.status.off"), 2200);
            } else if (settings_.ra_username.empty() || settings_.ra_token.empty()) {
                pushToast(i18n::tr("ra.status.unconfigured"), 2600);
            } else {
                ra_.reconnect();
                pushToast(i18n::tr("ra.toast.reconnect"), 2000);
            }
        } else if (i == 10) {
            if (importRaAccountFile()) {
                afterSettingChanged(false);
                syncRetroAchievements();
                pushToast(i18n::trf("ra.toast.imported", settings_.ra_username.c_str()), 3200);
            } else {
                pushToast(i18n::tr("ra.toast.import_fail"), 3600);
            }
        }
        return;
    }
    if (tab != 5) return;
    if (i == 4) {
        openLogs();
    } else if (i == 5) {
        fsx::log_clear();
        pushToast(i18n::tr("toast.log_cleared"));
    } else if (i == 8) {
        if (pendingUpdate()) {
            openConfirm(i18n::tr("update.confirm.title"), i18n::tr("update.confirm.msg"),
                        [this]() { applyUpdateAndRestart(); }, Screen::Settings);
        } else {
            pushToast(i18n::tr("toast.update.none"), 2600);
        }
    }
}

bool App::syncFtpServer() {
    if (settings_.ftp_enabled) {
        if (ftp_.running()) return true;
        std::string root;
#ifdef __SWITCH__
        root = "sdmc:/";
#else
        const char* env = getenv("RETRO_FTP_ROOT");
        root = (env && *env) ? env : fsx::home_dir();
#endif
        if (ftp_.start(5000, root)) {
            const std::string ip = localIp();
            fsx::log_msg("ftp: servidor iniciado en puerto %u raiz=%s ip=%s", (unsigned)ftp_.port(), root.c_str(),
                         ip.empty() ? "?" : ip.c_str());
            return true;
        }
        fsx::log_msg("ftp: ERROR al iniciar: %s", ftp_.lastError().c_str());
        return false;
    }
    if (ftp_.running()) {
        ftp_.stop();
        fsx::log_msg("ftp: servidor detenido");
    }
    return true;
}

std::string App::ftpAddress() const {
    if (!settings_.ftp_enabled) return "-";
    const std::string ip = localIp();
    if (ip.empty()) return i18n::tr("ftp.no_ip");
    char buf[64];
    snprintf(buf, sizeof(buf), "ftp://%s:%u", ip.c_str(), (unsigned)ftp_.port());
    return buf;
}

bool App::syncMtpServer() {
    if (settings_.mtp_enabled) {
        if (mtp_.running()) return true;
#ifdef __SWITCH__
        const std::string root = "sdmc:";
#else
        // Desktop harness: the loopback transport (host/mtp_usb_loopback.cpp).
        const char* env = getenv("RETRO_MTP_ROOT");
        std::string root = (env && *env) ? env : fsx::home_dir();
        for (char& c : root) {
            if (c == '\\') c = '/';
        }
#endif
        std::string err;
        if (mtp_.start(root, std::string("Retro Online ") + kAppVersion, &err)) {
            lastMtpError_.clear();
            return true;
        }
        fsx::log_msg("mtp: ERROR al iniciar: %s", err.c_str());
        lastMtpError_ = err;
        return false;
    }
    if (mtp_.running()) mtp_.stop();
    lastMtpError_.clear();
    return true;
}

std::string App::mtpStatusText() const {
    if (!settings_.mtp_enabled) return "-";
    switch (mtp_.state()) {
        case MtpServer::Connected: {
            const char* sp = MtpServer::speedName(mtp_.speed());
            return i18n::trf("mtp.state.connected", sp[0] ? sp : "USB");
        }
        case MtpServer::Failed:
            return lastMtpError_.empty() ? std::string(i18n::tr("mtp.state.failed")) : lastMtpError_;
        default: return i18n::tr("mtp.state.waiting");
    }
}

void App::handleCapture() {
    uint64_t now = fsx::monotonic_ms();
    if (now >= captureDeadline_) {
        capturing_ = false;
        pushToast(i18n::tr("toast.remap_timeout"));
        return;
    }
    int b = input_.lastPressedButton();
    if (b < 0) return;
    const int old = settings_.btn[captureAction_];
    // Only resolve duplicates among the buttons the current console actually
    // uses (hidden actions of other consoles must not steal/swap bindings).
    const auto& list = consoleActionList(settingsOwner());
    for (int a : list) {
        if (a != captureAction_ && settings_.btn[a] == b) settings_.btn[a] = old;
    }
    settings_.btn[captureAction_] = b;
    capturing_ = false;
    settings_commitProfile(settings_, settingsOwner());
    settings_save(settings_, configPath());
    pushToast(i18n::trf("toast.assigned", controller_button_name(b)));
    fsx::log_msg("app: accion %d remapeada al boton %d", captureAction_, b);
}

void App::updateSettings() {
    // Right panel geometry: rx=528, rw=704, rows start at y=132 with a
    // 4 px gap between rows (box height = rowH - 4), matching renderSettings().
    const float kRx = 528.0f, kRw = 704.0f, kRowsY = 132.0f;
    // Map a point to the selector row under it (right panel). Returns the row
    // index or -1, and sets dir to -1 (left 30% of the row) or +1 (rest).
    auto selectorRowAt = [this, kRx, kRw, kRowsY](float x, float y, int& tab, int& row, int& dir) -> bool {
        tab = settingsTab_;
        if (x < kRx || x > kRx + kRw) return false;
        int cnt = settingsItemCount(tab);
        float rowH = cnt > 8 ? 48.0f : 52.0f, boxH = rowH - 4.0f;
        int r = static_cast<int>(std::floor((y - kRowsY) / rowH));
        if (r < 0 || r >= cnt) return false;
        float top = kRowsY + r * rowH;
        if (y < top || y > top + boxH) return false;
        // Rows that are actions / info / remap are not selectors.
        if (tab == 3) return false;
        if (tab == 5 && r >= 4 && r <= 9) return false;
        if (tab == 6 && r >= 6) return false;
        if (tab == 7 && (r == 1 || r == 2 || r >= 6)) return false;
        row = r;
        dir = (x < kRx + kRw * 0.30f) ? -1 : 1;
        return true;
    };

    if (tapThisFrame_) {
        tapThisFrame_ = false;
        repeatDir_ = 0;
        const float x = tapVx_, y = tapVy_;
        if (x > static_cast<float>(Gfx::VW) - 180.0f && y > 650.0f) {
            // Rightmost bottom hint: B "Atras/Volver".
            if (!settingsSidebar_) settingsSidebar_ = true;
            else closeSettings();
            return;
        }
        // Controles view tabs (Lista / Diagrama) at the top-right of the panel.
        if (settingsTab_ == 3 && y >= 26.0f && y <= 70.0f && x >= 1056.0f && x <= 1240.0f) {
            const bool wantDiagram = x >= 1148.0f;
            if (wantDiagram != controlsDiagram_) {
                controlsDiagram_ = wantDiagram;
                settingsIndex_ = 0;
                fsx::log_msg("settings: controles vista %s", controlsDiagram_ ? "diagrama" : "lista");
            }
            settingsSidebar_ = false;
            return;
        }
        if (x < 480.0f) {
            // Red category panel: tap a category to open it.
            const float navStart = 208.0f, navH = 50.0f;
            int r = static_cast<int>(std::floor((y - navStart) / navH));
            if (r >= 0 && r < kSettingsTabs) {
                float top = navStart + r * navH;
                if (y >= top && y <= top + 46.0f) {
                    settingsTab_ = r;
                    settingsIndex_ = 0;
                    settingsSidebar_ = false;
                    return;
                }
            }
            return;
        }
        int tab = -1, row = -1, dir = 0;
        if (selectorRowAt(x, y, tab, row, dir)) {
            settingsSidebar_ = false;
            settingsIndex_ = row;
            settingsAdjust(tab, row, dir);
            return;
        }
        // Action rows / remap / diagram / info in the right panel.
        tab = settingsTab_;
        if (tab == 3 && controlsDiagram_) {
            int action = -1;
            if (controlDiagramHit(settingsOwner(), x, y, action)) {
                const auto& list = consoleActionList(settingsOwner());
                for (int k = 0; k < static_cast<int>(list.size()); ++k) {
                    if (list[k] == action) {
                        settingsSidebar_ = false;
                        settingsIndex_ = k;
                        startRemap(action);
                        break;
                    }
                }
            }
            return;
        }
        int cnt = settingsItemCount(tab);
        float rowH = cnt > 8 ? 48.0f : 52.0f, boxH = rowH - 4.0f;
        if (x >= kRx && x <= kRx + kRw) {
            int r = static_cast<int>(std::floor((y - kRowsY) / rowH));
            if (r >= 0 && r < cnt) {
                float top = kRowsY + r * rowH;
                if (y >= top && y <= top + boxH) {
                    settingsSidebar_ = false;
                    settingsIndex_ = r;
                    if (tab == 3) {
                        const auto& list = consoleActionList(settingsOwner());
                        if (r >= 0 && r < static_cast<int>(list.size())) startRemap(list[r]);
                    } else if (tab == 5 && (r == 4 || r == 5 || r == 8)) {
                        settingsActivate(tab, r);
                    } else if (tab == 7 && (r == 1 || r == 2 || r == 8 || r == 9 || r == 10)) {
                        settingsActivate(tab, r);
                    }
                }
            }
        }
        return;
    }

    // Touch-hold on a selector row repeats the adjustment (useful for IP octets).
    if (input_.touching()) {
        float x = input_.touchX() * static_cast<float>(Gfx::VW);
        float y = input_.touchY() * static_cast<float>(Gfx::VH);
        int tab = -1, row = -1, dir = 0;
        if (selectorRowAt(x, y, tab, row, dir)) {
            uint64_t now = fsx::monotonic_ms();
            if (row == touchHoldRow_ && dir == touchHoldDir_) {
                if (now >= touchRepeatNextMs_) {
                    settingsAdjust(tab, row, dir);
                    touchRepeatNextMs_ = now + 55;
                }
            } else {
                touchHoldRow_ = row;
                touchHoldDir_ = dir;
                touchRepeatNextMs_ = now + 420;
            }
        } else {
            touchHoldRow_ = -1;
            touchHoldDir_ = 0;
        }
    } else {
        touchHoldRow_ = -1;
        touchHoldDir_ = 0;
    }

    // Controles: X switches between the list and the controller diagram.
    if (settingsTab_ == 3 && input_.pressed(UB_X)) {
        controlsDiagram_ = !controlsDiagram_;
        settingsSidebar_ = false;
        settingsIndex_ = 0;
        repeatDir_ = 0;
        fsx::log_msg("settings: controles vista %s", controlsDiagram_ ? "diagrama" : "lista");
        return;
    }

    if (input_.pressed(UB_L)) {
        settingsTab_ = (settingsTab_ + kSettingsTabs - 1) % kSettingsTabs;
        settingsIndex_ = 0;
        repeatDir_ = 0;
        return;
    }
    if (input_.pressed(UB_R)) {
        settingsTab_ = (settingsTab_ + 1) % kSettingsTabs;
        settingsIndex_ = 0;
        repeatDir_ = 0;
        return;
    }
    if (settingsSidebar_) {
        if (input_.pressed(UB_UP)) {
            settingsTab_ = (settingsTab_ + kSettingsTabs - 1) % kSettingsTabs;
            settingsIndex_ = 0;
        }
        if (input_.pressed(UB_DOWN)) {
            settingsTab_ = (settingsTab_ + 1) % kSettingsTabs;
            settingsIndex_ = 0;
        }
        if (input_.pressed(UB_RIGHT) || input_.pressed(UB_A)) {
            settingsSidebar_ = false;
            settingsIndex_ = 0;
            repeatDir_ = 0;
        }
        if (input_.pressed(UB_B)) closeSettings();
        return;
    }

    if (input_.pressed(UB_B)) {
        settingsSidebar_ = true;
        repeatDir_ = 0;
        return;
    }

    // Controles in diagram mode: spatial navigation between console buttons.
    if (settingsTab_ == 3 && controlsDiagram_) {
        const auto& list = consoleActionList(settingsOwner());
        const int cnt3 = static_cast<int>(list.size());
        if (settingsIndex_ < 0 || settingsIndex_ >= cnt3) settingsIndex_ = 0;
        int wantDir = -1;
        if (input_.pressed(UB_RIGHT)) wantDir = 0;
        else if (input_.pressed(UB_LEFT)) wantDir = 1;
        else if (input_.pressed(UB_DOWN)) wantDir = 2;
        else if (input_.pressed(UB_UP)) wantDir = 3;
        if (wantDir >= 0 && cnt3 > 1) {
            std::vector<ControlDiagramButton> buttons;
            buildControlDiagram(settingsOwner(), buttons);
            const int curAction = list[settingsIndex_];
            float cx = 0.0f, cy = 0.0f;
            bool haveCur = false;
            for (const auto& b : buttons) {
                if (b.action == curAction) {
                    cx = b.x;
                    cy = b.y;
                    haveCur = true;
                    break;
                }
            }
            int bestAction = curAction;
            float bestScore = 1e9f;
            if (haveCur) {
                for (const auto& b : buttons) {
                    if (b.action < 0 || b.action == curAction) continue;
                    const float dx = b.x - cx, dy = b.y - cy;
                    float primary = 0.0f, secondary = 0.0f;
                    if (wantDir == 0) { primary = dx; secondary = fabsf(dy); if (dx <= 8.0f) continue; }
                    else if (wantDir == 1) { primary = -dx; secondary = fabsf(dy); if (dx >= -8.0f) continue; }
                    else if (wantDir == 2) { primary = dy; secondary = fabsf(dx); if (dy <= 8.0f) continue; }
                    else { primary = -dy; secondary = fabsf(dx); if (dy >= -8.0f) continue; }
                    const float score = primary + secondary * 2.2f;
                    if (score < bestScore) {
                        bestScore = score;
                        bestAction = b.action;
                    }
                }
            }
            for (int k = 0; k < cnt3; ++k) {
                if (list[k] == bestAction) {
                    settingsIndex_ = k;
                    break;
                }
            }
        }
        if (input_.pressed(UB_A)) startRemap(list[settingsIndex_]);
        return;
    }

    int cnt = settingsItemCount(settingsTab_);
    if (input_.pressed(UB_UP)) {
        settingsIndex_ = (settingsIndex_ + cnt - 1) % cnt;
        repeatDir_ = 0;
    }
    if (input_.pressed(UB_DOWN)) {
        settingsIndex_ = (settingsIndex_ + 1) % cnt;
        repeatDir_ = 0;
    }
    if (settingsIndex_ >= cnt) settingsIndex_ = cnt - 1;

    int tab = settingsTab_;
    // Left/Right with hold-to-repeat for numeric rows (intensity, port, IP
    // octets); A still steps once in the positive direction.
    auto adjustWithRepeat = [this, tab](int idx) {
        uint64_t now = fsx::monotonic_ms();
        if (input_.pressed(UB_LEFT) || input_.pressed(UB_RIGHT)) {
            int dir = input_.pressed(UB_RIGHT) ? 1 : -1;
            settingsAdjust(tab, idx, dir);
            repeatDir_ = dir;
            repeatNextMs_ = now + 420;
        } else if (repeatDir_ != 0) {
            if (!input_.held(repeatDir_ < 0 ? UB_LEFT : UB_RIGHT)) {
                repeatDir_ = 0;
            } else if (now >= repeatNextMs_) {
                settingsAdjust(tab, idx, repeatDir_);
                repeatNextMs_ = now + 55;
            }
        }
        if (input_.pressed(UB_A)) settingsAdjust(tab, idx, 1);
    };

    if (tab == 3) {
        if (input_.pressed(UB_A)) {
            const auto& list = consoleActionList(settingsOwner());
            if (settingsIndex_ >= 0 && settingsIndex_ < static_cast<int>(list.size()))
                startRemap(list[settingsIndex_]);
        }
        return;
    }
    if (tab == 0) {
        adjustWithRepeat(settingsIndex_);
        return;
    }
    if (tab == 4) {
        // Biblioteca: every row is a selector / toggle.
        if (input_.pressed(UB_LEFT)) settingsAdjust(tab, settingsIndex_, -1);
        if (input_.pressed(UB_RIGHT) || input_.pressed(UB_A)) settingsAdjust(tab, settingsIndex_, 1);
        return;
    }
    if (tab == 5) {
        // Sistema: rows 0..3 are selectors/toggles (idioma, reanudar, FTP, MTP),
        // rows 4 and 5 actions, rows 6..8 read-only info.
        if (settingsIndex_ <= 3 || settingsIndex_ == 10) {
            if (input_.pressed(UB_LEFT)) settingsAdjust(tab, settingsIndex_, -1);
            if (input_.pressed(UB_RIGHT) || input_.pressed(UB_A)) settingsAdjust(tab, settingsIndex_, 1);
        } else if (settingsIndex_ == 4 || settingsIndex_ == 5 || settingsIndex_ == 8) {
            if (input_.pressed(UB_A)) settingsActivate(tab, settingsIndex_);
        }
        return;
    }
    if (tab == 7) {
        // RetroAchievements: 0/3/4/5 toggles, 1/2 text fields, 6/7 read-only
        // status/progress, 8 view, 9 reconnect, 10 import.
        if (settingsIndex_ == 0 || settingsIndex_ == 3 || settingsIndex_ == 4 || settingsIndex_ == 5) {
            if (input_.pressed(UB_LEFT)) settingsAdjust(tab, settingsIndex_, -1);
            if (input_.pressed(UB_RIGHT) || input_.pressed(UB_A)) settingsAdjust(tab, settingsIndex_, 1);
        } else if (settingsIndex_ == 1 || settingsIndex_ == 2 || settingsIndex_ == 8 || settingsIndex_ == 9 ||
                   settingsIndex_ == 10) {
            if (input_.pressed(UB_A)) settingsActivate(tab, settingsIndex_);
        }
        return;
    }
    if (tab == 6) {
        // Enlace: rows 0..5 are editable (octets only in LAN/internet modes);
        // rows 6 (local IP) and 7 (local wireless state) are read-only info.
        if (settingsIndex_ <= 1 || (settingsIndex_ <= 5 && settings_.link_mode <= 2))
            adjustWithRepeat(settingsIndex_);
        return;
    }
    if (input_.pressed(UB_LEFT)) settingsAdjust(tab, settingsIndex_, -1);
    if (input_.pressed(UB_RIGHT) || input_.pressed(UB_A)) settingsAdjust(tab, settingsIndex_, 1);
}

// ============================================================================
// Main loop
// ============================================================================

int App::run(SDL_Window* win, SDL_Renderer* ren, const std::string& selfPath) {
    win_ = win;
    ren_ = ren;
    selfPath_ = selfPath;

    const char* envHome = getenv("RETRO_HOME");
    fsx::set_home_dir(envHome && *envHome ? envHome : "sdmc:/switch/retro-online");
    setupPaths();
    fsx::log_rotate_if_large(2 * 1024 * 1024);
    fsx::log_msg(" ");
    fsx::log_msg("================ Retro Online v%s ================", kAppVersion);
#ifdef __SWITCH__
    fsx::log_msg("entorno: NextLoad=%d appletType=%d", envHasNextLoad() ? 1 : 0,
                 static_cast<int>(appletGetAppletType()));
#endif
    fsx::log_msg("ruta: %s", selfPath_.empty() ? "(desconocida)" : selfPath_.c_str());
    // If we were chainloaded from the temporary update NRO, install it over
    // the canonical retro-online.nro and restart into it before touching the UI.
    if (finishNextInstallIfNeeded()) {
        fsx::log_msg("update: saliendo para arrancar el NRO canonico actualizado");
        fsx::log_close();
        return 0;
    }
    {
        SDL_version linked;
        SDL_GetVersion(&linked);
        fsx::log_msg("SDL %d.%d.%d, compilado %s %s", linked.major, linked.minor, linked.patch, __DATE__, __TIME__);
    }

    // Clean-shutdown detection (session.lock is removed by shutdown()).
    previousCrash_ = fsx::file_exists(sessionLockPath());
    if (previousCrash_) {
        fsx::log_msg("AVISO: la sesion anterior NO se cerro correctamente (session.lock presente)");
    } else {
        fsx::log_msg("sesion anterior: cierre limpio");
    }
    {
        char stamp[64];
        snprintf(stamp, sizeof(stamp), "%llu\n", (unsigned long long)fsx::unix_now());
        fsx::write_file_atomic(sessionLockPath(), stamp, strlen(stamp));
    }
    fsx::log_memory("arranque");

    {
        SDL_RendererInfo info;
        if (SDL_GetRendererInfo(ren_, &info) == 0) {
            fsx::log_msg("renderer: '%s' flags=0x%x texturas=%u max=%dx%d", info.name ? info.name : "?", info.flags,
                         info.num_texture_formats, info.max_texture_width, info.max_texture_height);
            std::string fmts;
            for (Uint32 i = 0; i < info.num_texture_formats && i < 12; ++i) {
                fmts += SDL_GetPixelFormatName(info.texture_formats[i]);
                fmts += " ";
            }
            fsx::log_msg("renderer: formatos de textura: %s", fmts.c_str());
        }
    }
    {
        int ww = 0, wh = 0, ow = 0, oh = 0;
        SDL_GetWindowSize(win_, &ww, &wh);
        SDL_GetRendererOutputSize(ren_, &ow, &oh);
        fsx::log_msg("ventana: %dx%d  salida del renderer: %dx%d", ww, wh, ow, oh);
    }

    const char* envFonts = getenv("RETRO_FONT_DIR");
    if (!gfx_.init(ren_, envFonts && *envFonts ? envFonts : "romfs:/fonts")) {
        fsx::log_msg("ERROR: gfx init failed");
        return 1;
    }
    shader_.setRenderer(ren_);
    IMG_Init(IMG_INIT_PNG | IMG_INIT_JPG);
    input_.init();
    fsx::log_msg("input: mando inicial: %s", input_.padName());
    if (!audio_.init()) {
        fsx::log_msg("AVISO: audio init failed; se continua sin sonido");
    }
    loadTranslations();
    initConfig();
    if (settings_.ra_username.empty() || settings_.ra_token.empty()) importRaAccountFile();
    ra_.init(kAppVersion, &core_);
    ra_.setResetCallback([this]() { onRetroAchievementsReset(); });
    syncRetroAchievements();
    fsx::log_msg("config: retroachievements=%d usuario=%s hardcore=%d no_oficiales=%d host=%s",
                 settings_.ra_enabled ? 1 : 0,
                 settings_.ra_username.empty() ? "(sin configurar)" : settings_.ra_username.c_str(),
                 settings_.ra_hardcore ? 1 : 0, settings_.ra_unofficial ? 1 : 0,
                 settings_.ra_host.empty() ? "retroachievements.org" : settings_.ra_host.c_str());
    if (!syncFtpServer()) settings_.ftp_enabled = false;
    if (!syncMtpServer()) {
        settings_.mtp_enabled = false;
        lastMtpError_.clear();
    }
    fsx::log_msg("config: ftp=%d mtp=%d", settings_.ftp_enabled ? 1 : 0, settings_.mtp_enabled ? 1 : 0);
    fsx::log_msg("config: volumen=%d paleta=%d correccion=%d escala=%d shader=%d intensidad=%d ghost=%d fps=%d auto_resume=%d",
                 settings_.volume, settings_.color_preset, settings_.color_correction, settings_.scale_mode,
                 settings_.shader, settings_.shader_intensity, settings_.ghost, settings_.show_fps ? 1 : 0,
                 settings_.auto_resume ? 1 : 0);
    fsx::log_msg("config: idioma=%s orden=%d solo_favoritos=%d", settings_.language.c_str(), settings_.sort_mode,
                 settings_.favorites_only ? 1 : 0);
    fsx::log_msg("config: enlace modo=%d puerto=%d ip=%s ldn_protocol=%d", settings_.link_mode, settings_.link_port,
                 linkTargetIp().c_str(), settings_.link_ldn_protocol);
    rescanLibrary();

    splashStartMs_ = fsx::monotonic_ms();
    screen_ = Screen::Splash;

    uint64_t lastLogMs = fsx::monotonic_ms();
    while (!quit_) {
#ifdef RETRO_HOST_TEST
        hostAutopilot(hostFrame_);
#endif
        input_.beginFrame();
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) {
                fsx::log_msg("app: SDL_QUIT recibido");
                quit_ = true;
            }
            input_.handleEvent(ev);
        }
        input_.endFrame();

        int ow = 0, oh = 0;
        SDL_GetRendererOutputSize(ren_, &ow, &oh);
        gfx_.updateViewport(ow, oh);

        if (!quit_) {
            try {
                update();
            } catch (const std::exception& e) {
                handleException("update", e.what());
            } catch (...) {
                handleException("update", "excepcion desconocida");
            }
        }

        gfx_.beginFrame(rgba(20, 20, 24));
        try {
            render();
        } catch (const std::exception& e) {
            handleException("render", e.what());
        } catch (...) {
            handleException("render", "excepcion desconocida");
        }
#ifdef RETRO_HOST_TEST
        hostPostFrame(hostFrame_);
        ++hostFrame_;
#endif
        gfx_.present();

        uint64_t nowMs = fsx::monotonic_ms();
        if (nowMs - lastLogMs > 60000) {
            lastLogMs = nowMs;
            fsx::log_msg("heartbeat: pantalla=%d fps=%.1f mando=%s", (int)screen_, fpsAvg_, input_.padName());
        }
    }

    shutdown();
    fsx::log_msg("================ Retro Online cerrado ================");
    fsx::log_close();
    return 0;
}
