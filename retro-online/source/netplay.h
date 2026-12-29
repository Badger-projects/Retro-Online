// Online 2-player netplay: both consoles run the same game locally and
// only controller inputs travel over a TCP connection. The host is player 1
// and the guest is player 2. Inputs are exchanged lockstep with an automatic
// input delay (measured during the handshake) so the game does not wait for
// the network every frame.
#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

class Netplay {
public:
    enum class Role { Host, Guest };
    enum class State { Idle, Listening, Connecting, Handshake, Negotiating, Running, Finished };
    enum class EndReason { None, PeerLeft, RomMismatch, SramMismatch, Timeout, NetworkError, Rejected };

    Netplay();
    ~Netplay();

    Netplay(const Netplay&) = delete;
    Netplay& operator=(const Netplay&) = delete;

    // Starts a session: host listens on port, guest connects to ip:port.
    // sram points to the core's battery RAM (copied) so the host can send it
    // to the guest at the start (host's save is authoritative).
    bool start(Role role, const std::string& ip, int port, int consoleId, int coreKind, uint64_t romHash,
               uint64_t romSize, double fps, const uint8_t* sram, size_t sramSize, std::string& error);
    // Non-blocking progress: connection setup, handshake and packet reading.
    void poll(uint64_t nowMs);
    // Closes the session (sends BYE best-effort) and returns to Idle.
    void stop();

    bool isOpen() const { return state_ != State::Idle; }
    bool isRunning() const { return state_ == State::Running; }
    bool hasEnded() const { return state_ == State::Finished; }
    State state() const { return state_; }
    EndReason endReason() const { return endReason_; }
    Role role() const { return role_; }
    int playerIndex() const { return role_ == Role::Host ? 0 : 1; }
    int inputDelay() const { return delay_; }
    int port() const { return port_; }
    const std::string& host() const { return host_; }
    bool remotePaused() const { return remotePaused_; }
    // App calls this when the local pause menu opens/closes (sends PAUSE/RESUME).
    void setLocalPaused(bool paused);

    // Guest side: true once if the host's save RAM was received and must be
    // copied into the core's battery buffer.
    bool takeSramOverride(std::vector<uint8_t>& out);

    // Input pipeline (lockstep with inputDelay() frames):
    //  - beginInputs: sends the initial delayed inputs (frames 0..delay-1).
    //  - captureAndSend: call once per simulation frame; queues the local input
    //    for frame (f + delay) and sends it. Returns false if the session died.
    //  - frameReady: true when the remote input for the current frame arrived.
    //  - takeInputs: consumes both inputs for the current frame.
    //  - reportStall: call after blocking for a late remote input; if
    //    the accumulated waits are sustained, the input delay grows by one
    //    frame on both peers (host decides and announces it to the guest).
    void beginInputs(uint16_t initialMask);
    bool captureAndSend(uint16_t mask);
    bool frameReady() const;
    void takeInputs(uint16_t& localMask, uint16_t& remoteMask);
    void reportStall(uint64_t waitMs);

private:
    bool startHost(std::string& error);
    bool startGuest(const std::string& ip, std::string& error);
    void pollAccept();
    void pollConnect();
    void attemptConnect();
    void onConnected();
    void sendHello();
    void flushSend();
    void readSocket();
    void parseFrames();
    void dispatch(uint8_t type, const uint8_t* payload, size_t len);
    void onHello(const uint8_t* p, size_t len);
    void onPong(const uint8_t* p, size_t len);
    void onStart(const uint8_t* p, size_t len);
    void onSram(const uint8_t* p, size_t len);
    void onInput(const uint8_t* p, size_t len);
    void queueMsg(uint8_t type, const uint8_t* payload, size_t len);
    void sendInput(uint16_t mask);
    void applyDelayIncrease(int frames, bool announce);
    void enterRunning();
    void reject(uint8_t code, EndReason reason);
    void finish(EndReason reason);
    void closeSockets();
    void resetSession();

    Role role_ = Role::Host;
    State state_ = State::Idle;
    EndReason endReason_ = EndReason::None;

    // Local configuration.
    int consoleId_ = 0;
    int coreKind_ = 0;
    uint64_t romHash_ = 0;
    uint64_t romSize_ = 0;
    double frameMs_ = 16.667;
    std::vector<uint8_t> localSram_;
    uint64_t localSramHash_ = 0;

    std::string host_;
    int port_ = 0;
    uint8_t peerIp_[4] = {0, 0, 0, 0};
    intptr_t client_ = -1;
    intptr_t listener_ = -1;
    bool connecting_ = false;
    uint64_t nowMs_ = 0;
    uint64_t stateSinceMs_ = 0;
    uint64_t lastRecvMs_ = 0;
    uint64_t nextRetryMs_ = 0;

    // Handshake state.
    bool helloPeer_ = false;
    int peerConsole_ = -1;
    int peerCore_ = -1;
    uint64_t peerRomHash_ = 0;
    uint64_t peerRomSize_ = 0;
    uint32_t peerSramSize_ = 0;
    uint64_t peerSramHash_ = 0;
    int delay_ = 1;
    uint32_t hostSramSize_ = 0;
    uint64_t hostSramHash_ = 0;
    bool sramFollows_ = false;
    bool sramOverridePending_ = false;
    std::vector<uint8_t> sramOverride_;

    // Stream buffers.
    std::vector<uint8_t> inBuf_;
    std::vector<uint8_t> outBuf_;
    size_t outOff_ = 0;

    // Input pipeline.
    bool inputsBegun_ = false;
    std::deque<uint16_t> localQ_;
    std::deque<uint16_t> remoteQ_;
    uint32_t nextLocalKey_ = 0;
    uint32_t nextRemoteKey_ = 0;
    uint16_t lastLocalMask_ = 0;
    uint64_t stallWindowStartMs_ = 0;
    uint64_t stallAccumMs_ = 0;
    uint64_t lastDelayBumpMs_ = 0;
    uint64_t lastPingMs_ = 0;
    uint64_t lastRttLogMs_ = 0;

    // Pause handshake.
    bool localPaused_ = false;
    bool remotePaused_ = false;
    bool pauseSent_ = false;
};
