#include "retroachievements.h"

#include "core_host.h"
#include "fs_utils.h"
#include "http_client.h"
#include "i18n.h"
#include "settings.h"

#include <rc_client.h>
#include <rc_consoles.h>
#include <rc_hash.h>
#include <rc_libretro.h>
#include <rc_version.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <deque>
#include <mutex>
#include <thread>
#include <utility>

namespace {

CoreHost* g_memoryCore = nullptr;

// RetroAchievements injects zero-point server notices ("Warning: Unknown
// Emulator", etc.) as achievements with IDs from 101000001 up. They are not
// real achievements: keep them out of the list, toasts and local unlock files.
bool isServerWarningAchievement(uint32_t id) { return id >= 101000001u; }

void RC_CCONV raVerbose(const char* message) {
    if (message && *message) fsx::log_msg("ra: mem: %s", message);
}

void getCoreMemoryInfo(uint32_t id, rc_libretro_core_memory_info_t* info) {
    info->data = nullptr;
    info->size = 0;
    if (!g_memoryCore) return;
    info->data = static_cast<uint8_t*>(g_memoryCore->getMemoryData(id));
    info->size = g_memoryCore->getMemorySize(id);
}

uint32_t rcConsoleForRetro(int retroConsoleId) {
    switch (retroConsoleId) {
        case CON_GB: return RC_CONSOLE_GAMEBOY;
        case CON_GBC: return RC_CONSOLE_GAMEBOY_COLOR;
        case CON_NES: return RC_CONSOLE_NINTENDO;
        case CON_SNES: return RC_CONSOLE_SUPER_NINTENDO;
        case CON_GBA: return RC_CONSOLE_GAMEBOY_ADVANCE;
        case CON_MD: return RC_CONSOLE_MEGA_DRIVE;
        case CON_SMS: return RC_CONSOLE_MASTER_SYSTEM;
        case CON_GG: return RC_CONSOLE_GAME_GEAR;
        case CON_VB: return RC_CONSOLE_VIRTUAL_BOY;
        case CON_N64: return RC_CONSOLE_NINTENDO_64;
        case CON_PMINI: return RC_CONSOLE_POKEMON_MINI;
        default: return 0;
    }
}

std::string shorten(const std::string& s, size_t maxLen) {
    if (s.size() <= maxLen) return s;
    if (maxLen <= 1) return s.substr(0, maxLen);
    return s.substr(0, maxLen - 1) + "…";
}

// Extracts a query/form parameter without full URL decoding. r/m/a/h values
// used below are plain identifiers and hashes, so no decoding is required.
std::string form_param(const std::string& body, const char* key) {
    const size_t keyLen = strlen(key);
    size_t pos = 0;
    while (pos <= body.size()) {
        size_t end = body.find('&', pos);
        if (end == std::string::npos) end = body.size();
        if (end - pos > keyLen && body.compare(pos, keyLen, key) == 0 && body[pos + keyLen] == '=') {
            return body.substr(pos + keyLen + 1, end - pos - keyLen - 1);
        }
        if (end >= body.size()) break;
        pos = end + 1;
    }
    return "";
}

std::string cache_name_for_request(const std::string& r, const std::string& hash) {
    if (r == "login2") return "login.json";
    if (r == "achievementsets" && !hash.empty()) return "sets_" + hash + ".json";
    if (r == "startsession" && !hash.empty()) return "session_" + hash + ".json";
    return "";
}

std::string pending_key(const std::string& body) {
    return form_param(body, "a") + "|" + form_param(body, "h") + "|" + form_param(body, "m");
}

bool response_ok(const std::string& body) {
    return body.find("\"Success\":true") != std::string::npos ||
           body.find("\"Success\": true") != std::string::npos;
}

bool json_contains_id(const std::string& json, uint32_t id) {
    const std::string n = std::to_string(id);
    static const char* const patterns[] = {"\"ID\":%s,", "\"ID\": %s,", "\"ID\":%s}", "\"ID\": %s}"};
    for (const char* pat : patterns) {
        std::string needle = pat;
        size_t p = needle.find("%s");
        needle.replace(p, 2, n);
        if (json.find(needle) != std::string::npos) return true;
    }
    return false;
}

bool append_json_array_entry(std::string& json, const std::string& key, const std::string& entry) {
    const std::string m1 = "\"" + key + "\":[";
    const std::string m2 = "\"" + key + "\": [";
    size_t pos = json.find(m1);
    size_t markerLen = m1.size();
    if (pos == std::string::npos) {
        pos = json.find(m2);
        markerLen = m2.size();
    }
    if (pos == std::string::npos) return false;
    const size_t arrStart = pos + markerLen;
    const size_t arrEnd = json.find(']', arrStart);
    if (arrEnd == std::string::npos) return false;
    size_t k = arrStart;
    while (k < arrEnd && (json[k] == ' ' || json[k] == '\t' || json[k] == '\r' || json[k] == '\n')) ++k;
    const bool empty = (k == arrEnd);
    const std::string ins = (empty ? "" : ",") + entry;
    json.insert(arrEnd, ins);
    return true;
}

// Merges unlocks earned locally (and possibly not yet uploaded) into a cached
// startsession response, so offline sessions still show them as unlocked.
void inject_local_unlocks(std::string& sessionJson, const std::string& localLines) {
    size_t pos = 0;
    while (pos < localLines.size()) {
        size_t end = localLines.find('\n', pos);
        if (end == std::string::npos) end = localLines.size();
        std::string line = localLines.substr(pos, end - pos);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        pos = end + 1;
        if (line.empty()) continue;
        unsigned id = 0;
        int hardcore = 0;
        unsigned long long when = 0;
        if (sscanf(line.c_str(), "%u|%d|%llu", &id, &hardcore, &when) != 3 || id == 0) continue;
        if (json_contains_id(sessionJson, id)) continue;
        char entry[96];
        snprintf(entry, sizeof(entry), "{\"ID\":%u,\"When\":%llu}", id, when);
        append_json_array_entry(sessionJson, hardcore ? "HardcoreUnlocks" : "Unlocks", entry);
    }
}

} // namespace

