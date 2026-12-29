// Minimal read/write FTP server (passive mode) for transferring ROMs, covers,
// saves and config between a PC and the console over the local network.
// Runs in its own thread and exposes the SD card root (sdmc:/) on Switch.
#pragma once

#include <cstdint>
#include <string>

class FtpServer {
public:
    FtpServer();
    ~FtpServer();
    FtpServer(const FtpServer&) = delete;
    FtpServer& operator=(const FtpServer&) = delete;

    // Starts listening on 0.0.0.0:port; rootDir is the directory exposed as "/".
    // Returns false (and keeps lastError()) if the socket cannot be opened.
    bool start(uint16_t port, const std::string& rootDir);
    void stop();
    bool running() const;
    uint16_t port() const;
    std::string lastError() const;

private:
    struct Impl;
    Impl* impl_ = nullptr;
    std::string lastError_;
};
