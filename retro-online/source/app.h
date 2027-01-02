// Retro Online - multi-console libretro frontend for Switch 2 and Switch 1.
#pragma once

#include <SDL.h>

#include <deque>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "audio.h"
#include "core_host.h"
#include "ftp_server.h"
#include "gfx.h"
#include "mtp_server.h"
#include "input.h"
#include "ldn_link.h"
#include "netplay.h"
#include "retroachievements.h"
#include "settings.h"
#include "shader.h"

struct GameEntry {
    std::string path;
    std::string file;
    std::string base;
    std::string title;
    std::string ext;
    bool cgb = false;
    bool nes = false;  // NES/Famicom ROM (FCEUmm core)
    bool snes = false; // SNES/Super Famicom ROM (Snes9x core)
    bool gba = false;  // Game Boy Advance ROM (mGBA core)
    bool md = false;    // Mega Drive / Genesis ROM (Genesis Plus GX core)
    bool vb = false;    // Virtual Boy ROM (Beetle VB core)
    bool n64 = false;   // Nintendo 64 ROM (Mupen64Plus-Next core)
    bool sms = false;   // Master System ROM (.sms, Genesis Plus GX core)
    bool gg = false;    // Game Gear ROM (.gg, Genesis Plus GX core)
    bool sat = false;   // Sega Saturn disc (Yabause core; loaded from its path)
    bool gw = false;    // Game & Watch simulator (.mgw, gw-libretro)
    bool pmini = false; // Pokemon Mini ROM (.min, PokeMini)
    bool gc = false;    // GameCube disc image (launched in the external Dolphin NX)
    bool isGenesis() const { return md || sms || gg; }
    uint64_t size = 0;
    int consoleId() const {
        if (nes) return CON_NES;
        if (snes) return CON_SNES;
        if (gba) return CON_GBA;
        if (md) return CON_MD;
        if (sms) return CON_SMS;
        if (gg) return CON_GG;
        if (vb) return CON_VB;
        if (n64) return CON_N64;
        if (sat) return CON_SAT;
        if (gw) return CON_GW;
        if (pmini) return CON_PMINI;
        if (gc) return CON_GC;
        return cgb ? CON_GBC : CON_GB;
    }
    int coreKind() const {
        if (nes) return CORE_FCEUMM;
        if (snes) return CORE_SNES9X;
        if (gba) return CORE_MGBA;
        if (isGenesis()) return CORE_GENESIS;
        if (vb) return CORE_BEETLE_VB;
        if (n64) return CORE_N64;
        if (gw) return CORE_GW;
        if (pmini) return CORE_POKEMINI;
        if (sat) return CORE_SATURN;
        // GameCube never loads a libretro core (it is handed to Dolphin NX);
        // the value is only a placeholder for code paths never reached.
        if (gc) return CORE_GAMBATTE;
        return CORE_GAMBATTE;
    }
    SDL_Texture* cover = nullptr;
    bool coverTried = false;
};

enum class Screen { Splash, Library, Game, Pause, Settings, Confirm, Logs, Achievements };

// One clickable console button (or extra function chip) in the Controls diagram.
struct ControlDiagramButton {
    int action = -1; // GameAction; -1 = decorative (not selectable)
    float x = 0.0f, y = 0.0f; // center in virtual 1280x720 coords
    float w = 0.0f, h = 0.0f; // hit box
    bool circle = false;
    bool extra = false; // "Funciones" chip below the controller
    const char* text = nullptr; // text drawn inside the physical button
    unsigned fill = 0; // 0xRRGGBB button fill (0 = default)
    unsigned ink = 0;  // 0xRRGGBB label colour (0 = white)
    int glyph = 0;     // direction triangle next to the label: 1 up, 2 down, 3 left, 4 right
};

// NSO-style rewind: periodic in-memory state + screenshot.
struct RewindSnapshot {
    std::vector<uint8_t> state;
    std::vector<uint8_t> thumb;    // 160x144 RGB24 (timeline card)
    std::vector<uint32_t> preview; // ARGB8888 frame shown behind the timeline
    int previewW = 0, previewH = 0;
    uint64_t timeMs = 0;
};

constexpr int kLogVisibleLines = 26;
constexpr const char* kAppVersion = "1.1.0";
constexpr int kManualSlots = 4; // pause menu suspend points (the automatic one is extra)