struct RetroAchievements::Impl {
    struct HttpJob {
        std::string method;
        std::string url;
        std::string body;
        std::string contentType;
        rc_client_server_callback_t callback = nullptr;
        void* callbackData = nullptr;
        rc_client_t* client = nullptr;
    };
    struct HttpDone {
        HttpResult result;
        HttpJob job;
    };

    rc_client_t* client = nullptr;
    CoreHost* core = nullptr;
    rc_libretro_memory_regions_t memory{};
    bool memoryInited = false;

    bool enabled = false;
    bool hardcore = false;
    bool unofficial = false;
    std::string username, token, host;
    bool configSeen = false;

    bool loggedIn = false;
    bool loginPending = false;
    bool gameActive = false;
    bool gameLoaded = false;
    bool gameLoadPending = false;
    bool gameSupported = false;
    bool hasPendingGame = false;
    int mappedConsole = 0;
    std::string pendingHash;
    std::string gameTitle;
    std::string lastError;
    std::string loadError;
    std::string userAgent;

    bool pendingReset = false;
    bool loggedFirstFrame = false;
    bool offline = false;       // last API response came from the offline cache
    bool progressDirty = false; // local achievement progress changed since last save
    std::string cacheDir;
    std::function<void()> onReset;
    std::deque<std::string> notifications;
    std::deque<RaUnlockNotice> unlockNotices;

    std::thread worker;
    std::mutex mutex;
    std::condition_variable cv;
    std::deque<HttpJob> jobs;
    std::deque<HttpDone> done;
    bool stopping = false;

    // ---- rc_client callbacks (always on the main thread) ----
    static uint32_t RC_CCONV readMemoryCb(uint32_t address, uint8_t* buffer, uint32_t numBytes, rc_client_t* cl) {
        Impl* impl = static_cast<Impl*>(rc_client_get_userdata(cl));
        if (!impl || !impl->memoryInited || !buffer || numBytes == 0) return 0;
        return rc_libretro_memory_read(&impl->memory, address, buffer, numBytes);
    }

    static rc_clock_t RC_CCONV timeCb(const rc_client_t*) {
        return static_cast<rc_clock_t>(fsx::monotonic_ms());
    }

    static void RC_CCONV logCb(const char* message, const rc_client_t*) {
        if (message && *message) fsx::log_msg("ra: %s", message);
    }

    static void RC_CCONV serverCallCb(const rc_api_request_t* request, rc_client_server_callback_t callback,
                                      void* callbackData, rc_client_t* cl) {
        Impl* impl = static_cast<Impl*>(rc_client_get_userdata(cl));
        if (!impl || !request || !callback) return;
        HttpJob job;
        job.client = cl;
        job.callback = callback;
        job.callbackData = callbackData;
        job.url = request->url ? request->url : "";
        if (request->post_data) {
            job.method = "POST";
            job.body = request->post_data;
        } else {
            job.method = "GET";
        }
        if (request->content_type) job.contentType = request->content_type;
        {
            std::lock_guard<std::mutex> lk(impl->mutex);
            if (impl->stopping) {
                // Shutdown in progress: fail the request immediately.
                rc_api_server_response_t resp{};
                resp.body = "";
                resp.body_length = 0;
                resp.http_status_code = RC_API_SERVER_RESPONSE_CLIENT_ERROR;
                callback(&resp, callbackData);
                return;
            }
            impl->jobs.push_back(std::move(job));
        }
        impl->cv.notify_one();
    }

    static void RC_CCONV loginCb(int result, const char* errorMessage, rc_client_t* cl, void* userdata) {
        (void)cl;
        Impl* impl = static_cast<Impl*>(userdata);
        if (!impl) return;
        impl->loginPending = false;
        if (result == RC_OK) {
            impl->loggedIn = true;
            impl->lastError.clear();
            const rc_client_user_t* user = rc_client_get_user_info(cl);
            fsx::log_msg("ra: sesion iniciada como %s (%s, %u puntos, %u softcore)",
                         user && user->username ? user->username : "?",
                         user && user->display_name ? user->display_name : "?",
                         user ? user->score : 0, user ? user->score_softcore : 0);
            // A game may have been prepared while logged out (e.g. RA enabled
            // mid-game, or a previous login failed): load it now that login succeeded.
            if (impl->enabled && impl->hasPendingGame && impl->gameActive && impl->gameSupported &&
                !impl->gameLoaded && !impl->gameLoadPending) {
                impl->startGameLoad();
            }
        } else {
            impl->loggedIn = false;
            impl->lastError = errorMessage && *errorMessage ? errorMessage : rc_error_str(result);
            fsx::log_msg("ra: login fallo (resultado=%d): %s", result, impl->lastError.c_str());
        }
    }

