// SPDX-License-Identifier: MIT
// MTP server thread: all usb:ds calls (init, loop, exit) happen on this
// thread; the app only reads atomics for the UI and sets the stop flag.
// The protocol core (mtp_core.c / mtp_objects.c) and the logging adapter come
// from ounce-mtp by asuasu (https://github.com/asuasu/ounce-mtp, MIT).
#include "mtp_server.h"

#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>

#include "fs_utils.h"
#include "mtp_core.h"
#include "mtp_log.h"
#include "mtp_usb.h"

namespace {
std::atomic<bool> g_stopFlag{false};

bool waitHook() { return g_stopFlag.load(); }
}  // namespace

extern "C" uint64_t mtpNowNs(void) {
    using namespace std::chrono;
    return static_cast<uint64_t>(duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count());
}

extern "C" void mtpLogf(const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    size_t n = strlen(buf);
    while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r' || buf[n - 1] == ' ')) buf[--n] = 0;
    if (n == 0) return;
    if (buf[0] == '\r') return;  // transfer progress lines ("\r  send 1.2/4.0 MiB ...") are skipped
    fsx::log_msg("mtp: %s", buf);
}

extern "C" void mtpLogDiag(const char* what, const char* path, const char* path2) {
    fsx::log_msg("mtp: %s fallo (%s%s%s) errno=%d", what ? what : "?", path ? path : "?", path2 ? " -> " : "",
                 path2 ? path2 : "", errno);
}

struct MtpServer::Impl {
    std::atomic<bool> stop{false};
    std::atomic<bool> running{false};
    std::atomic<int> state{Off};
    std::atomic<int> speed{0};
    std::thread thread;
    std::mutex mtx;
    std::condition_variable cv;
    bool initDone = false;
    bool initOk = false;
    uint32_t initRc = 0;
    std::string root;
    std::string version;
    std::string error;
};

void MtpServer::worker(Impl* imp) {
    g_stopFlag.store(false);
    usbMtpSetWaitHook(waitHook);
    bool memOk = mtpInit(imp->root.c_str(), imp->version.c_str());
    uint32_t rc = 0;
    if (!memOk) {
        rc = 1;
        imp->error = "sin memoria para los buffers MTP";
    } else {
        rc = static_cast<uint32_t>(usbMtpInit());
        if (rc != 0) {
            char b[64];
            snprintf(b, sizeof(b), "USB no disponible (0x%08X)", rc);
            imp->error = b;
            mtpExit();
        }
    }
    {
        std::lock_guard<std::mutex> lk(imp->mtx);
        imp->initDone = true;
        imp->initOk = (rc == 0);
        imp->initRc = rc;
        if (rc == 0) imp->state.store(Waiting);
    }
    imp->cv.notify_all();
    if (rc != 0) return;

    imp->running.store(true);
    fsx::log_msg("mtp: servidor iniciado (raiz=%s)", imp->root.c_str());
    uint8_t* cmd = mtpCommandBuffer();
    bool posted = false;
    uint32_t urb = 0;
    int lastState = -2;
    bool wasConfigured = false;
    while (!imp->stop.load()) {
        int st = usbMtpState();
        if (st != lastState) {
            if (st == 0 && lastState >= 0) {
                // Cable pulled out: usb:ds needs the device registered again
                // (host resets go through other states and need nothing).
                fsx::log_msg("mtp: cable desconectado; reiniciando USB");
                posted = false;
                mtpReset();
                usbMtpExit();
                uint32_t r = static_cast<uint32_t>(usbMtpInit());
                if (r != 0) {
                    fsx::log_msg("mtp: ERROR al reiniciar USB (0x%08X)", r);
                    imp->error = "USB no disponible tras reconectar";
                    imp->state.store(Failed);
                    break;
                }
                lastState = usbMtpState();
                wasConfigured = false;
                imp->state.store(Waiting);
                continue;
            }
            if (lastState != -2) fsx::log_msg("mtp: estado USB %d -> %d", lastState, st);
            lastState = st;
        }
        const bool configured = usbMtpConfigured();
        if (configured != wasConfigured) {
            wasConfigured = configured;
            if (configured) {
                imp->speed.store(usbMtpSpeed());
                imp->state.store(Connected);
                fsx::log_msg("mtp: PC conectado (%s)", usbMtpSpeedName());
            } else {
                imp->state.store(Waiting);
                fsx::log_msg("mtp: PC desconectado");
                if (posted) usbMtpReadCancel();
                posted = false;
                mtpReset();
            }
        }
        if (!configured) {
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
            continue;
        }
        if (!posted) {
            // One packet: a command container always fits in one.
            if (usbMtpReadPost(cmd, usbMtpPacketSize(), &urb) != 0) {
                std::this_thread::sleep_for(std::chrono::milliseconds(30));
                continue;
            }
            posted = true;
        }
        uint32_t rrc = 0, got = 0;
        if (!usbMtpReadPoll(urb, 50000000ull, &rrc, &got)) continue;
        posted = false;
        if (rrc != 0) continue;
        if (!mtpHandle(cmd, got)) {
            fsx::log_msg("mtp: transferencia fallida; esperando al cliente");
            mtpReset();
        }
    }
    if (posted) usbMtpReadCancel();
    usbMtpExit();
    mtpExit();
    g_stopFlag.store(false);
    imp->state.store(imp->state.load() == Failed ? Failed : Off);
    imp->running.store(false);
    fsx::log_msg("mtp: servidor detenido");
}

MtpServer::MtpServer() = default;
MtpServer::~MtpServer() { stop(); }

bool MtpServer::start(const std::string& rootDir, const std::string& version, std::string* error) {
    stop();
    Impl* imp = new Impl();
    imp->root = rootDir;
    imp->version = version;
    imp->state.store(Starting);
    impl_ = imp;
    imp->thread = std::thread([imp]() { worker(imp); });
    std::unique_lock<std::mutex> lk(imp->mtx);
    const bool done = imp->cv.wait_for(lk, std::chrono::seconds(3), [imp]() { return imp->initDone; });
    const bool ok = done && imp->initOk;
    std::string err = imp->error;
    lk.unlock();
    if (!ok) {
        if (!done) err = "tiempo de espera agotado al iniciar USB";
        imp->stop.store(true);
        g_stopFlag.store(true);
        if (imp->thread.joinable()) imp->thread.join();
        delete impl_;
        impl_ = nullptr;
        if (error) *error = err.empty() ? "error desconocido" : err;
        return false;
    }
    return true;
}

void MtpServer::stop() {
    if (!impl_) return;
    impl_->stop.store(true);
    g_stopFlag.store(true);
    if (impl_->thread.joinable()) impl_->thread.join();
    delete impl_;
    impl_ = nullptr;
}

bool MtpServer::running() const { return impl_ && impl_->running.load(); }
int MtpServer::state() const { return impl_ ? impl_->state.load() : Off; }
int MtpServer::speed() const { return impl_ ? impl_->speed.load() : 0; }
std::string MtpServer::lastError() const { return impl_ ? impl_->error : std::string(); }

const char* MtpServer::speedName(int speed) {
    switch (speed) {
        case 3: return "USB 3";
        case 2: return "USB 2";
        case 1: return "USB 1.1";
        default: return "";
    }
}
