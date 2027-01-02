// RetroAchievements client built on rcheevos' high-level rc_client API.
//
// HTTP requests are executed on a worker thread (the Switch UI thread must
// never block on TLS); completed responses are handed back to rc_client from
// the main thread in update(). All rc_client entry points are main-thread only.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

class CoreHost;

struct RaAchievementView {
    uint32_t id = 0;
    std::string title;
    std::string description;
    std::string progress;
    uint32_t points = 0;
    bool unlocked = false;
    bool unsupported = false;
    bool unofficial = false;
    int state = 0;
    float percent = 0.0f;
};

// Rich toast payload for unlocks/completions (rendered as a top-right card).
struct RaUnlockNotice {
    bool gameCompleted = false;
    std::string title;
    uint32_t points = 0;
    std::vector<uint8_t> thumb; // optional square RGBA thumbnail for the toast
    int thumb_w = 0;
    int thumb_h = 0;
};

class RetroAchievements {
public:
    RetroAchievements();
    ~RetroAchievements();
    RetroAchievements(const RetroAchievements&) = delete;
    RetroAchievements& operator=(const RetroAchievements&) = delete;

    void init(const std::string& appVersion, CoreHost* core);
    void shutdown();

    void setResetCallback(std::function<void()> onReset);

    // Applies the RA settings. Safe to call every time Settings changes.
    void applyConfig(bool enabled, const std::string& username, const std::string& token,
                     bool hardcore, bool unofficial, const std::string& host);

    // Called after core_.load() completed. Computes the rcheevos hash and
    // starts loading the game (rc_client waits for login if still connecting).
    void gameStarted(int retroConsoleId, const std::vector<uint8_t>& rom);
    // Called when leaving the game / closing the app (before core_.unload()).
    void gameStopped();

    // Main thread, once per App frame.
    void update();
    // Main thread, once per emulated frame right after core_.runFrame().
    void onFrame();
    // Core was reset by the frontend (pause menu or hardcore RESET event).
    void notifyCoreReset();

    // Logs out and logs in again with the current settings, reloading the game.
    void reconnect();
    // Unloads and reloads the current game data (e.g. unofficial toggle).
    void reloadGame();
    // Clears local unlocks/progress/pending awards and writes an empty cached
    // startsession for the current game, then reloads it. Does not touch the
    // RetroAchievements account; used for testing and local replayability.
    bool resetLocalGameProgress();

    bool enabled() const;
    bool hardcoreActive() const;
    bool loggedIn() const;
    bool loginPending() const;
    bool gameActive() const;
    bool gameLoaded() const;
    bool gameLoadPending() const;
    bool hasUnsupportedGame() const;

    std::string statusText() const;
    std::string progressText() const;
    std::string gameTitle() const;
    std::string lastError() const;

    bool takeNotification(std::string& out);
    bool takeUnlockNotice(RaUnlockNotice& out);
    std::vector<RaAchievementView> achievements() const;
    std::string rawUserAgentClause() const; // diagnostics/tests

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