    static void RC_CCONV loadGameCb(int result, const char* errorMessage, rc_client_t* cl, void* userdata) {
        Impl* impl = static_cast<Impl*>(userdata);
        if (!impl) return;
        impl->gameLoadPending = false;
        if (result == RC_OK) {
            impl->gameLoaded = true;
            impl->loadError.clear();
            const rc_client_game_t* info = rc_client_get_game_info(cl);
            impl->gameTitle = info && info->title ? info->title : "";
            // Restore locally saved progress (partial progress / measured values).
            impl->loadProgress();
            rc_client_user_game_summary_t summary{};
            rc_client_get_user_game_summary(cl, &summary);
            const uint32_t total = summary.num_core_achievements + summary.num_unofficial_achievements;
            fsx::log_msg("ra: juego cargado id=%u '%s' logros=%u/%u puntos=%u/%u",
                         info ? info->id : 0, impl->gameTitle.c_str(), summary.num_unlocked_achievements, total,
                         summary.points_unlocked, summary.points_core);
            if (!impl->gameTitle.empty()) {
                impl->notifications.push_back(i18n::trf("ra.toast.loaded", impl->gameTitle.c_str(),
                                                        summary.num_unlocked_achievements, total));
            }
        } else {
            impl->gameLoaded = false;
            impl->loadError = errorMessage && *errorMessage ? errorMessage : rc_error_str(result);
            if (result == RC_NO_GAME_LOADED) impl->loadError = i18n::tr("ra.progress.unidentified");
            fsx::log_msg("ra: juego no cargado (resultado=%d): %s", result, impl->loadError.c_str());
        }
    }

    static void RC_CCONV eventCb(const rc_client_event_t* event, rc_client_t* cl) {
        if (!event) return;
        Impl* impl = static_cast<Impl*>(rc_client_get_userdata(cl));
        if (!impl) return;
        switch (event->type) {
            case RC_CLIENT_EVENT_ACHIEVEMENT_TRIGGERED: {
                const rc_client_achievement_t* ach = event->achievement;
                if (!ach) break;
                const char* title = ach->title ? ach->title : "?";
                if (isServerWarningAchievement(ach->id)) {
                    fsx::log_msg("ra: aviso del servidor: '%s'", title);
                    break;
                }
                fsx::log_msg("ra: LOGRO DESBLOQUEADO id=%u '%s' (%u pts, hardcore=%d, softcore=%d)", ach->id, title,
                             ach->points, (ach->unlocked & RC_CLIENT_ACHIEVEMENT_UNLOCKED_HARDCORE) ? 1 : 0,
                             (ach->unlocked & RC_CLIENT_ACHIEVEMENT_UNLOCKED_SOFTCORE) ? 1 : 0);
                impl->unlockNotices.push_back(RaUnlockNotice{false, title, ach->points});
                impl->progressDirty = true;
                impl->recordLocalUnlock(ach->id, (ach->unlocked & RC_CLIENT_ACHIEVEMENT_UNLOCKED_HARDCORE) != 0);
                break;
            }
            case RC_CLIENT_EVENT_GAME_COMPLETED: {
                fsx::log_msg("ra: juego completado (%s)", impl->gameTitle.c_str());
                impl->unlockNotices.push_back(RaUnlockNotice{true, impl->gameTitle, 0});
                impl->progressDirty = true;
                break;
            }
            case RC_CLIENT_EVENT_ACHIEVEMENT_PROGRESS_INDICATOR_UPDATE:
            case RC_CLIENT_EVENT_ACHIEVEMENT_PROGRESS_INDICATOR_SHOW:
            case RC_CLIENT_EVENT_ACHIEVEMENT_PROGRESS_INDICATOR_HIDE:
                impl->progressDirty = true;
                break;
            case RC_CLIENT_EVENT_RESET:
                fsx::log_msg("ra: evento RESET (hardcore activado con juego cargado)");
                impl->pendingReset = true;
                break;
            case RC_CLIENT_EVENT_DISCONNECTED:
                fsx::log_msg("ra: AVISO desconectado; quedan logros pendientes de subir");
                break;
            case RC_CLIENT_EVENT_RECONNECTED:
                fsx::log_msg("ra: reconectado; logros pendientes subidos");
                break;
            case RC_CLIENT_EVENT_SERVER_ERROR:
                if (event->server_error) {
                    fsx::log_msg("ra: ERROR del servidor api=%s result=%d related=%u: %s",
                                 event->server_error->api ? event->server_error->api : "?",
                                 event->server_error->result, event->server_error->related_id,
                                 event->server_error->error_message ? event->server_error->error_message : "?");
                }
                break;
            case RC_CLIENT_EVENT_LEADERBOARD_SUBMITTED:
                if (event->leaderboard) {
                    fsx::log_msg("ra: leaderboard enviado id=%u '%s'", event->leaderboard->id,
                                 event->leaderboard->title ? event->leaderboard->title : "?");
                }
                break;
            default:
                break;
        }
    }

    // ---- helpers ----
    std::string cachePath(const std::string& name) const {
        if (cacheDir.empty()) return "";
        return fsx::path_join(cacheDir, name);
    }

    bool loadCache(const std::string& name, std::string& out) const {
        if (name.empty() || cacheDir.empty()) return false;
        std::vector<uint8_t> data;
        if (!fsx::read_file(cachePath(name), data) || data.empty()) return false;
        out.assign(reinterpret_cast<const char*>(data.data()), data.size());
        return true;
    }

    void storeCache(const std::string& name, const std::string& body) const {
        if (name.empty() || cacheDir.empty()) return;
        fsx::write_file_atomic(cachePath(name), body.data(), body.size());
    }

