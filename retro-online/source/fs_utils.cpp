#include "fs_utils.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <mutex>

#ifdef _WIN32
#include <direct.h>
#endif
#ifdef __SWITCH__
#include <switch.h>
#endif
#include <dirent.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#include <SDL.h>

namespace fsx {

static std::string g_home = "sdmc:/switch/retro-online";
static FILE* g_log = nullptr;
// The FTP and MTP servers log from their own threads.
static std::recursive_mutex g_logMutex;

static void local_time(time_t t, struct tm& out) {
#ifdef _WIN32
    localtime_s(&out, &t);
#else
    localtime_r(&t, &out);
#endif
}

static int make_dir(const std::string& path) {
#ifdef _WIN32
    return _mkdir(path.c_str());
#else
    return mkdir(path.c_str(), 0777);
#endif
}

const std::string& home_dir() { return g_home; }
void set_home_dir(const std::string& dir) { g_home = dir; }

bool is_dir(const std::string& path) {
    struct stat st;
    if (stat(path.c_str(), &st) != 0) return false;
    return S_ISDIR(st.st_mode);
}

bool file_exists(const std::string& path) {
    struct stat st;
    if (stat(path.c_str(), &st) != 0) return false;
    return S_ISREG(st.st_mode);
}

uint64_t file_mtime(const std::string& path) {
    struct stat st;
    if (stat(path.c_str(), &st) != 0) return 0;
    return static_cast<uint64_t>(st.st_mtime);
}

uint64_t file_size(const std::string& path) {
    struct stat st;
    if (stat(path.c_str(), &st) != 0) return 0;
    return static_cast<uint64_t>(st.st_size);
}

bool ensure_dir(const std::string& path) {
    if (path.empty()) return false;
    if (is_dir(path)) return true;
    std::string cur;
    size_t i = 0;
    // Skip a leading slash, keep drive-like prefixes such as "sdmc:".
    if (path[0] == '/') {
        cur = "/";
        i = 1;
    }
    while (i <= path.size()) {
        size_t j = path.find('/', i);
        if (j == std::string::npos) j = path.size();
        std::string part = path.substr(i, j - i);
        if (!part.empty()) {
            if (!cur.empty() && cur.back() != '/') cur += '/';
            cur += part;
            // Device prefixes such as "sdmc:" are not directories we create.
            if (part.back() != ':' && !is_dir(cur)) {
                if (make_dir(cur) != 0 && errno != EEXIST) {
                    return false;
                }
            }
        }
        if (j >= path.size()) break;
        i = j + 1;
    }
    return is_dir(path);
}

bool read_file(const std::string& path, std::vector<uint8_t>& out) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return false; }
    long sz = ftell(f);
    if (sz < 0) { fclose(f); return false; }
    rewind(f);
    out.resize(static_cast<size_t>(sz));
    bool ok = true;
    if (sz > 0) ok = fread(out.data(), 1, static_cast<size_t>(sz), f) == static_cast<size_t>(sz);
    fclose(f);
    if (!ok) out.clear();
    return ok;
}

bool write_file_atomic(const std::string& path, const void* data, size_t size) {
    std::string tmp = path + ".tmp";
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    bool ok = true;
    if (size > 0) ok = fwrite(data, 1, size, f) == size;
    if (fflush(f) != 0) ok = false;
    if (fclose(f) != 0) ok = false;
    if (!ok) {
        remove(tmp.c_str());
        return false;
    }
    // On FAT, rename() may fail if the destination already exists.
    if (rename(tmp.c_str(), path.c_str()) != 0) {
        remove(path.c_str());
        if (rename(tmp.c_str(), path.c_str()) != 0) {
            remove(tmp.c_str());
            return false;
        }
    }
    return true;
}

bool copy_file(const std::string& from, const std::string& to) {
    std::vector<uint8_t> d;
    if (!read_file(from, d)) return false;
    return write_file_atomic(to, d.data(), d.size());
}

std::string path_join(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    if (b.empty()) return a;
    if (b[0] == '/') return b;
    if (a.back() == '/' || a.back() == '\\') return a + b;
    return a + "/" + b;
}

std::string path_basename(const std::string& p) {
    size_t i = p.find_last_of("/\\");
    return i == std::string::npos ? p : p.substr(i + 1);
}

std::string path_dirname(const std::string& p) {
    size_t i = p.find_last_of("/\\");
    if (i == std::string::npos) return "";
    if (i == 0) return "/";
    return p.substr(0, i);
}

std::string path_stem(const std::string& p) {
    std::string b = path_basename(p);
    size_t i = b.find_last_of('.');
    return i == std::string::npos ? b : b.substr(0, i);
}

std::string path_ext(const std::string& p) {
    std::string b = path_basename(p);
    size_t i = b.find_last_of('.');
    return i == std::string::npos ? std::string() : b.substr(i + 1);
}

std::string to_lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
}

std::vector<std::string> list_dir(const std::string& dir) {
    std::vector<std::string> out;
    DIR* d = opendir(dir.c_str());
    if (!d) return out;
    struct dirent* e;
    while ((e = readdir(d)) != nullptr) {
        std::string name = e->d_name;
        if (name == "." || name == "..") continue;
        if (!name.empty() && name[0] == '.') continue;
        std::string full = path_join(dir, name);
        if (is_dir(full)) continue;
        out.push_back(full);
    }
    closedir(d);
    std::sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) {
        return to_lower(path_basename(a)) < to_lower(path_basename(b));
    });
    return out;
}