class App {
public:
    int run(SDL_Window* win, SDL_Renderer* ren, const std::string& selfPath = "");

private:
    // ---- setup / lifecycle ----
    void setupPaths();
    void loadTranslations();
    void initConfig();
    void rescanLibrary();
    void rebuildFiltered(const std::string& keepBase);
    void shutdown();
    std::string configPath() const;
    std::string sessionLockPath() const;
    std::string savePathFor(const std::string& base, const char* ext) const;
    std::string statePathFor(const std::string& base, int slot) const;
    std::string thumbPathFor(const std::string& base, int slot) const;
    bool hasAutoState(const GameEntry& g) const;
    bool hasResumeState(const GameEntry& g) const;

    // Favorites and recently played lists (favorites.txt / recent.txt)
    std::string favoritesPath() const;
    std::string recentPath() const;
    void loadFavorites();
    void saveFavorites();
    void loadRecent();
    void saveRecent();
    bool isFavorite(const std::string& base) const { return favorites_.count(base) != 0; }
    void toggleFavorite(const std::string& base);
    void markRecent(const std::string& base);

    // ---- transitions ----
    void launchGame(int entryIndex, bool resume);
    void launchDolphinNx(GameEntry& g);
    void leaveGameToLibrary(bool saveAuto);
    void enterPause();
    void resumeFromPause();
    void buildPauseBackground();
    void refreshSlotThumb(int slot);
    void openSettings(Screen origin);
    void closeSettings();
    void openConfirm(const std::string& title, const std::string& msg, std::function<void()> onYes,
                     Screen returnTo);
    void startRemap(int action);
    void openLogs();
    void closeLogs();
    void updateKeepAwake(bool active);
    void quitApp();
    // In-app update: a new NRO placed as retro-online.nro.new (via MTP/FTP)
    // is installed and the app relaunches itself through hbmenu.
    bool pendingUpdate() const;
    void checkPendingUpdate();
    void applyUpdateAndRestart();
    bool runningFromNextNro() const;
    bool finishNextInstallIfNeeded();

    // ---- update (one call per frame) ----
    void update();
    void updateSplash();
    void updateLibrary();
    void updateGame();
    void updatePause();
    void pauseActivate(int idx);
    void slotActivate(int slot);
    void updateSettings();
    void updateConfirm();
    void updateLogs();
    void updateAchievements();
    void handleCapture();

    // ---- RetroAchievements ----
    void syncRetroAchievements();
    bool importRaAccountFile();
    void onRetroAchievementsReset();
    bool editTextValue(const char* header, const char* guide, const std::string& current, size_t maxLen,
                       bool password, std::string& out);
    void refreshAchievementList();
    void openAchievements(Screen from);
    void closeAchievements();

    // ---- state save / load ----
    bool writeSaveState(int slot, bool showToast);
    bool readSaveState(int slot, std::vector<uint8_t>& payload);
    void saveThumb(const std::string& base, int slot);
    SDL_Texture* loadThumbTexture(const std::string& base, int slot);
    void loadSlotThumbs();
    void clearSlotThumbs();
    void flushBattery(bool force);
    void refreshBatterySnapshots();
    bool slotExists(const std::string& base, int slot) const;
    // Rewind snapshots at intervals (state + thumbnail) and timeline overlay.
    std::vector<uint8_t> captureThumbRgb();
    void clearRewindSnaps();
    void clearRewindThumbTextures();
    void clearRewindPreviewTexture();
    void openRewindOverlay();
    void closeRewindOverlay(bool resumeAudio);
    void restoreRewindSnapshot(int index);

    // ---- consoles / per-console settings ----
    int consoleGameCount(int id) const;
    std::vector<int> availableConsoles() const; // {CON_ALL, consoles with games...}
    std::string consoleName(int id) const;
    int settingsOwner() const; // console id whose profile the settings screen edits
    void setConsoleFilter(int newFilter, const char* how);
    void cycleConsoleFilter(int dir, const char* how);
    void openConsoleMenu();
    void closeConsoleMenu();
    void selectConsoleMenuItem(int index);
    void resetConsoleMenuSelection();
    bool sanitizeConsoleFilter();