    std::vector<std::string> loadPending() const {
        std::vector<std::string> lines;
        std::string text;
        if (!loadCache("pending.txt", text)) return lines;
        size_t pos = 0;
        while (pos < text.size()) {
            size_t end = text.find('\n', pos);
            if (end == std::string::npos) end = text.size();
            std::string line = text.substr(pos, end - pos);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!line.empty()) lines.push_back(std::move(line));
            pos = end + 1;
        }
        return lines;
    }

    void storePending(const std::vector<std::string>& lines) const {
        if (cacheDir.empty()) return;
        if (lines.empty()) {
            remove(cachePath("pending.txt").c_str());
            return;
        }
        std::string text;
        for (const std::string& line : lines) {
            text += line;
            text += '\n';
        }
        fsx::write_file_atomic(cachePath("pending.txt"), text.data(), text.size());
    }

    // Worker thread: remember an award request that could not be delivered so
    // it can be retried when the network comes back (even after an app restart).
    void addPending(const std::string& body) {
        if (cacheDir.empty()) return;
        if (form_param(body, "a").empty() || form_param(body, "m").empty()) return; // not an award request
        const std::string key = pending_key(body);
        std::vector<std::string> lines = loadPending();
        for (const std::string& line : lines) {
            if (pending_key(line) == key) return;
        }
        lines.push_back(body);
        storePending(lines);
        fsx::log_msg("ra: logro pendiente guardado offline (%u en cola)", (unsigned)lines.size());
    }

    // Worker thread: replay pending award requests after any successful API
    // call. Runs synchronously before delivering the current response.
    void replayPending(const std::string& apiUrl) {
        if (cacheDir.empty() || apiUrl.find("dorequest.php") == std::string::npos) return;
        std::vector<std::string> lines = loadPending();
        if (lines.empty()) return;
        std::vector<std::string> remaining;
        bool changed = false;
        for (size_t i = 0; i < lines.size(); ++i) {
            const HttpResult rr = http_request("POST", apiUrl, lines[i], "application/x-www-form-urlencoded",
                                               userAgent, 12000);
            if (rr.ok && rr.status == 200 && response_ok(rr.body)) {
                changed = true;
                fsx::log_msg("ra: logro pendiente subido (%u restantes)", (unsigned)(lines.size() - i - 1));
                continue;
            }
            for (size_t j = i; j < lines.size(); ++j) remaining.push_back(lines[j]);
            if (!rr.ok) {
                fsx::log_msg("ra: aun sin conexion para subir pendientes (%s)", rr.error.c_str());
            } else {
                fsx::log_msg("ra: servidor rechazo un pendiente (HTTP %d)", rr.status);
            }
            break;
        }
        if (changed) storePending(remaining);
    }

    void saveProgress() {
        progressDirty = false;
        if (!client || !gameLoaded || pendingHash.empty() || cacheDir.empty()) return;
        const size_t sz = rc_client_progress_size(client);
        if (sz == 0) return;
        std::vector<uint8_t> buf(sz);
        const int rc = rc_client_serialize_progress_sized(client, buf.data(), buf.size());
        if (rc != RC_OK) {
            fsx::log_msg("ra: ERROR al serializar progreso local (resultado=%d)", rc);
            return;
        }
        fsx::write_file_atomic(cachePath("progress_" + pendingHash + ".bin"), buf.data(), buf.size());
    }

    void loadProgress() {
        if (!client || !gameLoaded || pendingHash.empty() || cacheDir.empty()) return;
        std::vector<uint8_t> data;
        if (!fsx::read_file(cachePath("progress_" + pendingHash + ".bin"), data) || data.empty()) return;
        const int rc = rc_client_deserialize_progress_sized(client, data.data(), data.size());
        if (rc == RC_OK) {
            fsx::log_msg("ra: progreso local restaurado (%u bytes) para %s", (unsigned)data.size(),
                         pendingHash.c_str());
        } else {
            fsx::log_msg("ra: no se pudo restaurar el progreso local (resultado=%d)", rc);
        }
    }

    // Remembers unlocks locally so an offline startsession can still mark them
    // as unlocked (also used until the server session includes a pending unlock).
    void recordLocalUnlock(uint32_t id, bool hardcore) {
        if (pendingHash.empty() || cacheDir.empty() || id == 0 || isServerWarningAchievement(id)) return;
        const std::string name = "unlocks_" + pendingHash + ".txt";
        std::string text;
        loadCache(name, text);
        const std::string prefix = std::to_string(id) + "|" + (hardcore ? "1" : "0") + "|";
        size_t pos = 0;
        while (pos < text.size()) {
            size_t end = text.find('\n', pos);
            if (end == std::string::npos) end = text.size();
            if (text.compare(pos, prefix.size(), prefix) == 0) return; // already recorded
            pos = end + 1;
        }
        char line[96];
        snprintf(line, sizeof(line), "%u|%d|%llu\n", id, hardcore ? 1 : 0,
                 static_cast<unsigned long long>(time(nullptr)));
        text += line;
        storeCache(name, text);
    }

    void destroyMemory() {
        if (memoryInited) {
            rc_libretro_memory_destroy(&memory);
            memset(&memory, 0, sizeof(memory));
            memoryInited = false;
        }
    }

    void clearGameRuntime() {
        gameLoaded = false;
        gameLoadPending = false;
        gameTitle.clear();
        loadError.clear();
        pendingReset = false;
        loggedFirstFrame = false;
        progressDirty = false;
    }

    void startLogin() {
        if (!client || !enabled || username.empty() || token.empty()) return;
        if (loginPending) return;
        loggedIn = false;
        loginPending = true;
        lastError.clear();
        fsx::log_msg("ra: iniciando sesion como '%s' (token=%u chars)", username.c_str(), (unsigned)token.size());
        rc_client_begin_login_with_token(client, username.c_str(), token.c_str(), &Impl::loginCb, this);
    }

    void startGameLoad() {
        if (!client || !enabled || !hasPendingGame || !gameSupported) return;
        clearGameRuntime();
        destroyMemory();
        if (mappedConsole == 0 || pendingHash.empty()) return;
        g_memoryCore = core;
        rc_libretro_memory_init(&memory, core ? core->memoryMap() : nullptr, &getCoreMemoryInfo, mappedConsole);
        memoryInited = true;
        fsx::log_msg("ra: mapa de memoria preparado (%u regiones, %u bytes) para RC consola %d",
                     (unsigned)memory.count, (unsigned)memory.total_size, mappedConsole);
        gameLoadPending = true;
        fsx::log_msg("ra: cargando juego hash=%s", pendingHash.c_str());
        rc_client_begin_load_game(client, pendingHash.c_str(), &Impl::loadGameCb, this);
    }

    void reloadGameInternal() {
        if (!client) return;
        rc_client_unload_game(client);
        destroyMemory();
        clearGameRuntime();
        if (enabled && gameSupported && hasPendingGame) {
            if (loggedIn || loginPending) startGameLoad();
            else if (!username.empty() && !token.empty()) startLogin();
        }
    }

    void logoutAndClear() {
        if (client) rc_client_logout(client);
        destroyMemory();
        loggedIn = false;
        loginPending = false;
        clearGameRuntime();
    }

    void drainCompleted() {
        std::deque<HttpDone> local;
        {
            std::lock_guard<std::mutex> lk(mutex);
            local.swap(done);
        }
        for (HttpDone& d : local) {
            if (!d.job.callback) continue;
            const std::string r = form_param(d.job.body, "r");
            const std::string hash = form_param(d.job.body, "m");
            const std::string cacheName = cache_name_for_request(r, hash);
            std::string cachedBody;

            const bool tempFail = d.result.ok && (d.result.status >= 500 || d.result.status == 429);
            if (d.result.ok) {
                offline = false;
                if (d.result.status == 200 && !cacheName.empty()) storeCache(cacheName, d.result.body);
                if (r == "login2" && (d.result.status == 401 || d.result.status == 403) &&
                    !cacheName.empty()) {
                    remove(cachePath(cacheName).c_str());
                }
            }
            if ((!d.result.ok || tempFail) && !cacheName.empty() && loadCache(cacheName, cachedBody)) {
                offline = true;
                fsx::log_msg("ra: sin conexion; usando cache offline para r=%s (%u bytes)", r.c_str(),
                             (unsigned)cachedBody.size());
                if (r == "startsession" && !hash.empty()) {
                    std::string localUnlocks;
                    if (loadCache("unlocks_" + hash + ".txt", localUnlocks)) {
                        inject_local_unlocks(cachedBody, localUnlocks);
                    }
                }
            }

            rc_api_server_response_t resp{};
            if (!cachedBody.empty()) {
                resp.body = cachedBody.c_str();
                resp.body_length = cachedBody.size();
                resp.http_status_code = 200;
            } else if (d.result.ok) {
                resp.body = d.result.body.c_str();
                resp.body_length = d.result.body.size();
                resp.http_status_code = d.result.status;
            } else {
                resp.body = "";
                resp.body_length = 0;
                resp.http_status_code = RC_API_SERVER_RESPONSE_CLIENT_ERROR;
            }
            d.job.callback(&resp, d.job.callbackData);
        }
    }

    void handlePendingReset() {
        if (!pendingReset) return;
        pendingReset = false;
        fsx::log_msg("ra: aplicando RESET del sistema por hardcore");
        if (onReset) onReset();
        if (client) rc_client_reset(client);
    }

    void workerLoop() {
        for (;;) {
            HttpJob job;
            {
                std::unique_lock<std::mutex> lk(mutex);
                cv.wait(lk, [this]() { return stopping || !jobs.empty(); });
                if (stopping && jobs.empty()) return;
                job = std::move(jobs.front());
                jobs.pop_front();
            }
            const auto t0 = std::chrono::steady_clock::now();
            HttpResult result = http_request(job.method, job.url, job.body, job.contentType, userAgent, 12000);
            const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                                     std::chrono::steady_clock::now() - t0)
                                     .count();
            std::string safeUrl = job.url;
            const size_t q = safeUrl.find('?');
            if (q != std::string::npos) safeUrl.resize(q);
            if (result.ok) {
                fsx::log_msg("ra: http %s %s -> %d (%u bytes, %lld ms)", job.method.c_str(), safeUrl.c_str(),
                             result.status, (unsigned)result.body.size(), (long long)elapsed);
            } else {
                fsx::log_msg("ra: http %s %s -> ERROR: %s (%lld ms)", job.method.c_str(), safeUrl.c_str(),
                             result.error.c_str(), (long long)elapsed);
            }
            if (result.ok && result.status == 200) {
                // Network works again: deliver any unlocks saved while offline.
                replayPending(job.url);
            } else if (!result.ok && form_param(job.body, "r") == "awardachievement") {
                addPending(job.body);
            }
            std::lock_guard<std::mutex> lk(mutex);
            if (stopping) return;
            done.push_back(HttpDone{std::move(result), std::move(job)});
        }
    }

    void startWorker() {
        stopping = false;
        worker = std::thread([this]() { workerLoop(); });
    }

    void stopWorker() {
        {
            std::lock_guard<std::mutex> lk(mutex);
            if (stopping) return;
            stopping = true;
            jobs.clear();
            done.clear();
        }
        cv.notify_all();
        if (worker.joinable()) worker.join();
    }
};

