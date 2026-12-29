// SPDX-License-Identifier: MIT
// Background MTP server (USB device) for transferring ROMs, covers, saves and
// config between a PC and the console, adapted from ounce-mtp (MIT).
#pragma once

#include <string>

class MtpServer {
public:
    enum State { Off = 0, Starting, Waiting, Connected, Failed };
    MtpServer();
    ~MtpServer();
    MtpServer(const MtpServer&) = delete;
    MtpServer& operator=(const MtpServer&) = delete;

    // Starts the MTP device on the USB port; rootDir is exposed as "/".
    // Returns false (and fills error) when the buffers or the USB stack fail.
    bool start(const std::string& rootDir, const std::string& version, std::string* error);
    void stop();
    bool running() const;
    int state() const;  // State (0 Off .. 4 Failed)
    int speed() const;  // 0 unknown, 1 full (USB 1.1), 2 high (USB 2), 3 super (USB 3)
    std::string lastError() const;
    static const char* speedName(int speed);  // "USB 3", "USB 2", "USB 1.1"

private:
    struct Impl;
    static void worker(Impl* imp);
    Impl* impl_ = nullptr;
};
