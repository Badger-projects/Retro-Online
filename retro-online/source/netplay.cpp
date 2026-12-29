// Online 2-player netplay: TCP transport, handshake and lockstep input
// pipeline. See netplay.h for the overview.
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

#include "netplay.h"

#include <algorithm>
#include <cmath>
#include <csignal>
#include <cstring>

#include "fs_utils.h"

namespace {

#ifdef _WIN32
using np_sock = SOCKET;
const np_sock kInvalidSock = INVALID_SOCKET;
int np_close(np_sock s) { return closesocket(s); }
int np_last_error() { return WSAGetLastError(); }
bool np_would_block(int e) { return e == WSAEWOULDBLOCK; }
bool np_in_progress(int e) { return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS || e == WSAEALREADY; }
bool np_interrupted(int e) { return e == WSAEINTR; }
#else
using np_sock = int;
const np_sock kInvalidSock = -1;
int np_close(np_sock s) { return ::close(s); }
int np_last_error() { return errno; }
bool np_would_block(int e) { return e == EWOULDBLOCK || e == EAGAIN; }
bool np_in_progress(int e) { return e == EINPROGRESS; }
bool np_interrupted(int e) { return e == EINTR; }
#endif

void net_init() {
    static bool done = false;
    if (done) return;
    done = true;
#ifdef _WIN32
    WSADATA w;
    WSAStartup(MAKEWORD(2, 2), &w);
#else
#ifdef SIGPIPE
    std::signal(SIGPIPE, SIG_IGN);
#endif
#endif
}

bool set_nonblocking(np_sock s) {
#ifdef _WIN32
    u_long one = 1;
    return ioctlsocket(s, FIONBIO, &one) == 0;
#else
    int fl = fcntl(s, F_GETFL, 0);
    if (fl < 0) return false;
    return fcntl(s, F_SETFL, fl | O_NONBLOCK) == 0;
#endif
}

void set_nodelay(np_sock s) {
    int one = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&one), sizeof(one));
}

void set_reuseaddr(np_sock s) {
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&one), sizeof(one));
}

uint64_t fnv1a(const uint8_t* d, size_t n) {
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < n; ++i) {
        h ^= d[i];
        h *= 1099511628211ull;
    }
    return h;
}

// Little-endian serialization helpers (the protocol is shared by x86-64 and
// AArch64 consoles; all supported targets are little-endian).
void put8(std::vector<uint8_t>& b, uint8_t v) { b.push_back(v); }
void put16(std::vector<uint8_t>& b, uint16_t v) {
    b.push_back(static_cast<uint8_t>(v & 0xFF));
    b.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
}
void put32(std::vector<uint8_t>& b, uint32_t v) {
    for (int i = 0; i < 4; ++i) b.push_back(static_cast<uint8_t>((v >> (8 * i)) & 0xFF));
}
void put64(std::vector<uint8_t>& b, uint64_t v) {
    for (int i = 0; i < 8; ++i) b.push_back(static_cast<uint8_t>((v >> (8 * i)) & 0xFF));
}
uint16_t rd16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint32_t rd32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}
uint64_t rd64(const uint8_t* p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v |= static_cast<uint64_t>(p[i]) << (8 * i);
    return v;
}

constexpr uint8_t kVersion = 1;
constexpr uint8_t MSG_HELLO = 1;
constexpr uint8_t MSG_REJECT = 2;
constexpr uint8_t MSG_PING = 3;
constexpr uint8_t MSG_PONG = 4;
constexpr uint8_t MSG_START = 5;
constexpr uint8_t MSG_SRAM = 6;
constexpr uint8_t MSG_READY = 7;
constexpr uint8_t MSG_INPUT = 8;
constexpr uint8_t MSG_PAUSE = 9;
constexpr uint8_t MSG_RESUME = 10;
constexpr uint8_t MSG_BYE = 11;
constexpr uint8_t MSG_DELAY = 12;
constexpr uint8_t MSG_DELAYREQ = 13;