RetroAchievements::RetroAchievements() : impl_(new Impl()) {}
RetroAchievements::~RetroAchievements() { shutdown(); }

void RetroAchievements::init(const std::string& appVersion, CoreHost* core) {
    Impl& d = *impl_;
    d.core = core;
    if (d.client) return;
    d.cacheDir = fsx::path_join(fsx::home_dir(), "ra_cache");
    fsx::ensure_dir(d.cacheDir);
#ifdef __SWITCH__
    const char* platformName = "Nintendo Switch";
#else
    const char* platformName = "desktop";
#endif
    // RetroAchievements requires ClientName/version (OS) optional_key/value;
    // spaces are not allowed inside the client token, and parentheses are
    // reserved for the OS. Registration with RAdmin uses this exact string.
    d.userAgent = "RetroOnline/" + appVersion + " (" + platformName + ") rcheevos/" RCHEEVOS_VERSION_STRING;
    d.client = rc_client_create(&Impl::readMemoryCb, &Impl::serverCallCb);
    if (!d.client) {
        fsx::log_msg("ra: ERROR rc_client_create fallo");
        return;
    }
    rc_client_set_userdata(d.client, &d);
    rc_client_set_get_time_millisecs_function(d.client, &Impl::timeCb);
    rc_client_set_event_handler(d.client, &Impl::eventCb);
    rc_client_enable_logging(d.client, RC_CLIENT_LOG_LEVEL_INFO, &Impl::logCb);
    rc_libretro_init_verbose_message_callback(&raVerbose);
    d.startWorker();
    d.configSeen = false;
    fsx::log_msg("ra: rcheevos %s inicializado (user-agent: %s)", RCHEEVOS_VERSION_STRING, d.userAgent.c_str());
}

