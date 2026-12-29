// SPDX-License-Identifier: MIT
// Desktop-only loopback transport for the MTP responder (see header).
#include "mtp_usb_loopback.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <vector>

#include "fs_utils.h"
#include "mtp_usb.h"

namespace {

struct PendingRead {
    bool active = false;
    uint32_t urb = 0;
    uint8_t* buf = nullptr;
    uint32_t cap = 0;
    bool done = false;
    bool failed = false;
    uint32_t got = 0;
};

std::mutex g_mtx;
std::condition_variable g_cv;
std::deque<std::vector<uint8_t>> g_outQ;  // host -> device transfers waiting for a posted read
std::deque<std::vector<uint8_t>> g_inQ;   // device -> host transfers
std::map<uint32_t, std::vector<uint8_t>> g_writes;  // posted bulk IN writes not yet waited
PendingRead g_read;
uint32_t g_nextUrb = 1;
std::atomic<bool> g_up{false};
std::atomic<bool> g_configured{false};
std::atomic<int> g_speed{3};
bool (*g_waitHook)(void) = nullptr;
uint8_t g_zlpBuf[4096];

// Hand an OUT transfer to the posted read, if any (called with g_mtx held).
void deliverLocked(const std::vector<uint8_t>& t) {
    if (g_read.active && !g_read.done) {
        const uint32_t n = static_cast<uint32_t>(t.size());
        if (n > g_read.cap) {
            g_read.failed = true;
            g_read.got = 0;
        } else {
            if (n) memcpy(g_read.buf, t.data(), n);
            g_read.failed = false;
            g_read.got = n;
        }
        g_read.done = true;
        g_cv.notify_all();
    } else {
        g_outQ.push_back(t);
    }
}

void pumpLocked() {
    if (g_read.active && !g_read.done && !g_outQ.empty()) {
        std::vector<uint8_t> t = std::move(g_outQ.front());
        g_outQ.pop_front();
        deliverLocked(t);
    }
}

}  // namespace