    // ---- core / settings glue ----
    void applyCoreVariables();
    bool linkActive() const {
        // Game Link: Game Boy / Game Boy Color (LAN/internet, or local wireless with
        // modes 3/4) and Game Boy Advance (LAN/internet only, modes 1/2).
        if (settings_.link_mode < 1) return false;
        if (loadingCore_ == CORE_MGBA) {
            return current_ && current_->gba && settings_.link_mode <= 2;
        }
        if (loadingCore_ != CORE_GAMBATTE || settings_.link_mode > 4) return false;
        return current_ && (current_->consoleId() == CON_GB || current_->consoleId() == CON_GBC);
    }
    std::string linkTargetIp() const;
    const char* linkModeKey(int mode) const; // "link.mode.0" .. "link.mode.4"
    // Online 2-player netplay: NES/SNES/MD/SMS/GG/Saturn with
    // "Conexion: Servidor/Cliente" (host = P1, guest = P2, only inputs travel).
    bool netplaySupported(const GameEntry& g) const;
    uint16_t buildLocalPadMask(const bool* held) const;
    void applyPadMask(int port, uint16_t mask);
    void paceFrame();
    std::string ldnStatusText() const;       // Settings > Enlace row: local wireless state
    std::string localIp() const; // cached local IPv4 address (for the server side)
    void audioSink(const int16_t* frames, size_t count);
    static void audioSinkTrampoline(const int16_t* frames, size_t count, void* user);
    void pushToast(const std::string& msg, uint64_t ms = 2400);
    bool mappedHeld(int action) const;
    void syncActionPrev();
    void setAudioSinkEnabled(bool on);
    void updateFps();
    void handleException(const char* where, const std::string& what);

    // ---- settings screen model ----
    static const int kSettingsTabs = 8;
    int languageIndex(const std::string& code) const;
    const char* settingsTabName(int tab) const;
    int settingsItemCount(int tab) const;
    std::string settingsItemLabel(int tab, int i) const;
    std::string settingsItemValue(int tab, int i) const;
    void settingsAdjust(int tab, int i, int dir);
    void settingsActivate(int tab, int i);
    void afterSettingChanged(bool colorChanged);
    // FTP server (Settings > Sistema) and Controls diagram helpers.
    bool syncFtpServer();
    std::string ftpAddress() const;
    bool syncMtpServer();
    std::string mtpStatusText() const;
    void buildControlDiagram(int consoleId, std::vector<ControlDiagramButton>& buttons);
    bool controlDiagramHit(int consoleId, float x, float y, int& action);
    void renderControlsDiagram(int consoleId, int selectedAction);
    void renderControlsTabs();

    // ---- rendering (app_ui.cpp) ----
    void render();
    void renderSplash();
    void renderLibrary();
    void renderGame(bool dim);
    void renderRewindPreview();
    void renderRewindOverlay();
    void renderPause();
    void renderSettings();
    void renderLogs();
    void renderAchievements();
    void renderConfirm();
    void renderRemapOverlay();
    void renderToast();
    void renderUnlockNotice();
    bool captureUnlockScreenshot(RaUnlockNotice& notice);
    bool saveGalleryScreenshot(const std::vector<uint8_t>& rgba);
    void renderEmptyState(const char* title, const char* line1, const char* line2, const char* line3);
    void renderTile(GameEntry& g, float x, float y, float size, bool selected, float scale);
    void renderPlaceholder(const GameEntry& g, float x, float y, float w, float h);
    void drawGameboyGlyph(float cx, float cy, float scale, bool cgb);
    void drawNesGlyph(float cx, float cy, float scale);
    void drawSnesGlyph(float cx, float cy, float scale);
    void drawGbaGlyph(float cx, float cy, float scale);
    void drawMdGlyph(float cx, float cy, float scale);
    void drawVbGlyph(float cx, float cy, float scale);
    void drawN64Glyph(float cx, float cy, float scale);
    void drawSmsGlyph(float cx, float cy, float scale);
    void drawGgGlyph(float cx, float cy, float scale);
    void drawSatGlyph(float cx, float cy, float scale);
    void drawGwGlyph(float cx, float cy, float scale);
    void drawPminiGlyph(float cx, float cy, float scale);
    void drawGcGlyph(float cx, float cy, float scale);
    void drawAllConsolesGlyph(float cx, float cy, float scale);
    void drawConsoleGlyph(int consoleId, float cx, float cy, float scale);
    void drawBadge(float cx, float cy, float radius);
    void drawConsoleBadge(float cx, float cy, float radius, int filter, bool focused);
    void renderConsoleMenu();
    void drawSidebarIcon(int kind, float cx, float cy, SDL_Color color, SDL_Color bg);
    float renderNsHint(float x, float y, const char* btn, const std::string& label);
    float renderNsHintRight(float rightX, float y, const char* btn, const std::string& label);
    void renderNsHintDark(float x, float y, const char* btn, const std::string& label);
    void drawBottomFade(float height, float x0 = 0.0f, float width = -1.0f);