constexpr int kMaxFrame = 15;      // max input delay (frames)
constexpr size_t kMaxMsg = 2u * 1024u * 1024u;
constexpr uint64_t kHandshakeTimeoutMs = 15000;
constexpr uint64_t kRunningTimeoutMs = 10000;

}  // namespace

Netplay::Netplay() {}
Netplay::~Netplay() { stop(); }

void Netplay::closeSockets() {
    if (client_ != -1) {
        np_close(static_cast<np_sock>(client_));
        client_ = -1;
    }
    if (listener_ != -1) {
        np_close(static_cast<np_sock>(listener_));
        listener_ = -1;
    }
    connecting_ = false;
}

void Netplay::resetSession() {
    closeSockets();
    state_ = State::Idle;
    endReason_ = EndReason::None;
    inBuf_.clear();
    outBuf_.clear();
    outOff_ = 0;
    helloPeer_ = false;
    peerConsole_ = peerCore_ = -1;
    peerRomHash_ = peerRomSize_ = 0;
    peerSramSize_ = 0;
    peerSramHash_ = 0;
    delay_ = 1;
    hostSramSize_ = 0;
    hostSramHash_ = 0;
    sramFollows_ = false;
    sramOverride_.clear();
    sramOverridePending_ = false;
    inputsBegun_ = false;
    localQ_.clear();
    remoteQ_.clear();
    nextLocalKey_ = 0;
    nextRemoteKey_ = 0;
    lastLocalMask_ = 0;
    stallWindowStartMs_ = 0;
    stallAccumMs_ = 0;
    lastDelayBumpMs_ = 0;
    lastPingMs_ = 0;
    lastRttLogMs_ = 0;
    localPaused_ = false;
    remotePaused_ = false;
    pauseSent_ = false;
    connecting_ = false;
}

bool Netplay::start(Role role, const std::string& ip, int port, int consoleId, int coreKind, uint64_t romHash,
                    uint64_t romSize, double fps, const uint8_t* sram, size_t sramSize, std::string& error) {
    stop();
    resetSession();
    net_init();
    role_ = role;
    consoleId_ = consoleId;
    coreKind_ = coreKind;
    romHash_ = romHash;
    romSize_ = romSize;
    frameMs_ = (fps > 1.0 && fps < 1000.0) ? 1000.0 / fps : 16.667;
    localSram_.clear();
    if (sram && sramSize) localSram_.assign(sram, sram + sramSize);
    localSramHash_ = fnv1a(localSram_.data(), localSram_.size());
    host_ = ip;
    port_ = port;
    nowMs_ = stateSinceMs_ = lastRecvMs_ = fsx::monotonic_ms();
    nextRetryMs_ = nowMs_;
    if (role == Role::Host) return startHost(error);
    return startGuest(ip, error);
}

bool Netplay::startHost(std::string& error) {
    np_sock s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == kInvalidSock) {
        error = "no se pudo crear el socket TCP";
        return false;
    }
    set_reuseaddr(s);
    sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(static_cast<uint16_t>(port_));
    if (bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 ||
        listen(s, 1) != 0) {
        error = "no se pudo abrir el puerto " + std::to_string(port_);
        np_close(s);
        return false;
    }
    set_nonblocking(s);
    listener_ = static_cast<intptr_t>(s);
    state_ = State::Listening;
    stateSinceMs_ = lastRecvMs_ = nowMs_;
    fsx::log_msg("netplay: servidor escuchando en el puerto %d", port_);
    return true;
}

bool Netplay::startGuest(const std::string& ip, std::string& error) {
    sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(port_));
    if (inet_pton(AF_INET, ip.c_str(), peerIp_) != 1) {
        error = "IP del servidor no valida: " + ip;
        return false;
    }
    state_ = State::Connecting;
    stateSinceMs_ = lastRecvMs_ = nowMs_;
    nextRetryMs_ = nowMs_;
    fsx::log_msg("netplay: cliente conectando a %s:%d", ip.c_str(), port_);
    attemptConnect();
    return true;
}