void log_msg(const char* fmt, ...) {
    std::lock_guard<std::recursive_mutex> lock(g_logMutex);
    char buf[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    printf("%s\n", buf);
    fflush(stdout);

    if (!g_log) {
        ensure_dir(g_home);
        g_log = fopen(path_join(g_home, "retro-online.log").c_str(), "a");
    }
    if (g_log) {
        time_t t = time(nullptr);
        struct tm tmv;
        local_time(t, tmv);
        fprintf(g_log, "[%02d:%02d:%02d] %s\n", tmv.tm_hour, tmv.tm_min, tmv.tm_sec, buf);
        // Close after every line: (1) the other servers (FTP/MTP) can read the
        // log while the app is running -- an open handle makes stat() fail on
        // this filesystem -- and (2) an fsync per line stalled the emulator
        // thread (and therefore the link) for tens of milliseconds.
        fclose(g_log);
        g_log = nullptr;
    }
}

void log_close() {
    std::lock_guard<std::recursive_mutex> lock(g_logMutex);
    if (g_log) {
        fclose(g_log);
        g_log = nullptr;
    }
}

std::string log_path() { return path_join(g_home, "retro-online.log"); }

uint64_t log_size() {
    std::lock_guard<std::recursive_mutex> lock(g_logMutex);
    if (g_log) fflush(g_log);
    return file_size(log_path());
}

void log_clear() {
    std::lock_guard<std::recursive_mutex> lock(g_logMutex);
    log_close();
    ensure_dir(g_home);
    FILE* f = fopen(log_path().c_str(), "wb");
    if (f) fclose(f);
    log_msg("---- registro borrado por el usuario ----");
}

void log_rotate_if_large(uint64_t max_bytes) {
    std::lock_guard<std::recursive_mutex> lock(g_logMutex);
    log_close();
    uint64_t sz = file_size(log_path());
    if (sz > max_bytes) {
        std::string oldp = log_path() + ".old";
        remove(oldp.c_str());
        rename(log_path().c_str(), oldp.c_str());
    }
}

void log_memory(const char* tag) {
#ifdef __SWITCH__
    u64 total = 0, used = 0;
    Result r1 = svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
    Result r2 = svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0);
    if (R_SUCCEEDED(r1) && R_SUCCEEDED(r2)) {
        // Note: libnx's initheap claims almost all available memory for the
        // process heap at startup, so these numbers mostly describe the
        // process reservation, not how much of the heap is still free.
        log_msg("mem[%s]: usado=%llu MB / total=%llu MB (reserva del proceso; el heap se reclama al arrancar)",
                tag, (unsigned long long)(used / (1024 * 1024)), (unsigned long long)(total / (1024 * 1024)));
    } else {
        log_msg("mem[%s]: svcGetInfo fallo (0x%x, 0x%x)", tag, r1, r2);
    }
#else
    (void)tag;
#endif
}

uint64_t unix_now() { return static_cast<uint64_t>(time(nullptr)); }

uint64_t now_us() {
    struct timeval tv;
    gettimeofday(&tv, nullptr);
    return static_cast<uint64_t>(tv.tv_sec) * 1000000ULL + static_cast<uint64_t>(tv.tv_usec);
}

uint64_t monotonic_ms() { return SDL_GetTicks64(); }

std::string format_date(uint64_t unix_secs) {
    if (unix_secs == 0) return "-";
    time_t t = static_cast<time_t>(unix_secs);
    struct tm tmv;
    local_time(t, tmv);
    char buf[64];
    snprintf(buf, sizeof(buf), "%02d/%02d/%04d %02d:%02d", tmv.tm_mday, tmv.tm_mon + 1,
             tmv.tm_year + 1900, tmv.tm_hour, tmv.tm_min);
    return buf;
}

std::string format_ago(uint64_t unix_secs) {
    if (unix_secs == 0) return "nunca";
    uint64_t now = unix_now();
    if (unix_secs >= now) return "hace un momento";
    uint64_t d = now - unix_secs;
    char buf[64];
    if (d < 60) return "hace un momento";
    if (d < 3600) { snprintf(buf, sizeof(buf), "hace %llu min", (unsigned long long)(d / 60)); return buf; }
    if (d < 86400) { snprintf(buf, sizeof(buf), "hace %llu h", (unsigned long long)(d / 3600)); return buf; }
    if (d < 86400ULL * 30) { snprintf(buf, sizeof(buf), "hace %llu dias", (unsigned long long)(d / 86400)); return buf; }
    return format_date(unix_secs);
}

std::string human_size(uint64_t bytes) {
    char buf[32];
    if (bytes < 1024) snprintf(buf, sizeof(buf), "%llu B", (unsigned long long)bytes);
    else if (bytes < 1024ULL * 1024) snprintf(buf, sizeof(buf), "%llu KB", (unsigned long long)(bytes / 1024));
    else snprintf(buf, sizeof(buf), "%.1f MB", (double)bytes / (1024.0 * 1024.0));
    return buf;
}

uint64_t fnv1a(const void* data, size_t size, uint64_t seed) {
    const uint8_t* p = static_cast<const uint8_t*>(data);
    uint64_t h = seed;
    for (size_t i = 0; i < size; ++i) {
        h ^= p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

}  // namespace fsx