    // ---- members ----
    SDL_Window* win_ = nullptr;
    SDL_Renderer* ren_ = nullptr;
    SDL_Surface* frameSurf_ = nullptr;
    Gfx gfx_;
    Input input_;
    AudioOut audio_;
    CoreHost core_;
    Settings settings_;
    FrameShader shader_;
    SDL_Texture* pauseBgTex_ = nullptr;
    std::vector<uint32_t> pauseBg_;
    int pauseBgW_ = 0, pauseBgH_ = 0;

    Screen screen_ = Screen::Splash;
    std::vector<GameEntry> games_;
    std::vector<int> filtered_;
    std::set<std::string> favorites_;            // ROM base names marked as favourite
    std::map<std::string, uint64_t> recent_;     // ROM base name -> last played (unix time)
    int selected_ = 0;
    int topRow_ = 0;
    bool quit_ = false;

    // splash / library layout
    uint64_t splashStartMs_ = 0;
    bool sidebarFocus_ = false;
    int sidebarIndex_ = 0;
    int libraryMode_ = 0; // 0 todos, 1 puntos de suspension (con partida automatica)
    bool consoleMenuOpen_ = false; // console dropdown opened with A on the badge / Y
    int consoleMenuIndex_ = 0;     // index inside availableConsoles()
    float scrollY_ = 0.0f;
    float selPop_ = 1.0f;
    bool manualScroll_ = false; // touch-dragged position (temporarily ignore auto-scroll to selection)
    bool libTouchActive_ = false;
    bool libDragging_ = false;
    bool libDragFromGrid_ = false;
    float libTouchStartY_ = 0.0f;
    float libTouchPrevX_ = 0.0f, libTouchPrevY_ = 0.0f;
    float libDragVel_ = 0.0f; // virtual px/s while dragging
    uint64_t libDragLastMs_ = 0;
    bool libInertia_ = false;
    float libInertiaVel_ = 0.0f;
    uint64_t libInertiaLastMs_ = 0;
    bool previousCrash_ = false;

    GameEntry* current_ = nullptr;
    int currentIndex_ = -1;
    int loadingCore_ = CORE_GAMBATTE; // CoreKind of the game being launched / loaded
    std::vector<uint8_t> romData_; // kept alive while the core is loaded
    uint64_t romHash_ = 0;
    std::vector<uint8_t> lastBattery_;
    std::vector<uint8_t> lastRtc_;
    uint64_t lastFlushMs_ = 0;
    SDL_Texture* frameTex_ = nullptr;
    SDL_Texture* thumbTex_[6] = {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};

    // pause menu: left column (7 items) + right column with the 4 suspend point slots
    int pauseIndex_ = 0;
    bool pauseSidebar_ = true; // true = focus on the left menu, false = focus on the slot cards
    int slotIndex_ = 0;
    static const int kPauseItems = 7;

    // settings
    Screen settingsOrigin_ = Screen::Library;
    bool settingsSidebar_ = true;
    int settingsTab_ = 0;
    int settingsIndex_ = 0;
    bool controlsDiagram_ = true; // Controles: diagram view (X / tabs switch to list)
    FtpServer ftp_;
    MtpServer mtp_;
    // Online 2-player netplay: host = player 1, guest = player 2.
    Netplay netplay_;
    bool netplaySession_ = false;    // current game was launched in online 2P mode
    bool netplayInputsBegun_ = false;
    int netplayCapturedFrame_ = -1;  // logical frame whose local input was queued/sent
    uint32_t netplayFrame_ = 0;      // lockstep simulation frame
    std::string netplayOverlay_;     // persistent message over the game frame
    bool netplayWaitLogged_ = false;