void RetroAchievements::shutdown() {
    Impl& d = *impl_;
    if (!d.client && !d.worker.joinable()) return;
    fsx::log_msg("ra: cerrando cliente");
    if (d.client && d.gameLoaded) d.saveProgress();
    d.stopWorker();
    d.destroyMemory();
    if (d.client) {
        rc_client_destroy(d.client);
        d.client = nullptr;
    }
    d.configSeen = false;
    d.loggedIn = false;
    d.loginPending = false;
    d.gameActive = false;
    d.gameLoaded = false;
    d.gameLoadPending = false;
    d.hasPendingGame = false;
    d.notifications.clear();
    d.unlockNotices.clear();
}

void RetroAchievements::setResetCallback(std::function<void()> onReset) {
    impl_->onReset = std::move(onReset);
}

void RetroAchievements::applyConfig(bool enabled, const std::string& username, const std::string& token,
                                    bool hardcore, bool unofficial, const std::string& host) {
    Impl& d = *impl_;
    const bool first = !d.configSeen;
    const bool prevEnabled = d.enabled;
    const bool hostChanged = first || host != d.host;
    const bool credsChanged = first || username != d.username || token != d.token;
    const bool realCredsChanged = !first && (username != d.username || token != d.token);
    const bool hardcoreChanged = first || hardcore != d.hardcore;
    const bool unofficialChanged = first || unofficial != d.unofficial;
    if (!first && enabled == d.enabled && !credsChanged && !hardcoreChanged && !unofficialChanged && !hostChanged)
        return;
    if (realCredsChanged && !d.cacheDir.empty()) {
        // Never reuse the previous account's cached login offline.
        remove(d.cachePath("login.json").c_str());
        d.offline = false;
    }

    d.enabled = enabled;
    d.username = username;
    d.token = token;
    d.host = host;
    d.hardcore = hardcore;
    d.unofficial = unofficial;
    d.configSeen = true;

    if (!d.client) return;
    if (hostChanged) rc_client_set_host(d.client, d.host.empty() ? "" : d.host.c_str());
    if (hardcoreChanged) {
        rc_client_set_hardcore_enabled(d.client, d.hardcore ? 1 : 0);
        fsx::log_msg("ra: hardcore=%d", d.hardcore ? 1 : 0);
    }
    if (unofficialChanged) {
        rc_client_set_unofficial_enabled(d.client, d.unofficial ? 1 : 0);
        fsx::log_msg("ra: logros no oficiales=%d", d.unofficial ? 1 : 0);
    }

    if (!enabled) {
        if (!first && prevEnabled) {
            fsx::log_msg("ra: desactivado");
            d.logoutAndClear();
        } else {
            d.loggedIn = false;
            d.loginPending = false;
            d.clearGameRuntime();
        }
        d.lastError.clear();
        return;
    }

    const bool haveCreds = !d.username.empty() && !d.token.empty();
    if (!haveCreds) {
        if (d.loggedIn || d.loginPending) d.logoutAndClear();
        else {
            d.gameLoaded = false;
            d.gameLoadPending = false;
        }
        d.lastError.clear();
        return;
    }

    if (first || enabled != prevEnabled || credsChanged) {
        fsx::log_msg("ra: configuracion activa (usuario='%s', host='%s')", d.username.c_str(),
                     d.host.empty() ? "retroachievements.org" : d.host.c_str());
        if (!first) d.logoutAndClear();
        // rc_client only accepts begin_load_game before login while a login is
        // already in progress; loginCb starts the game load once login succeeds.
        d.startLogin();
    } else if (unofficialChanged && d.hasPendingGame && d.gameSupported) {
        fsx::log_msg("ra: recargando juego por cambio de logros no oficiales");
        d.reloadGameInternal();
    }
}

