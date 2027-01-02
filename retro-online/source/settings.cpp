#include "settings.h"

#include <SDL.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>

#include "fs_utils.h"
#include "i18n.h"
#include "input.h"

// The label fields hold translation keys (see romfs/lang/strings.json).
const PalettePreset kPalettes[] = {
    {"palette.0", "internal", "GB - DMG"},
    {"palette.1", "internal", "GB - Pocket"},
    {"palette.2", "internal", "GB - Light"},
    {"palette.3", "auto", "GB - DMG"},
    {"palette.4", "internal", "GBC - Blue"},
    {"palette.5", "internal", "GBC - Brown"},
    {"palette.6", "internal", "GBC - Dark Green"},
    {"palette.7", "internal", "GBC - Grayscale"},
    {"palette.8", "internal", "GBC - Red"},
    {"palette.9", "internal", "GBC - Yellow"},
    {"palette.10", "internal", "SGB - 1A"},
    {"palette.11", "disabled", "GB - DMG"},
};
const int kPaletteCount = static_cast<int>(sizeof(kPalettes) / sizeof(kPalettes[0]));

const char* const kScaleLabels[] = {"scale.0", "scale.1", "scale.2", "scale.3"};
const int kScaleCount = 4;
const char* const kShaderLabels[] = {"shader.0", "shader.1", "shader.2", "shader.3", "shader.4"};
const int kShaderCount = 5;
const char* const kGhostLabels[] = {"ghost.0", "ghost.1", "ghost.2", "ghost.3"};
const int kGhostCount = 4;
const char* const kColorCorrLabels[] = {"corr.0", "corr.1", "corr.2"};
const int kColorCorrCount = 3;

namespace {

const std::vector<int>& actionsAll() {
    static const std::vector<int> v = {GA_GB_A, GA_GB_B, GA_TURBO_A, GA_TURBO_B, GA_L,
                                       GA_R,    GA_START, GA_SELECT, GA_REWIND, GA_FASTFORWARD};
    return v;
}
const std::vector<int>& actionsGb() {
    static const std::vector<int> v = {GA_GB_A, GA_GB_B,       GA_START, GA_SELECT,
                                       GA_TURBO_A, GA_TURBO_B, GA_REWIND, GA_FASTFORWARD};
    return v;
}
const std::vector<int>& actionsSnes() {
    static const std::vector<int> v = {GA_GB_A, GA_GB_B, GA_TURBO_A, GA_TURBO_B, GA_L,
                                       GA_R,    GA_START, GA_SELECT, GA_REWIND, GA_FASTFORWARD};
    return v;
}
const std::vector<int>& actionsGbaVb() {
    static const std::vector<int> v = {GA_GB_A, GA_GB_B, GA_L,      GA_R,
                                       GA_START, GA_SELECT, GA_REWIND, GA_FASTFORWARD};
    return v;
}
const std::vector<int>& actionsMd() {
    // Order: Mega Drive A, B, C, X, Y, Z, Start, Mode, Rewind, Fast forward.
    static const std::vector<int> v = {GA_TURBO_B, GA_GB_B, GA_GB_A, GA_L,
                                       GA_TURBO_A, GA_R,    GA_START, GA_SELECT,
                                       GA_REWIND,  GA_FASTFORWARD};
    return v;
}
const std::vector<int>& actionsN64() {
    static const std::vector<int> v = {GA_GB_A, GA_GB_B, GA_Z,      GA_L,
                                       GA_R,    GA_START, GA_TURBO_A, GA_TURBO_B};
    return v;
}
const std::vector<int>& actionsSmsGg() {
    // Master System / Game Gear: button 1, button 2, Pause/Start.
    static const std::vector<int> v = {GA_GB_A, GA_GB_B, GA_START, GA_REWIND, GA_FASTFORWARD};
    return v;
}
const std::vector<int>& actionsGw() {
    // Game & Watch (gw-libretro): up to 8 game buttons (which ones a
    // simulator uses depends on its own Lua code) + rewind/FF chips.
    static const std::vector<int> v = {GA_GB_A, GA_GB_B, GA_TURBO_A, GA_TURBO_B, GA_L,
                                       GA_R,    GA_SELECT, GA_START, GA_REWIND, GA_FASTFORWARD};
    return v;
}
const std::vector<int>& actionsPMini() {
    // Pokemon Mini: A, B, C, Shake, Power, Turbo A.
    static const std::vector<int> v = {GA_GB_A, GA_GB_B, GA_R,      GA_L,   GA_SELECT,
                                       GA_TURBO_A, GA_REWIND, GA_FASTFORWARD};
    return v;
}
const std::vector<int>& actionsSat() {
    // Saturn: A, B, C, X, Y, Z, L, R, Start.
    static const std::vector<int> v = {GA_GB_B, GA_GB_A, GA_R,      GA_TURBO_B, GA_TURBO_A,
                                       GA_L,    GA_Z,    GA_SELECT, GA_START,   GA_REWIND,
                                       GA_FASTFORWARD};
    return v;
}

}  // namespace