void Netplay::attemptConnect() {
    if (client_ != -1) return;
    np_sock s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == kInvalidSock) {
        nextRetryMs_ = nowMs_ + 1000;
        return;
    }
    set_nonblocking(s);
    sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(port_));
    memcpy(&addr.sin_addr, peerIp_, 4);
    int r = connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
    if (r == 0) {
        client_ = static_cast<intptr_t>(s);
        connecting_ = false;
        set_nodelay(s);
        onConnected();
        return;
    }
    int e = np_last_error();
    if (np_in_progress(e)) {
        client_ = static_cast<intptr_t>(s);
        connecting_ = true;
        return;
    }
    np_close(s);
    nextRetryMs_ = nowMs_ + 1000;
}

void Netplay::onConnected() {
    inBuf_.clear();
    outBuf_.clear();
    outOff_ = 0;
    helloPeer_ = false;
    state_ = State::Handshake;
    stateSinceMs_ = lastRecvMs_ = nowMs_;
    fsx::log_msg("netplay: TCP conectado, enviando HELLO");
    sendHello();
    flushSend();
}

void Netplay::sendHello() {
    std::vector<uint8_t> p;
    put16(p, static_cast<uint16_t>(consoleId_));
    put16(p, static_cast<uint16_t>(coreKind_));
    put64(p, romSize_);
    put64(p, romHash_);
    put32(p, static_cast<uint32_t>(localSram_.size()));
    put64(p, localSramHash_);
    queueMsg(MSG_HELLO, p.data(), p.size());
}

void Netplay::queueMsg(uint8_t type, const uint8_t* payload, size_t len) {
    if (state_ == State::Finished) return;
    if (len > kMaxMsg) {
        finish(EndReason::NetworkError);
        return;
    }
    const size_t base = outBuf_.size();
    outBuf_.resize(base + 12 + len);
    uint8_t* h = outBuf_.data() + base;
    h[0] = 'R';
    h[1] = 'N';
    h[2] = 'E';
    h[3] = 'T';
    h[4] = kVersion;
    h[5] = type;
    h[6] = 0;
    h[7] = 0;
    h[8] = static_cast<uint8_t>(len & 0xFF);
    h[9] = static_cast<uint8_t>((len >> 8) & 0xFF);
    h[10] = static_cast<uint8_t>((len >> 16) & 0xFF);
    h[11] = static_cast<uint8_t>((len >> 24) & 0xFF);
    if (len && payload) memcpy(h + 12, payload, len);
    flushSend();
}

void Netplay::flushSend() {
    if (client_ == -1 || outOff_ >= outBuf_.size()) {
        if (outOff_ >= outBuf_.size()) {
            outBuf_.clear();
            outOff_ = 0;
        }
        return;
    }
    np_sock s = static_cast<np_sock>(client_);
#ifdef MSG_NOSIGNAL
    const int flags = MSG_NOSIGNAL;
#else
    const int flags = 0;
#endif
    while (outOff_ < outBuf_.size()) {
        size_t remain = outBuf_.size() - outOff_;
        int chunk = static_cast<int>(std::min<size_t>(remain, 65536));
        int n = ::send(s, reinterpret_cast<const char*>(outBuf_.data() + outOff_), chunk, flags);
        if (n > 0) {
            outOff_ += static_cast<size_t>(n);
            continue;
        }
        int e = np_last_error();
        if (n < 0 && np_would_block(e)) break;
        if (n < 0 && np_interrupted(e)) continue;
        outBuf_.clear();
        outOff_ = 0;
        finish(EndReason::NetworkError);
        return;
    }
    if (outOff_ >= outBuf_.size()) {
        outBuf_.clear();
        outOff_ = 0;
    } else if (outOff_ > 65536) {
        outBuf_.erase(outBuf_.begin(), outBuf_.begin() + static_cast<long>(outOff_));
        outOff_ = 0;
    }
    if (outBuf_.size() > kMaxMsg) finish(EndReason::NetworkError);
}

