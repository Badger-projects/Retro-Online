// SPDX-License-Identifier: MIT
// Desktop-only loopback transport for the MTP responder. It implements the
// usbMtp* API of source/mtp_usb.h over in-memory transfer queues so the real
// MTP protocol code can be exercised without USB hardware:
//  - host/mtp_test_main.cpp drives a full MTP session against it;
//  - the Retro Online host build links it too, with RETRO_MTP_FAKE_USB=1
//    making the app believe a PC is connected (UI states in the autopilot).
#pragma once
#include <cstdint>
#include <vector>

namespace mtplb {
// Host side of the virtual cable. speed: 1 full (USB 1.1), 2 high (USB 2), 3 super (USB 3).
void hostConnect(bool on, int speed = 3);
// One bulk OUT transfer (host -> device). len 0 is a zero-length packet.
void hostSendOut(const void* data, uint32_t len);
// One bulk IN transfer (device -> host), empty for a zero-length packet.
bool hostRecvIn(std::vector<uint8_t>& out, int timeoutMs);
// Drop pending transfers (between test cases).
void hostReset();
}  // namespace mtplb