const std::vector<int>& consoleActionList(int consoleId) {
    switch (consoleId) {
        case CON_GB:
        case CON_GBC:
        case CON_NES: return actionsGb();
        case CON_SNES: return actionsSnes();
        case CON_GBA:
        case CON_VB: return actionsGbaVb();
        case CON_MD: return actionsMd();
        case CON_N64: return actionsN64();
        case CON_SMS:
        case CON_GG: return actionsSmsGg();
        case CON_GW: return actionsGw();
        case CON_PMINI: return actionsPMini();
        case CON_SAT: return actionsSat();
        default: return actionsAll();
    }
}

const char* consoleActionLabelKey(int consoleId, int action) {
    switch (consoleId) {
        case CON_GB:
        case CON_GBC:
        case CON_NES:
            switch (action) {
                case GA_GB_A: return "action.label.a";
                case GA_GB_B: return "action.label.b";
                case GA_START: return "action.label.start";
                case GA_SELECT: return "action.label.select";
                case GA_TURBO_A: return "action.label.turbo_a";
                case GA_TURBO_B: return "action.label.turbo_b";
                case GA_REWIND: return "action.label.rewind";
                case GA_FASTFORWARD: return "action.label.ff";
                default: return "action.label.a";
            }
        case CON_SNES:
            switch (action) {
                case GA_GB_A: return "action.label.a";
                case GA_GB_B: return "action.label.b";
                case GA_TURBO_A: return "action.label.x";
                case GA_TURBO_B: return "action.label.y";
                case GA_L: return "action.label.l";
                case GA_R: return "action.label.r";
                case GA_START: return "action.label.start";
                case GA_SELECT: return "action.label.select";
                case GA_REWIND: return "action.label.rewind";
                case GA_FASTFORWARD: return "action.label.ff";
                default: return "action.label.a";
            }
        case CON_GBA:
        case CON_VB:
            switch (action) {
                case GA_GB_A: return "action.label.a";
                case GA_GB_B: return "action.label.b";
                case GA_L: return "action.label.l";
                case GA_R: return "action.label.r";
                case GA_START: return "action.label.start";
                case GA_SELECT: return "action.label.select";
                case GA_REWIND: return "action.label.rewind";
                case GA_FASTFORWARD: return "action.label.ff";
                default: return "action.label.a";
            }
        case CON_MD:
            switch (action) {
                case GA_TURBO_B: return "action.label.a";
                case GA_GB_B: return "action.label.b";
                case GA_GB_A: return "action.label.c";
                case GA_L: return "action.label.x";
                case GA_TURBO_A: return "action.label.y";
                case GA_R: return "action.label.z";
                case GA_START: return "action.label.start";
                case GA_SELECT: return "action.label.mode";
                case GA_REWIND: return "action.label.rewind";
                case GA_FASTFORWARD: return "action.label.ff";
                default: return "action.label.a";
            }
        case CON_N64:
            switch (action) {
                case GA_GB_A: return "action.label.a";
                case GA_GB_B: return "action.label.b";
                case GA_Z: return "action.label.z";
                case GA_L: return "action.label.l";
                case GA_R: return "action.label.r";
                case GA_START: return "action.label.start";
                case GA_TURBO_A: return "action.label.c_up";
                case GA_TURBO_B: return "action.label.c_down";
                default: return "action.label.a";
            }
        case CON_SMS:
            switch (action) {
                case GA_GB_A: return "action.label.button1";
                case GA_GB_B: return "action.label.button2";
                case GA_START: return "action.label.pause";
                case GA_REWIND: return "action.label.rewind";
                case GA_FASTFORWARD: return "action.label.ff";
                default: return "action.label.a";
            }
        case CON_GG:
            switch (action) {
                case GA_GB_A: return "action.label.button1";
                case GA_GB_B: return "action.label.button2";
                case GA_START: return "action.label.start";
                case GA_REWIND: return "action.label.rewind";
                case GA_FASTFORWARD: return "action.label.ff";
                default: return "action.label.a";
            }
        case CON_GW:
            switch (action) {
                case GA_GB_A: return "action.label.a";
                case GA_GB_B: return "action.label.b";
                case GA_TURBO_A: return "action.label.x";
                case GA_TURBO_B: return "action.label.y";
                case GA_L: return "action.label.l";
                case GA_R: return "action.label.r";
                case GA_SELECT: return "action.label.select";
                case GA_START: return "action.label.start";
                case GA_REWIND: return "action.label.rewind";
                case GA_FASTFORWARD: return "action.label.ff";
                default: return "action.label.a";
            }
        case CON_PMINI:
            switch (action) {
                case GA_GB_A: return "action.label.a";
                case GA_GB_B: return "action.label.b";
                case GA_R: return "action.label.c";
                case GA_L: return "action.label.shake";
                case GA_SELECT: return "action.label.power";
                case GA_TURBO_A: return "action.label.turbo_a";
                case GA_REWIND: return "action.label.rewind";
                case GA_FASTFORWARD: return "action.label.ff";
                default: return "action.label.a";
            }
        case CON_SAT:
            switch (action) {
                case GA_GB_B: return "action.label.a";
                case GA_GB_A: return "action.label.b";
                case GA_R: return "action.label.c";
                case GA_TURBO_B: return "action.label.x";
                case GA_TURBO_A: return "action.label.y";
                case GA_L: return "action.label.z";
                case GA_Z: return "action.label.l";
                case GA_SELECT: return "action.label.r";
                case GA_START: return "action.label.start";
                case GA_REWIND: return "action.label.rewind";
                case GA_FASTFORWARD: return "action.label.ff";
                default: return "action.label.a";
            }
        default:  // CON_ALL (generic profile)
            switch (action) {
                case GA_GB_A: return "action.label.a";
                case GA_GB_B: return "action.label.b";
                case GA_TURBO_A: return "action.label.x";
                case GA_TURBO_B: return "action.label.y";
                case GA_L: return "action.label.l";
                case GA_R: return "action.label.r";
                case GA_START: return "action.label.start";
                case GA_SELECT: return "action.label.select";
                case GA_REWIND: return "action.label.rewind";
                case GA_FASTFORWARD: return "action.label.ff";
                default: return "action.label.a";
            }
    }
}