    // Local wireless Game Link (LDN): room state while a GB/GBC game
    // with link_mode 3 (create room) or 4 (find room) is running.
    LdnLink ldn_;
    int ldnHostIp_[4] = {0, 0, 0, 0}; // room IPv4 octets (join mode -> core "Network Client")
    std::string ldnMyIp_;
    bool ldnPrevPeer_ = false;
    uint64_t ldnRefreshMs_ = 0;
    std::string lastMtpError_; // last MtpServer::start failure (shown in Estado MTP)
    bool capturing_ = false;
    int captureAction_ = -1;
    uint64_t captureDeadline_ = 0;
    int repeatDir_ = 0; // held Left/Right auto-repeat in the settings rows
    uint64_t repeatNextMs_ = 0;
    int touchHoldRow_ = -1; // touch-hold repeat on selector rows
    int touchHoldDir_ = 0;
    uint64_t touchRepeatNextMs_ = 0;
    mutable std::string localIpCache_;
    mutable uint64_t localIpCacheMs_ = 0;

    // logs
    std::vector<std::string> logLines_;
    int logScroll_ = 0;

    // RetroAchievements (client + achievement list screen)
    RetroAchievements ra_;
    std::deque<std::string> raToastQueue_;
    std::deque<RaUnlockNotice> raUnlockQueue_;
    RaUnlockNotice raUnlock_;
    uint64_t raUnlockStart_ = 0;
    uint64_t raUnlockUntil_ = 0;
    SDL_Texture* raThumbTex_ = nullptr;
    Screen achievementsReturn_ = Screen::Pause;
    std::vector<RaAchievementView> achievementList_;
    std::string achievementTitle_, achievementSummary_;
    int achievementSel_ = 0;
    int achievementTop_ = 0;
    bool achievementReloadPending_ = false;

    // in-app update prompt and own NRO path (argv[0])
    std::string selfPath_;
    bool updatePrompted_ = false;
    uint64_t lastUpdateCheckMs_ = 0;

    // confirm
    std::string confirmTitle_, confirmMsg_;
    Screen confirmReturn_ = Screen::Pause;
    std::function<void()> confirmAction_;

    // toast
    std::string toast_;
    uint64_t toastUntil_ = 0;

    // keep the console awake while MTP is connected (configurable)
    bool keepAwakeApplied_ = false;
    bool keepAwakePrev_ = false;
    bool keepAwakePrevValid_ = false;
    uint64_t keepAwakeLastReportMs_ = 0;

    // touch tap for the current frame (virtual 1280x720 coordinates)
    bool tapThisFrame_ = false;
    float tapVx_ = 0.0f, tapVy_ = 0.0f;

    // emulation timing / state
    double nextFrame_ = 0.0;
    uint64_t frameCounter_ = 0;
    double fpsAvg_ = 0.0;
    int fpsFrames_ = 0;
    uint64_t fpsLastMs_ = 0;
    bool actionPrev_[GA_COUNT] = {};
    bool fastForward_ = false;
    bool pauseComboPrev_ = false; // ZL+ZR edge detector for the pause menu
    bool audioSinkOn_ = false;
    // NSO-style rewind timeline: last kMaxRewindSnaps states captured
    // every ~2 s with a 160x144 thumbnail; ZL opens the overlay to choose one.
    bool rewindPrev_ = false;
    bool rewindOverlayOpen_ = false;
    int rewindIndex_ = 0;
    uint64_t rewindOpenMs_ = 0;
    uint64_t lastRewindSnapMs_ = 0;
    std::vector<RewindSnapshot> rewindSnaps_;
    std::vector<SDL_Texture*> rewindThumbTex_;
    SDL_Texture* rewindPreviewTex_ = nullptr;
    int rewindPreviewSel_ = -1;
    bool lastLaunchResumed_ = false;
    bool linkConnectedPrev_ = false;
    uint64_t firstUpdateLoggedMs_ = 0;
    bool dpadLogged_ = false;
    uint8_t playersLoggedMask_ = 0;

#ifdef RETRO_HOST_TEST
    // Desktop-only automation used to exercise the UI headlessly.
    void hostAutopilot(int frame);
    void hostPostFrame(int frame);
    int hostFrame_ = 0;
    std::string hostShotDir_;
    std::string hostPendingShot_;
#endif
};