void Netplay::pollAccept() {
    sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
#ifdef _WIN32
    int alen = sizeof(addr);
#else
    socklen_t alen = sizeof(addr);
#endif
    np_sock c = accept(static_cast<np_sock>(listener_), reinterpret_cast<sockaddr*>(&addr), &alen);
    if (c == kInvalidSock) return;
    set_nonblocking(c);
    set_nodelay(c);
    // One peer per session: stop listening once accepted.
    if (listener_ != -1) {
        np_close(static_cast<np_sock>(listener_));
        listener_ = -1;
    }
    client_ = static_cast<intptr_t>(c);
    char ipstr[64] = {0};
    inet_ntop(AF_INET, &addr.sin_addr, ipstr, sizeof(ipstr));
    fsx::log_msg("netplay: cliente conectado desde %s:%u", ipstr, static_cast<unsigned>(ntohs(addr.sin_port)));
    onConnected();
}

void Netplay::pollConnect() {
    if (client_ != -1 && connecting_) {
        np_sock s = static_cast<np_sock>(client_);
        fd_set wf;
        FD_ZERO(&wf);
        FD_SET(s, &wf);
        timeval tv;
        tv.tv_sec = 0;
        tv.tv_usec = 0;
#ifdef _WIN32
        int sel = select(0, nullptr, &wf, nullptr, &tv);
#else
        int sel = select(s + 1, nullptr, &wf, nullptr, &tv);
#endif
        if (sel > 0 && FD_ISSET(s, &wf)) {
            int soerr = 0;
            socklen_t slen = sizeof(soerr);
            getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&soerr), &slen);
            if (soerr == 0) {
                connecting_ = false;
                onConnected();
                return;
            }
            np_close(s);
            client_ = -1;
            connecting_ = false;
            nextRetryMs_ = nowMs_ + 1000;
        }
    }
    if (client_ == -1 && nowMs_ >= nextRetryMs_) attemptConnect();
}

void Netplay::poll(uint64_t nowMs) {
    nowMs_ = nowMs;
    if (state_ == State::Idle || state_ == State::Finished) return;
    if (state_ == State::Listening) {
        pollAccept();
        return;
    }
    if (state_ == State::Connecting) {
        pollConnect();
        return;
    }
    if (client_ == -1) return;
    flushSend();
    if (state_ == State::Finished) return;
    readSocket();
    if (state_ == State::Finished) return;
    flushSend();
    if (state_ == State::Finished) return;
    if (state_ == State::Handshake || state_ == State::Negotiating) {
        if (nowMs_ - stateSinceMs_ > kHandshakeTimeoutMs) {
            fsx::log_msg("netplay: timeout en el handshake");
            finish(EndReason::Timeout);
        }
        return;
    }
    if (state_ == State::Running) {
        // A local pause always refreshes the receive watchdog; so does a
        // remote pause (the peer is in its menu and sends nothing).
        if (localPaused_ || remotePaused_) {
            lastRecvMs_ = nowMs_;
        } else if (nowMs_ - lastRecvMs_ > kRunningTimeoutMs) {
            fsx::log_msg("netplay: sin datos del otro jugador durante %llu ms", (unsigned long long)(nowMs_ - lastRecvMs_));
            finish(EndReason::Timeout);
            return;
        }
        // Periodic PING while playing to log the real in-game RTT.
        if (role_ == Role::Host && !localPaused_ && !remotePaused_ && nowMs_ - lastPingMs_ >= 1000) {
            lastPingMs_ = nowMs_;
            std::vector<uint8_t> ping;
            put64(ping, nowMs_);
            queueMsg(MSG_PING, ping.data(), ping.size());
            flushSend();
        }
    }
}