std::string consoleActionLabel(int consoleId, int action) {
    return i18n::tr(consoleActionLabelKey(consoleId, action));
}

ConsoleProfile::ConsoleProfile() { resetButtons(); }

void ConsoleProfile::resetButtons() {
    btn[GA_GB_A] = SDL_CONTROLLER_BUTTON_A;
    btn[GA_GB_B] = SDL_CONTROLLER_BUTTON_B;
    btn[GA_START] = SDL_CONTROLLER_BUTTON_START;
    btn[GA_SELECT] = SDL_CONTROLLER_BUTTON_BACK;
    btn[GA_TURBO_A] = SDL_CONTROLLER_BUTTON_X;
    btn[GA_TURBO_B] = SDL_CONTROLLER_BUTTON_Y;
    btn[GA_REWIND] = BTN_ZL;       // ZL (mantener)
    btn[GA_FASTFORWARD] = BTN_ZR;  // ZR (mantener)
    btn[GA_L] = SDL_CONTROLLER_BUTTON_LEFTSHOULDER;
    btn[GA_R] = SDL_CONTROLLER_BUTTON_RIGHTSHOULDER;
    btn[GA_Z] = BTN_ZR;            // gatillo Z de N64
    // The pause menu is not in this table: it always opens with ZL+ZR, so the
    // shoulder buttons L/R stay free for SNES/GBA/Mega Drive/Virtual Boy games.
}