void RetroAchievements::gameStarted(int retroConsoleId, const std::vector<uint8_t>& rom) {
    Impl& d = *impl_;
    d.destroyMemory();
    if (d.client) rc_client_unload_game(d.client);
    d.clearGameRuntime();
    d.gameActive = false;
    d.gameSupported = false;
    d.hasPendingGame = false;
    d.mappedConsole = 0;
    d.pendingHash.clear();

    const uint32_t rcConsole = rcConsoleForRetro(retroConsoleId);
    if (rcConsole == 0) {
        fsx::log_msg("ra: sistema sin soporte RetroAchievements (consola=%d)", retroConsoleId);
        return;
    }
    if (rom.empty() || rom.size() < 0x150) {
        d.loadError = i18n::tr("ra.progress.unidentified");
        fsx::log_msg("ra: ROM demasiado pequena para generar hash");
        return;
    }
    char hash[33] = {};
    if (!rc_hash_generate_from_buffer(hash, rcConsole, rom.data(), rom.size())) {
        d.loadError = i18n::tr("ra.progress.unidentified");
        fsx::log_msg("ra: no se pudo generar hash (consola RC=%u, %u bytes)", rcConsole, (unsigned)rom.size());
        return;
    }
    d.hasPendingGame = true;
    d.gameActive = true;
    d.gameSupported = true;
    d.mappedConsole = static_cast<int>(rcConsole);
    d.pendingHash = hash;
    fsx::log_msg("ra: juego preparado consola=%d RC=%u hash=%s (%u bytes)", retroConsoleId, rcConsole, hash,
                 (unsigned)rom.size());
    if (d.client && d.enabled) {
        if (d.loggedIn) d.startGameLoad();
        else if (!d.username.empty() && !d.token.empty()) d.startLogin();
    }
}

void RetroAchievements::gameStopped() {
    Impl& d = *impl_;
    if (d.client && d.gameLoaded) d.saveProgress();
    if (d.client) rc_client_unload_game(d.client);
    d.destroyMemory();
    d.clearGameRuntime();
    d.gameActive = false;
    d.gameSupported = false;
    d.hasPendingGame = false;
    d.mappedConsole = 0;
    d.pendingHash.clear();
}

void RetroAchievements::update() {
    Impl& d = *impl_;
    if (d.client) {
        d.drainCompleted();
        d.handlePendingReset();
        if (d.enabled) {
            rc_client_idle(d.client);
            d.drainCompleted();
            d.handlePendingReset();
        }
        if (d.progressDirty) d.saveProgress();
    }
}

void RetroAchievements::onFrame() {
    Impl& d = *impl_;
    if (!d.client || !d.enabled || !d.loggedIn || !d.gameLoaded) return;
    if (!d.loggedFirstFrame) {
        d.loggedFirstFrame = true;
        fsx::log_msg("ra: primer fotograma procesado para logros");
    }
    d.drainCompleted();
    if (!d.pendingReset) rc_client_do_frame(d.client);
    d.drainCompleted();
    d.handlePendingReset();
    if (d.progressDirty) d.saveProgress();
}

void RetroAchievements::notifyCoreReset() {
    Impl& d = *impl_;
    if (d.client && d.gameLoaded) rc_client_reset(d.client);
}

void RetroAchievements::reconnect() {
    Impl& d = *impl_;
    if (!d.client || !d.enabled) return;
    if (d.username.empty() || d.token.empty()) return;
    fsx::log_msg("ra: reconectando");
    d.logoutAndClear();
    d.lastError.clear();
    d.startLogin();
}

void RetroAchievements::reloadGame() {
    Impl& d = *impl_;
    d.reloadGameInternal();
}

bool RetroAchievements::resetLocalGameProgress() {
    Impl& d = *impl_;
    if (d.pendingHash.empty() || d.cacheDir.empty()) return false;
    const std::string hash = d.pendingHash;
    fsx::log_msg("ra: reinicio local de logros para %s", hash.c_str());

    remove(d.cachePath("unlocks_" + hash + ".txt").c_str());
    remove(d.cachePath("progress_" + hash + ".bin").c_str());
    // Keep the cached startsession valid for rc_client, but empty.
    const std::string blank = "{\"Success\":true,\"Unlocks\":[],\"HardcoreUnlocks\":[],\"ServerNow\":" +
                              std::to_string(static_cast<unsigned long long>(time(nullptr))) + "}";
    d.storeCache("session_" + hash + ".json", blank);

    // Drop queued award requests for this game so a later sync cannot re-upload
    // the old local unlocks. Other games' pending requests are preserved.
    std::vector<std::string> remaining;
    bool changed = false;
    for (const std::string& line : d.loadPending()) {
        if (form_param(line, "m") == hash) {
            changed = true;
            continue;
        }
        remaining.push_back(line);
    }
    if (changed) d.storePending(remaining);

    d.reloadGameInternal();
    return true;
}