void Netplay::readSocket() {
    char buf[4096];
    np_sock s = static_cast<np_sock>(client_);
    for (;;) {
        int n = ::recv(s, buf, sizeof(buf), 0);
        if (n > 0) {
            lastRecvMs_ = nowMs_;
            inBuf_.insert(inBuf_.end(), reinterpret_cast<uint8_t*>(buf), reinterpret_cast<uint8_t*>(buf) + n);
            if (inBuf_.size() > kMaxMsg * 2) {
                finish(EndReason::NetworkError);
                return;
            }
            continue;
        }
        if (n == 0) {
            // Peer closed the connection.
            if (state_ == State::Running || state_ == State::Handshake || state_ == State::Negotiating) {
                finish(EndReason::PeerLeft);
            }
            return;
        }
        int e = np_last_error();
        if (np_would_block(e)) break;
        if (np_interrupted(e)) continue;
        if (state_ != State::Idle) finish(EndReason::NetworkError);
        return;
    }
    parseFrames();
}

void Netplay::parseFrames() {
    size_t off = 0;
    while (state_ != State::Finished && inBuf_.size() - off >= 12) {
        const uint8_t* p = inBuf_.data() + off;
        if (p[0] != 'R' || p[1] != 'N' || p[2] != 'E' || p[3] != 'T' || p[4] != kVersion) {
            fsx::log_msg("netplay: cabecera invalida (protocolo distinto)");
            finish(EndReason::NetworkError);
            break;
        }
        const uint8_t type = p[5];
        const uint32_t len = rd32(p + 8);
        if (len > kMaxMsg) {
            finish(EndReason::NetworkError);
            break;
        }
        if (inBuf_.size() - off < 12 + len) break;
        dispatch(type, p + 12, len);
        off += 12 + len;
    }
    if (off) inBuf_.erase(inBuf_.begin(), inBuf_.begin() + static_cast<long>(off));
}

void Netplay::dispatch(uint8_t type, const uint8_t* payload, size_t len) {
    switch (type) {
        case MSG_HELLO: onHello(payload, len); break;
        case MSG_REJECT:
            if (len >= 1) {
                const uint8_t code = payload[0];
                finish(code == 1 ? EndReason::RomMismatch : code == 2 ? EndReason::SramMismatch : EndReason::Rejected);
            } else {
                finish(EndReason::Rejected);
            }
            break;
        case MSG_PING:
            if (role_ == Role::Guest && len >= 8) {
                uint8_t out[8];
                for (int i = 0; i < 8; ++i) out[i] = payload[i];
                queueMsg(MSG_PONG, out, sizeof(out));
            }
            break;
        case MSG_PONG: onPong(payload, len); break;
        case MSG_START: onStart(payload, len); break;
        case MSG_SRAM: onSram(payload, len); break;
        case MSG_READY:
            if (role_ == Role::Host && state_ == State::Negotiating) enterRunning();
            break;
        case MSG_INPUT: onInput(payload, len); break;
        case MSG_PAUSE:
            if (state_ == State::Running || state_ == State::Negotiating) {
                remotePaused_ = true;
                fsx::log_msg("netplay: el otro jugador ha pausado");
            }
            break;
        case MSG_RESUME:
            remotePaused_ = false;
            fsx::log_msg("netplay: el otro jugador ha reanudado");
            break;
        case MSG_BYE:
            fsx::log_msg("netplay: el otro jugador ha cerrado la sesion (BYE)");
            finish(EndReason::PeerLeft);
            break;
        case MSG_DELAY:
            if (role_ == Role::Guest && state_ == State::Running && len >= 1) {
                int k = payload[0];
                if (k < 1) k = 1;
                if (k > 4) k = 4;
                applyDelayIncrease(k, false);
            }
            break;
        case MSG_DELAYREQ:
            if (role_ == Role::Host && state_ == State::Running && delay_ < 12 &&
                nowMs_ - lastDelayBumpMs_ >= 1000) {
                applyDelayIncrease(1, true);
            }
            break;
        default: break;
    }
}