Settings::Settings() { resetButtons(); }

void Settings::resetButtons() {
    btn[GA_GB_A] = SDL_CONTROLLER_BUTTON_A;
    btn[GA_GB_B] = SDL_CONTROLLER_BUTTON_B;
    btn[GA_START] = SDL_CONTROLLER_BUTTON_START;
    btn[GA_SELECT] = SDL_CONTROLLER_BUTTON_BACK;
    btn[GA_TURBO_A] = SDL_CONTROLLER_BUTTON_X;
    btn[GA_TURBO_B] = SDL_CONTROLLER_BUTTON_Y;
    btn[GA_REWIND] = BTN_ZL;
    btn[GA_FASTFORWARD] = BTN_ZR;
    btn[GA_L] = SDL_CONTROLLER_BUTTON_LEFTSHOULDER;
    btn[GA_R] = SDL_CONTROLLER_BUTTON_RIGHTSHOULDER;
    btn[GA_Z] = BTN_ZR;
}

void profileCopyFromSettings(ConsoleProfile& p, const Settings& s) {
    p.scale_mode = s.scale_mode;
    p.shader = s.shader;
    p.shader_intensity = s.shader_intensity;
    p.ghost = s.ghost;
    p.show_fps = s.show_fps;
    p.volume = s.volume;
    p.color_preset = s.color_preset;
    p.color_correction = s.color_correction;
    for (int i = 0; i < GA_COUNT; ++i) p.btn[i] = s.btn[i];
    p.sort_mode = s.sort_mode;
    p.favorites_only = s.favorites_only;
    p.auto_resume = s.auto_resume;
}

void profileApplyToSettings(const ConsoleProfile& p, Settings& s) {
    s.scale_mode = p.scale_mode;
    s.shader = p.shader;
    s.shader_intensity = p.shader_intensity;
    s.ghost = p.ghost;
    s.show_fps = p.show_fps;
    s.volume = p.volume;
    s.color_preset = p.color_preset;
    s.color_correction = p.color_correction;
    for (int i = 0; i < GA_COUNT; ++i) s.btn[i] = p.btn[i];
    s.sort_mode = p.sort_mode;
    s.favorites_only = p.favorites_only;
    s.auto_resume = p.auto_resume;
}

void settings_applyProfile(Settings& s, int consoleId) {
    if (consoleId < 0 || consoleId >= CON_COUNT) consoleId = CON_ALL;
    const ConsoleProfile& src = (consoleId != CON_ALL && s.hasProfile[consoleId]) ? s.profiles[consoleId] : s.globalProfile;
    profileApplyToSettings(src, s);
    s.activeProfile = consoleId;
}

void settings_commitProfile(Settings& s, int consoleId) {
    if (consoleId < 0 || consoleId >= CON_COUNT) consoleId = CON_ALL;
    if (consoleId == CON_ALL) {
        profileCopyFromSettings(s.globalProfile, s);
    } else {
        profileCopyFromSettings(s.profiles[consoleId], s);
        s.hasProfile[consoleId] = true;
    }
    s.activeProfile = consoleId;
}

