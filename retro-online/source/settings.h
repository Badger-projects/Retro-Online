// Persistent app configuration and option tables.
#pragma once

#include <string>
#include <vector>

// Actions that can be remapped to controller buttons.
// Action ids. The first 8 keep their historical order/meaning (and their
// config.ini keys button_a..button_fastforward). GA_L/GA_R/GA_Z were added in
// so every console can expose its real button set in Settings > Controls.
enum GameAction {
    GA_GB_A = 0,
    GA_GB_B,
    GA_START,
    GA_SELECT,
    GA_TURBO_A,
    GA_TURBO_B,
    GA_REWIND,
    GA_FASTFORWARD,
    GA_L,
    GA_R,
    GA_Z,
    GA_COUNT
};

// Console ids used by the library filter. The numeric values 0..5 are the
// historical `library_filter` config values; higher ids are newer systems.
// CON_ALL (0) means "Todas las consolas" and uses the global settings profile.
enum ConsoleId {
    CON_ALL = 0,
    CON_GB = 1,
    CON_GBC = 2,
    CON_NES = 3,
    CON_SNES = 4,
    CON_GBA = 5,
    CON_MD = 6,   // Mega Drive / Genesis
    CON_VB = 7,   // Virtual Boy
    CON_N64 = 8,  // Nintendo 64
    CON_SMS = 9,  // Master System (Genesis Plus GX)
    CON_GG = 10,  // Game Gear (Genesis Plus GX)
    CON_SAT = 11, // Sega Saturn (Yabause)
    CON_GW = 12,  // Game & Watch (gw-libretro)
    CON_PMINI = 13, // Pokemon Mini (PokeMini)
    CON_GC = 14,    // Nintendo GameCube (launched in Dolphin NX)
    CON_COUNT = 15
};

// Stable key used in config.ini sections ([console.<key>]), covers/<key>/
// folders and the per-system cover scraper.
inline const char* consoleKey(int id) {
    static const char* const kKeys[CON_COUNT] = {"all", "gb", "gbc", "nes", "snes", "gba", "md",
                                                 "vb",  "n64", "sms", "gg", "sat", "gw",  "pmini", "gc"};
    return (id >= 0 && id < CON_COUNT) ? kKeys[id] : kKeys[0];
}

struct PalettePreset {
    const char* label;        // shown in settings (translation key)
    const char* colorization; // gambatte_gb_colorization
    const char* palette;      // gambatte_gb_internal_palette
};

// Options that can be configured independently for every console (plus the
// global "Todas" profile). Language and Game Link stay global.
struct ConsoleProfile {
    // Video
    int scale_mode = 0;        // 0 Entero, 1 Ajuste 10:9, 2 4:3, 3 Completo
    int shader = 0;            // 0 Nitido, 1 Suave, 2 Scanlines, 3 Rejilla LCD, 4 Pixel Transparency (GBC)
    int shader_intensity = 60; // 0..100 %
    int ghost = 0;             // 0 Desactivada, 1 Suave, 2 Media, 3 Fuerte
    bool show_fps = false;
    // Audio
    int volume = 80; // 0..100
    // Color
    int color_preset = 0;
    int color_correction = 0;
    // Controls
    int btn[GA_COUNT];
    // Library
    int sort_mode = 0;           // 0 A-Z, 1 Recientes primero
    bool favorites_only = false; // mostrar solo favoritos
    bool auto_resume = true;     // reanudar al abrir el juego

    ConsoleProfile();
    void resetButtons();
};

struct Settings {
    // Effective values for the active settings profile (the library filter
    // console, the running game's console, or the global profile for "Todas").
    // Video
    int scale_mode = 0;   // 0 Entero, 1 Ajuste 10:9, 2 4:3, 3 Completo
    int shader = 0;       // 0 Nitido, 1 Suave, 2 Scanlines, 3 Rejilla LCD, 4 Pixel Transparency (GBC)
    int shader_intensity = 60; // 0..100 % (fuerza del shader; 100 = efecto completo)
    int ghost = 0;        // 0 Desactivada, 1 Suave (25%), 2 Media (40%), 3 Fuerte (55%)
    bool show_fps = false;
    // Audio
    int volume = 80;      // 0..100
    // Color
    int color_preset = 0;
    int color_correction = 0; // 0 Solo GBC, 1 Siempre, 2 Desactivada
    // Controls
    int btn[GA_COUNT];
    // Library / system
    std::string last_rom; // file base of the last played ROM
    int library_filter = 0; // ConsoleId (0 Todos .. 13 Pokemon Mini)
    int sort_mode = 0;      // 0 A-Z, 1 Recientes primero
    bool favorites_only = false; // mostrar solo favoritos en la biblioteca
    bool auto_resume = true; // crear estado de reanudacion al salir y cargarlo al abrir con A
    std::string language = "es"; // codigo de idioma (es, en, ...)
    // Online Game Link
    int link_mode = 0;        // 0 desactivado, 1 servidor, 2 cliente, 3 local (sala), 4 local (buscar)
    int link_port = 56400;    // 56400..56409
    int link_ip[4] = {192, 168, 1, 100}; // IP del servidor (modo cliente LAN)
    int link_ldn_protocol = 0; // 0 auto (NX), 1 NX, 3 experimental NX+Ounce (solo enlace local)
    // Local FTP server and USB MTP server, global (not per-console).
    bool ftp_enabled = false;
    bool mtp_enabled = false;
    bool mtp_keep_awake = true; // disable console auto-sleep while MTP is connected
    // RetroAchievements (global account, not per-console).
    bool ra_enabled = false;
    std::string ra_username;
    std::string ra_token;
    bool ra_hardcore = false;
    bool ra_unofficial = false;
    bool ra_screenshots = true; // capture a gallery screenshot when an achievement unlocks
    std::string ra_host; // empty = official server; optional override for tests

    // Per-console settings. globalProfile holds "Todas"; each console
    // has its own profile once hasProfile[id] is true (written on first edit).
    ConsoleProfile globalProfile;
    ConsoleProfile profiles[CON_COUNT];
    bool hasProfile[CON_COUNT] = {};
    int activeProfile = 0; // console id whose profile is loaded in `effective` fields

    Settings();
    void resetButtons();
};

extern const PalettePreset kPalettes[];
extern const int kPaletteCount;
extern const char* const kScaleLabels[];
extern const int kScaleCount;
extern const char* const kShaderLabels[];
extern const int kShaderCount;
extern const char* const kGhostLabels[];
extern const int kGhostCount;
extern const char* const kColorCorrLabels[];
extern const int kColorCorrCount;

// Per-console action lists for Settings > Controls. CON_ALL returns a
// generic profile list (A/B/X/Y/L/R/Start/Select/Rewind/Fast forward).
const std::vector<int>& consoleActionList(int consoleId);
const char* consoleActionLabelKey(int consoleId, int action);
std::string consoleActionLabel(int consoleId, int action);

void settings_load(Settings& s, const std::string& path);
void settings_save(const Settings& s, const std::string& path);
const char* controller_button_name(int sdlButton);

// Per-console profiles.
void settings_applyProfile(Settings& s, int consoleId); // load profile into effective fields
void settings_commitProfile(Settings& s, int consoleId); // store effective fields into profile
void profileCopyFromSettings(ConsoleProfile& p, const Settings& s);
void profileApplyToSettings(const ConsoleProfile& p, Settings& s);
