// SPDX-License-Identifier: MIT
// MTP responder: parses commands from the host and answers them.
// Adapted from ounce-mtp by asuasu (https://github.com/asuasu/ounce-mtp, MIT):
// the game-saves storage mode is not included; the single storage is the SD card.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MTP_CHUNK (1u << 20)   // largest dataset (object info, handle lists, ...)
#define MTP_XFER  (8u << 20)   // USB transfer size for file data

/// Sets the root folder exposed as "/" (sdmc: on the console) and the version
/// string reported in DeviceInfo. Allocates the transfer buffers (about 16 MiB).
bool mtpInit(const char* root, const char* version);
void mtpExit(void);
/// Forget the session (and the pending upload) after the host went away.
void mtpReset(void);
/// Buffer for the next command container (page-aligned, 0x1000 bytes).
uint8_t* mtpCommandBuffer(void);
/// Handle one container received on bulk OUT. Returns false on a transport
/// error, after which USB should be reset.
bool mtpHandle(const uint8_t* data, uint32_t len);
/// Monotonic clock in nanoseconds (defined in mtp_server.cpp).
uint64_t mtpNowNs(void);

#ifdef __cplusplus
}
#endif