void Netplay::onHello(const uint8_t* p, size_t len) {
    if (helloPeer_ || len < 32) return;
    peerConsole_ = rd16(p);
    peerCore_ = rd16(p + 2);
    peerRomSize_ = rd64(p + 4);
    peerRomHash_ = rd64(p + 12);
    peerSramSize_ = rd32(p + 20);
    peerSramHash_ = rd64(p + 24);
    fsx::log_msg("netplay: HELLO remoto consola=%d nucleo=%d rom=%016llx (%llu B) sram=%u B", peerConsole_, peerCore_,
                 (unsigned long long)peerRomHash_, (unsigned long long)peerRomSize_, peerSramSize_);
    if (peerConsole_ != consoleId_ || peerCore_ != coreKind_ || peerRomHash_ != romHash_ || peerRomSize_ != romSize_) {
        fsx::log_msg("netplay: ROM o sistema distinto (local consola=%d nucleo=%d rom=%016llx %llu B)", consoleId_,
                     coreKind_, (unsigned long long)romHash_, (unsigned long long)romSize_);
        static const uint8_t kCode = 1;
        reject(kCode, EndReason::RomMismatch);
        return;
    }
    helloPeer_ = true;
    if (role_ == Role::Host) {
        std::vector<uint8_t> ping;
        put64(ping, nowMs_);
        queueMsg(MSG_PING, ping.data(), ping.size());
    }
}

void Netplay::onPong(const uint8_t* p, size_t len) {
    if (role_ != Role::Host || len < 8) return;
    const uint64_t t0 = rd64(p);
    uint64_t rtt = nowMs_ >= t0 ? nowMs_ - t0 : 0;
    if (rtt > 5000) rtt = 5000;
    if (state_ == State::Running) {
        if (nowMs_ - lastRttLogMs_ >= 5000) {
            lastRttLogMs_ = nowMs_;
            fsx::log_msg("netplay: RTT en juego %llu ms (retraso %d frames)", (unsigned long long)rtt, delay_);
        }
        return;
    }
    if (state_ != State::Handshake) return;
    // Input delay: enough frames to cover one-way latency plus a small jitter
    // margin, rounded up to whole frames. Start at 1 frame; blocking waits
    // cover brief late arrivals and reportStall grows it if waits persist.
    int d = static_cast<int>(std::ceil((static_cast<double>(rtt) * 0.5 + 4.0) / frameMs_));
    if (d < 1) d = 1;
    if (d > 12) d = 12;
    delay_ = d;
    sramFollows_ = (peerSramSize_ != localSram_.size()) || (peerSramHash_ != localSramHash_);
    std::vector<uint8_t> st;
    put16(st, static_cast<uint16_t>(delay_));
    put8(st, sramFollows_ ? 1 : 0);
    put8(st, 0);
    put32(st, static_cast<uint32_t>(localSram_.size()));
    put64(st, localSramHash_);
    queueMsg(MSG_START, st.data(), st.size());
    if (sramFollows_) {
        fsx::log_msg("netplay: guardado distinto; enviando SRAM del anfitrion (%u B)", (unsigned)localSram_.size());
        queueMsg(MSG_SRAM, localSram_.data(), localSram_.size());
    }
    state_ = State::Negotiating;
    stateSinceMs_ = nowMs_;
    fsx::log_msg("netplay: RTT %llu ms -> retraso de entrada %d frames", (unsigned long long)rtt, delay_);
}