const char* controller_button_name(int b) {
    switch (b) {
        case SDL_CONTROLLER_BUTTON_A: return "A";
        case SDL_CONTROLLER_BUTTON_B: return "B";
        case SDL_CONTROLLER_BUTTON_X: return "X";
        case SDL_CONTROLLER_BUTTON_Y: return "Y";
        case SDL_CONTROLLER_BUTTON_BACK: return i18n::tr("button.back");
        case SDL_CONTROLLER_BUTTON_GUIDE: return i18n::tr("button.guide");
        case SDL_CONTROLLER_BUTTON_START: return i18n::tr("button.start");
        case SDL_CONTROLLER_BUTTON_LEFTSTICK: return i18n::tr("button.lstick");
        case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return i18n::tr("button.rstick");
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return "L";
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return "R";
        case SDL_CONTROLLER_BUTTON_DPAD_UP: return i18n::tr("button.dpad_up");
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return i18n::tr("button.dpad_down");
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return i18n::tr("button.dpad_left");
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return i18n::tr("button.dpad_right");
        case SDL_CONTROLLER_BUTTON_MISC1: return i18n::tr("button.misc1");
        case SDL_CONTROLLER_BUTTON_PADDLE1: return "Paddle 1";
        case SDL_CONTROLLER_BUTTON_PADDLE2: return "Paddle 2";
        case SDL_CONTROLLER_BUTTON_PADDLE3: return "Paddle 3";
        case SDL_CONTROLLER_BUTTON_PADDLE4: return "Paddle 4";
        case SDL_CONTROLLER_BUTTON_TOUCHPAD: return i18n::tr("button.touchpad");
        case BTN_ZL: return "ZL";
        case BTN_ZR: return "ZR";
        default: return "?";
    }
}