extern "C" {

Result usbMtpInit(void) {
    {
        std::lock_guard<std::mutex> lk(g_mtx);
        g_outQ.clear();
        g_inQ.clear();
        g_writes.clear();
        g_read = PendingRead{};
    }
    g_up.store(true);
    const char* fake = getenv("RETRO_MTP_FAKE_USB");
    if (fake && *fake && atoi(fake) != 0) {
        g_configured.store(true);
        const char* sp = getenv("RETRO_MTP_FAKE_SPEED");
        g_speed.store((sp && strcmp(sp, "high") == 0) ? 2 : 3);
    }
    return 0;
}

void usbMtpExit(void) {
    g_up.store(false);
    g_configured.store(false);
    std::lock_guard<std::mutex> lk(g_mtx);
    g_outQ.clear();
    g_inQ.clear();
    g_writes.clear();
    g_read = PendingRead{};
    g_cv.notify_all();
}

bool usbMtpConfigured(void) { return g_up.load() && g_configured.load(); }

int usbMtpState(void) {
    if (!g_up.load()) return -1;
    // UsbState values of usb:ds: 0 detached, 5 configured.
    return g_configured.load() ? 5 : 0;
}

int usbMtpSpeed(void) { return g_speed.load(); }

uint32_t usbMtpPacketSize(void) {
    switch (g_speed.load()) {
        case 3: return 0x400;
        case 1: return 0x40;
        default: return 0x200;
    }
}

const char* usbMtpSpeedName(void) {
    switch (g_speed.load()) {
        case 3: return "SuperSpeed (USB 3)";
        case 1: return "Full Speed (USB 1.1)";
        default: return "High Speed (USB 2)";
    }
}

void usbMtpSetWaitHook(bool (*hook)(void)) { g_waitHook = hook; }

Result usbMtpReadPost(void* buf, uint32_t size, uint32_t* urb) {
    if (!g_up.load()) return 1;
    std::lock_guard<std::mutex> lk(g_mtx);
    g_read = PendingRead{};
    g_read.active = true;
    g_read.urb = g_nextUrb++;
    g_read.buf = static_cast<uint8_t*>(buf);
    g_read.cap = size;
    if (urb) *urb = g_read.urb;
    pumpLocked();
    return 0;
}

bool usbMtpReadPoll(uint32_t urb, uint64_t timeout_ns, Result* rc, uint32_t* got) {
    std::unique_lock<std::mutex> lk(g_mtx);
    if (!g_read.active || g_read.urb != urb) {
        *rc = 1;
        if (got) *got = 0;
        return true;
    }
    if (!g_read.done) {
        // Clamp huge timeouts (the device uses UINT64_MAX for "wait forever").
        const uint64_t waitNs = timeout_ns > 200000000ull ? 200000000ull : timeout_ns;
        g_cv.wait_for(lk, std::chrono::nanoseconds(waitNs), [urb]() { return g_read.urb == urb && g_read.done; });
    }
    if (!g_read.done) return false;
    *rc = g_read.failed ? 1u : 0u;
    if (got) *got = g_read.got;
    g_read = PendingRead{};
    return true;
}

Result usbMtpReadWait(uint32_t urb, uint32_t* got) {
    for (;;) {
        Result rc = 0;
        uint32_t g = 0;
        if (usbMtpReadPoll(urb, 100000000ull, &rc, &g)) {
            if (got) *got = g;
            return rc;
        }
        if (g_waitHook && g_waitHook()) {
            usbMtpReadCancel();
        }
    }
}

Result usbMtpRead(void* buf, uint32_t size, uint32_t* got) {
    uint32_t urb = 0;
    Result rc = usbMtpReadPost(buf, size, &urb);
    if (rc == 0) rc = usbMtpReadWait(urb, got);
    return rc;
}

void usbMtpReadCancel(void) {
    std::lock_guard<std::mutex> lk(g_mtx);
    if (g_read.active && !g_read.done) {
        g_read.failed = true;
        g_read.got = 0;
        g_read.done = true;
        g_cv.notify_all();
    }
}

void usbMtpReadZlp(uint64_t timeoutNs) {
    uint32_t urb = 0;
    if (usbMtpReadPost(g_zlpBuf, usbMtpPacketSize(), &urb) != 0) return;
    const uint64_t waitNs = timeoutNs > 200000000ull ? 200000000ull : timeoutNs;
    for (;;) {
        Result rc = 0;
        uint32_t g = 0;
        if (usbMtpReadPoll(urb, waitNs, &rc, &g)) {
            if (rc != 0) fsx::log_msg("mtp host: no zero-length packet from host");
            else if (g != 0) fsx::log_msg("mtp host: expected a zero-length packet, got %u bytes", g);
            return;
        }
        if (g_waitHook && g_waitHook()) {
            usbMtpReadCancel();
            return;
        }
        // Gave up waiting for the ZLP; cancel and consume the posted read.
        fsx::log_msg("mtp host: no zero-length packet from host (timeout)");
        usbMtpReadCancel();
        (void)usbMtpReadPoll(urb, 1000000ull, &rc, &g);
        return;
    }
}

Result usbMtpWrite(void* buf, uint32_t size) {
    if (!g_up.load()) return 1;
    std::lock_guard<std::mutex> lk(g_mtx);
    std::vector<uint8_t> t(static_cast<size_t>(size));
    if (size) memcpy(t.data(), buf, size);
    g_inQ.push_back(std::move(t));
    g_cv.notify_all();
    return 0;
}

Result usbMtpWritePost(void* buf, uint32_t size, uint32_t* urb) {
    if (!g_up.load()) return 1;
    std::lock_guard<std::mutex> lk(g_mtx);
    const uint32_t id = g_nextUrb++;
    std::vector<uint8_t> t(static_cast<size_t>(size));
    if (size) memcpy(t.data(), buf, size);
    g_writes[id] = std::move(t);
    if (urb) *urb = id;
    return 0;
}

Result usbMtpWriteWait(uint32_t urb, uint32_t* got) {
    std::vector<uint8_t> t;
    {
        std::lock_guard<std::mutex> lk(g_mtx);
        auto it = g_writes.find(urb);
        if (it == g_writes.end()) return 1;
        t = std::move(it->second);
        g_writes.erase(it);
    }
    if (got) *got = static_cast<uint32_t>(t.size());
    std::lock_guard<std::mutex> lk(g_mtx);
    g_inQ.push_back(std::move(t));
    g_cv.notify_all();
    return 0;
}

Result usbMtpWriteZlp(void) {
    if (!g_up.load()) return 1;
    std::lock_guard<std::mutex> lk(g_mtx);
    g_inQ.emplace_back();
    g_cv.notify_all();
    return 0;
}

Result usbMtpWriteLast(void* buf, uint32_t size, bool needZlp) {
    if (!g_up.load()) return 1;
    {
        std::lock_guard<std::mutex> lk(g_mtx);
        std::vector<uint8_t> t(static_cast<size_t>(size));
        if (size) memcpy(t.data(), buf, size);
        g_inQ.push_back(std::move(t));
        if (needZlp) g_inQ.emplace_back();
        g_cv.notify_all();
    }
    return 0;
}

}  // extern "C"

namespace mtplb {

void hostConnect(bool on, int speed) {
    g_speed.store(speed);
    g_configured.store(on);
    g_cv.notify_all();
}

void hostSendOut(const void* data, uint32_t len) {
    std::lock_guard<std::mutex> lk(g_mtx);
    std::vector<uint8_t> t(static_cast<size_t>(len));
    if (len) memcpy(t.data(), data, len);
    deliverLocked(t);
}

bool hostRecvIn(std::vector<uint8_t>& out, int timeoutMs) {
    std::unique_lock<std::mutex> lk(g_mtx);
    if (!g_cv.wait_for(lk, std::chrono::milliseconds(timeoutMs), []() { return !g_inQ.empty(); })) return false;
    out = std::move(g_inQ.front());
    g_inQ.pop_front();
    return true;
}

void hostReset() {
    std::lock_guard<std::mutex> lk(g_mtx);
    g_outQ.clear();
    g_inQ.clear();
    g_writes.clear();
    g_read = PendingRead{};
}

}  // namespace mtplb