void Netplay::onStart(const uint8_t* p, size_t len) {
    if (role_ != Role::Guest || len < 16) return;
    if (state_ != State::Handshake) return;
    const int d = rd16(p);
    delay_ = std::max(1, std::min(12, d)); // same range as the host
    sramFollows_ = p[2] != 0;
    hostSramSize_ = rd32(p + 4);
    hostSramHash_ = rd64(p + 8);
    fsx::log_msg("netplay: START delay=%d sramFollow=%d hostSram=%u B", delay_, sramFollows_ ? 1 : 0, hostSramSize_);
    if (hostSramSize_ != localSram_.size()) {
        fsx::log_msg("netplay: tamano de SRAM distinto (local %u, anfitrion %u)", (unsigned)localSram_.size(), hostSramSize_);
        static const uint8_t kCode = 2;
        reject(kCode, EndReason::SramMismatch);
        return;
    }
    if (!sramFollows_) {
        queueMsg(MSG_READY, nullptr, 0);
        enterRunning();
        return;
    }
    state_ = State::Negotiating;
    stateSinceMs_ = nowMs_;
}

void Netplay::onSram(const uint8_t* p, size_t len) {
    if (role_ != Role::Guest || state_ != State::Negotiating) return;
    if (len != localSram_.size() || len != hostSramSize_) {
        static const uint8_t kCode = 2;
        reject(kCode, EndReason::SramMismatch);
        return;
    }
    sramOverride_.assign(p, p + len);
    sramOverridePending_ = true;
    fsx::log_msg("netplay: SRAM del anfitrion recibida (%u B)", (unsigned)len);
    queueMsg(MSG_READY, nullptr, 0);
    enterRunning();
}

void Netplay::onInput(const uint8_t* p, size_t len) {
    if (len < 8) return;
    if (state_ != State::Running) return;
    const uint32_t key = rd32(p);
    const uint16_t mask = rd16(p + 4);
    if (key != nextRemoteKey_) {
        fsx::log_msg("netplay: desincronizacion de entradas (esperaba %u, recibi %u)", nextRemoteKey_, key);
        finish(EndReason::NetworkError);
        return;
    }
    remoteQ_.push_back(mask);
    ++nextRemoteKey_;
    if (remoteQ_.size() > 512) finish(EndReason::NetworkError);
}

void Netplay::enterRunning() {
    state_ = State::Running;
    stateSinceMs_ = lastRecvMs_ = nowMs_;
    inputsBegun_ = false;
    localQ_.clear();
    remoteQ_.clear();
    nextLocalKey_ = 0;
    nextRemoteKey_ = 0;
    remotePaused_ = false;
    if (localPaused_) {
        queueMsg(MSG_PAUSE, nullptr, 0);
        pauseSent_ = true;
    } else {
        pauseSent_ = false;
    }
    fsx::log_msg("netplay: sesion en marcha (jugador %d, retraso %d frames)", playerIndex() + 1, delay_);
}

void Netplay::reject(uint8_t code, EndReason reason) {
    queueMsg(MSG_REJECT, &code, 1);
    flushSend();
    finish(reason);
}

void Netplay::finish(EndReason reason) {
    if (state_ == State::Finished) return;
    closeSockets();
    endReason_ = reason;
    state_ = State::Finished;
    fsx::log_msg("netplay: fin (motivo=%d)", static_cast<int>(reason));
}

void Netplay::stop() {
    if (state_ == State::Running || state_ == State::Negotiating || state_ == State::Handshake) {
        queueMsg(MSG_BYE, nullptr, 0);
        flushSend();
    }
    resetSession();
}

void Netplay::setLocalPaused(bool paused) {
    if (localPaused_ == paused) return;
    localPaused_ = paused;
    if (paused) lastRecvMs_ = nowMs_;
    if (state_ == State::Running) {
        if (paused && !pauseSent_) {
            queueMsg(MSG_PAUSE, nullptr, 0);
            pauseSent_ = true;
            fsx::log_msg("netplay: pausa local enviada");
        } else if (!paused && pauseSent_) {
            queueMsg(MSG_RESUME, nullptr, 0);
            pauseSent_ = false;
            fsx::log_msg("netplay: reanudacion local enviada");
        }
    }
}

bool Netplay::takeSramOverride(std::vector<uint8_t>& out) {
    if (!sramOverridePending_) return false;
    out.swap(sramOverride_);
    sramOverridePending_ = false;
    return true;
}