namespace {

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

int clamp_int(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Parses one of the per-console adjustables shared by the global sections and
// the [console.<key>] sections. Returns true if the key was recognised.
bool parseProfileKey(ConsoleProfile& p, const std::string& key, const std::string& val, int iv,
                     bool& sawLegacyPauseKey) {
    if (key == "scale_mode") { p.scale_mode = clamp_int(iv, 0, kScaleCount - 1); return true; }
    if (key == "shader") { p.shader = clamp_int(iv, 0, kShaderCount - 1); return true; }
    if (key == "shader_intensity") { p.shader_intensity = clamp_int(iv, 0, 100); return true; }
    if (key == "ghost") { p.ghost = clamp_int(iv, 0, kGhostCount - 1); return true; }
    if (key == "show_fps") { p.show_fps = iv != 0; return true; }
    if (key == "volume") { p.volume = clamp_int(iv, 0, 100); return true; }
    if (key == "preset") { p.color_preset = clamp_int(iv, 0, kPaletteCount - 1); return true; }
    if (key == "correction") { p.color_correction = clamp_int(iv, 0, kColorCorrCount - 1); return true; }
    if (key == "button_a") { p.btn[GA_GB_A] = iv; return true; }
    if (key == "button_b") { p.btn[GA_GB_B] = iv; return true; }
    if (key == "button_start") { p.btn[GA_START] = iv; return true; }
    if (key == "button_select") { p.btn[GA_SELECT] = iv; return true; }
    if (key == "button_turbo_a") { p.btn[GA_TURBO_A] = iv; return true; }
    if (key == "button_turbo_b") { p.btn[GA_TURBO_B] = iv; return true; }
    if (key == "button_pause") { sawLegacyPauseKey = true; return true; } // legacy key
    if (key == "button_rewind") { p.btn[GA_REWIND] = iv; return true; }
    if (key == "button_fastforward") { p.btn[GA_FASTFORWARD] = iv; return true; }
    if (key == "button_l") { p.btn[GA_L] = iv; return true; }
    if (key == "button_r") { p.btn[GA_R] = iv; return true; }
    if (key == "button_z") { p.btn[GA_Z] = iv; return true; }
    if (key == "sort_mode") { p.sort_mode = clamp_int(iv, 0, 1); return true; }
    if (key == "favorites_only") { p.favorites_only = iv != 0; return true; }
    if (key == "auto_resume") { p.auto_resume = iv != 0; return true; }
    (void)val;
    return false;
}

void writeProfileFields(std::ostringstream& o, const ConsoleProfile& p) {
    o << "scale_mode=" << p.scale_mode << "\n";
    o << "shader=" << p.shader << "\n";
    o << "shader_intensity=" << p.shader_intensity << "\n";
    o << "ghost=" << p.ghost << "\n";
    o << "show_fps=" << (p.show_fps ? 1 : 0) << "\n";
    o << "volume=" << p.volume << "\n";
    o << "preset=" << p.color_preset << "\n";
    o << "correction=" << p.color_correction << "\n";
    o << "button_a=" << p.btn[GA_GB_A] << "\n";
    o << "button_b=" << p.btn[GA_GB_B] << "\n";
    o << "button_start=" << p.btn[GA_START] << "\n";
    o << "button_select=" << p.btn[GA_SELECT] << "\n";
    o << "button_turbo_a=" << p.btn[GA_TURBO_A] << "\n";
    o << "button_turbo_b=" << p.btn[GA_TURBO_B] << "\n";
    o << "button_rewind=" << p.btn[GA_REWIND] << "\n";
    o << "button_fastforward=" << p.btn[GA_FASTFORWARD] << "\n";
    o << "button_l=" << p.btn[GA_L] << "\n";
    o << "button_r=" << p.btn[GA_R] << "\n";
    o << "button_z=" << p.btn[GA_Z] << "\n";
    o << "sort_mode=" << p.sort_mode << "\n";
    o << "favorites_only=" << (p.favorites_only ? 1 : 0) << "\n";
    o << "auto_resume=" << (p.auto_resume ? 1 : 0) << "\n";
}

int consoleIdFromKey(const std::string& key) {
    for (int id = 1; id < CON_COUNT; ++id) {
        if (key == consoleKey(id)) return id;
    }
    return -1;
}

}  // namespace

void settings_load(Settings& s, const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return;
    char line[512];
    std::string section;
    bool sawLegacyPauseKey = false;
    bool profLegacyPause[CON_COUNT] = {};
    bool profTouched[CON_COUNT] = {};
    int profId = -1; // >= 1 while reading a [console.<key>] section
    while (fgets(line, sizeof(line), f)) {
        std::string l = trim(line);
        if (l.empty() || l[0] == '#' || l[0] == ';') continue;
        if (l.front() == '[' && l.back() == ']') {
            section = l.substr(1, l.size() - 2);
            profId = -1;
            if (section.rfind("console.", 0) == 0) {
                int id = consoleIdFromKey(section.substr(8));
                if (id > 0) {
                    profId = id;
                    s.profiles[id] = ConsoleProfile();
                }
            }
            continue;
        }
        size_t eq = l.find('=');
        if (eq == std::string::npos) continue;
        std::string key = trim(l.substr(0, eq));
        std::string val = trim(l.substr(eq + 1));
        int iv = atoi(val.c_str());

        if (profId > 0) {
            bool any = parseProfileKey(s.profiles[profId], key, val, iv, profLegacyPause[profId]);
            if (any) {
                profTouched[profId] = true;
                if (key == "button_pause") profLegacyPause[profId] = true;
            }
            continue;
        }

        // Global sections (these fill the effective fields = "Todas" profile).
        if (section == "video") {
            if (key == "scale_mode") s.scale_mode = clamp_int(iv, 0, kScaleCount - 1);
            else if (key == "shader") s.shader = clamp_int(iv, 0, kShaderCount - 1);
            else if (key == "shader_intensity") s.shader_intensity = clamp_int(iv, 0, 100);
            else if (key == "ghost") s.ghost = clamp_int(iv, 0, kGhostCount - 1);
            else if (key == "filter") s.shader = clamp_int(iv, 0, 1); // legacy key
            else if (key == "show_fps") s.show_fps = iv != 0;
            // "scanlines" from older configs is ignored: shader= replaces it.
        } else if (section == "audio") {
            if (key == "volume") s.volume = clamp_int(iv, 0, 100);
        } else if (section == "color") {
            if (key == "preset") s.color_preset = clamp_int(iv, 0, kPaletteCount - 1);
            else if (key == "correction") s.color_correction = clamp_int(iv, 0, kColorCorrCount - 1);
        } else if (section == "controls") {
            if (key == "button_a") s.btn[GA_GB_A] = iv;
            else if (key == "button_b") s.btn[GA_GB_B] = iv;
            else if (key == "button_start") s.btn[GA_START] = iv;
            else if (key == "button_select") s.btn[GA_SELECT] = iv;
            else if (key == "button_turbo_a") s.btn[GA_TURBO_A] = iv;
            else if (key == "button_turbo_b") s.btn[GA_TURBO_B] = iv;
            else if (key == "button_pause") sawLegacyPauseKey = true; // legacy key
            else if (key == "button_rewind") s.btn[GA_REWIND] = iv;
            else if (key == "button_fastforward") s.btn[GA_FASTFORWARD] = iv;
            else if (key == "button_l") s.btn[GA_L] = iv;
            else if (key == "button_r") s.btn[GA_R] = iv;
            else if (key == "button_z") s.btn[GA_Z] = iv;
        } else if (section == "library") {
            if (key == "last_rom") s.last_rom = val;
            else if (key == "filter") s.library_filter = clamp_int(iv, 0, CON_COUNT - 1);
            else if (key == "auto_resume") s.auto_resume = iv != 0;
            else if (key == "sort_mode") s.sort_mode = clamp_int(iv, 0, 1);
            else if (key == "favorites_only") s.favorites_only = iv != 0;
        } else if (section == "system") {
            if (key == "language" && !val.empty()) s.language = val;
        } else if (section == "link") {
            if (key == "mode") s.link_mode = clamp_int(iv, 0, 4);
            else if (key == "ldn_protocol") s.link_ldn_protocol = clamp_int(iv, 0, 3);
            else if (key == "port") s.link_port = clamp_int(iv, 56400, 56409);
            else if (key == "ip1") s.link_ip[0] = clamp_int(iv, 0, 255);
            else if (key == "ip2") s.link_ip[1] = clamp_int(iv, 0, 255);
            else if (key == "ip3") s.link_ip[2] = clamp_int(iv, 0, 255);
            else if (key == "ip4") s.link_ip[3] = clamp_int(iv, 0, 255);
        } else if (section == "ftp") {
            if (key == "enabled") s.ftp_enabled = iv != 0;
        } else if (section == "mtp") {
            if (key == "enabled") s.mtp_enabled = iv != 0;
            else if (key == "keep_awake") s.mtp_keep_awake = iv != 0;
        } else if (section == "retroachievements") {
            if (key == "enabled") s.ra_enabled = iv != 0;
            else if (key == "username") s.ra_username = val;
            else if (key == "token") s.ra_token = val;
            else if (key == "hardcore") s.ra_hardcore = iv != 0;
            else if (key == "unofficial") s.ra_unofficial = iv != 0;
            else if (key == "screenshots") s.ra_screenshots = iv != 0;
            else if (key == "host") s.ra_host = val;
        }
    }
    fclose(f);
    // Old configs had the pause menu on a single button (ZR) and fast-forward
    // on R. Now pause is ZL+ZR and fast-forward moved to ZR, freeing R.
    if (sawLegacyPauseKey && s.btn[GA_FASTFORWARD] == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)
        s.btn[GA_FASTFORWARD] = BTN_ZR;
    for (int id = 1; id < CON_COUNT; ++id) {
        if (profTouched[id]) {
            s.hasProfile[id] = true;
            if (profLegacyPause[id] && s.profiles[id].btn[GA_FASTFORWARD] == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)
                s.profiles[id].btn[GA_FASTFORWARD] = BTN_ZR;
        }
    }
    // The global effective fields parsed above are the "Todas" profile.
    profileCopyFromSettings(s.globalProfile, s);
    // Load the profile of the active library filter into the effective fields.
    settings_applyProfile(s, s.library_filter);
}

void settings_save(const Settings& s, const std::string& path) {
    const ConsoleProfile& g = s.globalProfile;
    std::ostringstream o;
    o << "# Retro Online configuration\n";
    o << "[video]\n";
    o << "scale_mode=" << g.scale_mode << "\n";
    o << "shader=" << g.shader << "\n";
    o << "shader_intensity=" << g.shader_intensity << "\n";
    o << "ghost=" << g.ghost << "\n";
    o << "show_fps=" << (g.show_fps ? 1 : 0) << "\n";
    o << "[audio]\n";
    o << "volume=" << g.volume << "\n";
    o << "[color]\n";
    o << "preset=" << g.color_preset << "\n";
    o << "correction=" << g.color_correction << "\n";
    o << "[controls]\n";
    o << "button_a=" << g.btn[GA_GB_A] << "\n";
    o << "button_b=" << g.btn[GA_GB_B] << "\n";
    o << "button_start=" << g.btn[GA_START] << "\n";
    o << "button_select=" << g.btn[GA_SELECT] << "\n";
    o << "button_turbo_a=" << g.btn[GA_TURBO_A] << "\n";
    o << "button_turbo_b=" << g.btn[GA_TURBO_B] << "\n";
    o << "button_rewind=" << g.btn[GA_REWIND] << "\n";
    o << "button_fastforward=" << g.btn[GA_FASTFORWARD] << "\n";
    o << "button_l=" << g.btn[GA_L] << "\n";
    o << "button_r=" << g.btn[GA_R] << "\n";
    o << "button_z=" << g.btn[GA_Z] << "\n";
    o << "[library]\n";
    o << "last_rom=" << s.last_rom << "\n";
    o << "filter=" << s.library_filter << "\n";
    o << "auto_resume=" << (g.auto_resume ? 1 : 0) << "\n";
    o << "sort_mode=" << g.sort_mode << "\n";
    o << "favorites_only=" << (g.favorites_only ? 1 : 0) << "\n";
    o << "[system]\n";
    o << "language=" << s.language << "\n";
    o << "[link]\n";
    o << "mode=" << s.link_mode << "\n";
    o << "port=" << s.link_port << "\n";
    o << "ip1=" << s.link_ip[0] << "\n";
    o << "ip2=" << s.link_ip[1] << "\n";
    o << "ip3=" << s.link_ip[2] << "\n";
    o << "ip4=" << s.link_ip[3] << "\n";
    o << "ldn_protocol=" << s.link_ldn_protocol << "\n";
    o << "[ftp]\n";
    o << "enabled=" << (s.ftp_enabled ? 1 : 0) << "\n";
    o << "[mtp]\n";
    o << "enabled=" << (s.mtp_enabled ? 1 : 0) << "\n";
    o << "keep_awake=" << (s.mtp_keep_awake ? 1 : 0) << "\n";
    o << "[retroachievements]\n";
    o << "enabled=" << (s.ra_enabled ? 1 : 0) << "\n";
    o << "username=" << s.ra_username << "\n";
    o << "token=" << s.ra_token << "\n";
    o << "hardcore=" << (s.ra_hardcore ? 1 : 0) << "\n";
    o << "unofficial=" << (s.ra_unofficial ? 1 : 0) << "\n";
    o << "screenshots=" << (s.ra_screenshots ? 1 : 0) << "\n";
    if (!s.ra_host.empty()) o << "host=" << s.ra_host << "\n";
    // Per-console profiles (only those customised at least once).
    for (int id = 1; id < CON_COUNT; ++id) {
        if (!s.hasProfile[id]) continue;
        o << "[console." << consoleKey(id) << "]\n";
        writeProfileFields(o, s.profiles[id]);
    }
    std::string str = o.str();
    fsx::write_file_atomic(path, str.data(), str.size());
}