bool RetroAchievements::enabled() const { return impl_->enabled; }
bool RetroAchievements::hardcoreActive() const { return impl_->enabled && impl_->hardcore; }
bool RetroAchievements::loggedIn() const { return impl_->loggedIn; }
bool RetroAchievements::loginPending() const { return impl_->loginPending; }
bool RetroAchievements::gameActive() const { return impl_->gameActive; }
bool RetroAchievements::gameLoaded() const { return impl_->gameActive && impl_->gameLoaded; }
bool RetroAchievements::gameLoadPending() const { return impl_->gameLoadPending; }
bool RetroAchievements::hasUnsupportedGame() const { return impl_->gameActive && !impl_->gameSupported; }

std::string RetroAchievements::statusText() const {
    const Impl& d = *impl_;
    if (!d.enabled) return i18n::tr("ra.status.off");
    if (d.username.empty() || d.token.empty()) return i18n::tr("ra.status.unconfigured");
    if (d.loginPending) return i18n::tr("ra.status.connecting");
    if (d.loggedIn) {
        if (d.offline) return i18n::tr("ra.status.offline");
        const rc_client_user_t* user = d.client ? rc_client_get_user_info(d.client) : nullptr;
        const char* name = user && user->display_name && *user->display_name
                               ? user->display_name
                               : (user && user->username ? user->username : d.username.c_str());
        return i18n::trf("ra.status.connected", shorten(name, 22).c_str());
    }
    if (!d.lastError.empty()) return i18n::tr("ra.status.error");
    return i18n::tr("ra.status.disconnected");
}

std::string RetroAchievements::progressText() const {
    const Impl& d = *impl_;
    if (!d.enabled) return i18n::tr("ra.progress.off");
    if (!d.hasPendingGame || !d.gameActive) return i18n::tr("ra.progress.nogame");
    if (!d.loadError.empty()) return d.loadError;
    if (!d.loggedIn && !d.loginPending && !d.lastError.empty()) return i18n::tr("ra.progress.offline");
    if (d.gameLoadPending) return i18n::tr("ra.progress.loading");
    if (!d.gameLoaded || !d.client) return i18n::tr("ra.progress.waiting");
    rc_client_user_game_summary_t summary{};
    rc_client_get_user_game_summary(d.client, &summary);
    const uint32_t total = summary.num_core_achievements + summary.num_unofficial_achievements;
    if (total == 0) return i18n::tr("ra.progress.none");
    return i18n::trf("ra.progress.summary", summary.num_unlocked_achievements, total, summary.points_unlocked);
}

std::string RetroAchievements::gameTitle() const { return impl_->gameTitle; }
std::string RetroAchievements::lastError() const { return impl_->lastError; }

bool RetroAchievements::takeNotification(std::string& out) {
    Impl& d = *impl_;
    if (d.notifications.empty()) return false;
    out = std::move(d.notifications.front());
    d.notifications.pop_front();
    return true;
}

bool RetroAchievements::takeUnlockNotice(RaUnlockNotice& out) {
    Impl& d = *impl_;
    if (d.unlockNotices.empty()) return false;
    out = std::move(d.unlockNotices.front());
    d.unlockNotices.pop_front();
    return true;
}

std::vector<RaAchievementView> RetroAchievements::achievements() const {
    std::vector<RaAchievementView> out;
    const Impl& d = *impl_;
    if (!d.client || !d.gameLoaded) return out;
    rc_client_achievement_list_t* list = rc_client_create_achievement_list(
        d.client, RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE_AND_UNOFFICIAL,
        RC_CLIENT_ACHIEVEMENT_LIST_GROUPING_LOCK_STATE);
    if (!list) return out;
    for (uint32_t b = 0; b < list->num_buckets; ++b) {
        const rc_client_achievement_bucket_t& bucket = list->buckets[b];
        for (uint32_t i = 0; i < bucket.num_achievements; ++i) {
            const rc_client_achievement_t* ach = bucket.achievements[i];
            if (!ach || isServerWarningAchievement(ach->id)) continue;
            RaAchievementView v;
            v.id = ach->id;
            v.title = ach->title ? ach->title : "";
            v.description = ach->description ? ach->description : "";
            v.points = ach->points;
            v.state = ach->state;
            v.unlocked = ach->state == RC_CLIENT_ACHIEVEMENT_STATE_UNLOCKED ||
                         (ach->unlocked & (RC_CLIENT_ACHIEVEMENT_UNLOCKED_SOFTCORE |
                                           RC_CLIENT_ACHIEVEMENT_UNLOCKED_HARDCORE)) != 0;
            v.unsupported = ach->state == RC_CLIENT_ACHIEVEMENT_STATE_DISABLED ||
                            bucket.bucket_type == RC_CLIENT_ACHIEVEMENT_BUCKET_UNSUPPORTED;
            v.unofficial = (ach->category & RC_CLIENT_ACHIEVEMENT_CATEGORY_UNOFFICIAL) != 0;
            v.percent = ach->measured_percent;
            if (ach->measured_progress[0]) {
                v.progress = ach->measured_progress;
            } else if (!v.unlocked && v.percent > 0.0f) {
                char buf[32];
                snprintf(buf, sizeof(buf), "%.0f%%", v.percent);
                v.progress = buf;
            }
            out.push_back(std::move(v));
        }
    }
    rc_client_destroy_achievement_list(list);
    return out;
}

std::string RetroAchievements::rawUserAgentClause() const {
    char buf[128] = {};
    if (impl_->client) rc_client_get_user_agent_clause(impl_->client, buf, sizeof(buf));
    return buf;
}