void Netplay::beginInputs(uint16_t initialMask) {
    if (state_ != State::Running || inputsBegun_) return;
    inputsBegun_ = true;
    lastLocalMask_ = initialMask;
    localQ_.clear();
    for (int i = 0; i < delay_; ++i) {
        localQ_.push_back(initialMask);
        sendInput(initialMask);
    }
}

void Netplay::sendInput(uint16_t mask) {
    uint8_t p[8];
    const uint32_t key = nextLocalKey_++;
    p[0] = static_cast<uint8_t>(key & 0xFF);
    p[1] = static_cast<uint8_t>((key >> 8) & 0xFF);
    p[2] = static_cast<uint8_t>((key >> 16) & 0xFF);
    p[3] = static_cast<uint8_t>((key >> 24) & 0xFF);
    p[4] = static_cast<uint8_t>(mask & 0xFF);
    p[5] = static_cast<uint8_t>((mask >> 8) & 0xFF);
    p[6] = 0;
    p[7] = 0;
    queueMsg(MSG_INPUT, p, sizeof(p));
}

bool Netplay::captureAndSend(uint16_t mask) {
    if (state_ != State::Running || !inputsBegun_) return false;
    lastLocalMask_ = mask;
    localQ_.push_back(mask);
    sendInput(mask);
    return state_ == State::Running;
}

void Netplay::reportStall(uint64_t waitMs) {
    if (state_ != State::Running || !inputsBegun_ || waitMs == 0) return;
    if (localPaused_ || remotePaused_) return;
    if (stallWindowStartMs_ == 0) stallWindowStartMs_ = nowMs_;
    stallAccumMs_ += waitMs;
    if (nowMs_ - stallWindowStartMs_ < 1000) return;
    const uint64_t accum = stallAccumMs_;
    stallWindowStartMs_ = nowMs_;
    stallAccumMs_ = 0;
    if (accum < 25 || delay_ >= 12 || nowMs_ - lastDelayBumpMs_ < 1000) return;
    if (role_ == Role::Host) {
        fsx::log_msg("netplay: esperas acumuladas %llu ms en 1 s; subiendo retraso", (unsigned long long)accum);
        applyDelayIncrease(1, true);
    } else {
        const uint8_t k = 1;
        queueMsg(MSG_DELAYREQ, &k, 1);
        flushSend();
        lastDelayBumpMs_ = nowMs_;
        fsx::log_msg("netplay: esperas acumuladas %llu ms en 1 s; pidiendo subir retraso", (unsigned long long)accum);
    }
}

void Netplay::applyDelayIncrease(int frames, bool announce) {
    if (state_ != State::Running || !inputsBegun_) return;
    if (frames < 1) return;
    if (delay_ + frames > 12) frames = 12 - delay_;
    if (frames <= 0) return;
    if (announce && role_ == Role::Host) {
        const uint8_t k = static_cast<uint8_t>(frames);
        queueMsg(MSG_DELAY, &k, 1);
    }
    for (int i = 0; i < frames; ++i) {
        // Repeat the latest local input for the extra buffered frames; the
        // keys stay consecutive, so both input streams remain in lockstep.
        localQ_.push_back(lastLocalMask_);
        sendInput(lastLocalMask_);
    }
    delay_ += frames;
    lastDelayBumpMs_ = nowMs_;
    fsx::log_msg("netplay: retraso de entrada subido a %d frames", delay_);
    flushSend();
}

bool Netplay::frameReady() const {
    return state_ == State::Running && inputsBegun_ && !localQ_.empty() && !remoteQ_.empty();
}

void Netplay::takeInputs(uint16_t& localMask, uint16_t& remoteMask) {
    if (localQ_.empty() || remoteQ_.empty()) {
        localMask = 0;
        remoteMask = 0;
        return;
    }
    localMask = localQ_.front();
    localQ_.pop_front();
    remoteMask = remoteQ_.front();
    remoteQ_.pop_front();
}
