// SPDX-License-Identifier: MIT
// USB transport API for the MTP responder (adapted from ounce-mtp, MIT).
// Switch implementation: mtp_usb_switch.c (usb:ds). Desktop builds link the
// loopback transport in host/mtp_usb_loopback.cpp instead.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __SWITCH__
#include <switch.h>
#else
typedef uint32_t Result;
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define MTP_USB_VID 0x057E
#define MTP_USB_PID 0x201D

Result usbMtpInit(void);
void   usbMtpExit(void);
bool   usbMtpConfigured(void);
/// Raw UsbState (0 detached ... 5 configured, 6 suspended), or -1.
int    usbMtpState(void);
/// Max packet size of the bulk endpoints for the current link speed.
uint32_t usbMtpPacketSize(void);
const char* usbMtpSpeedName(void);
/// Link speed: 1 full (USB 1.1), 2 high (USB 2), 3 super (USB 3).
int    usbMtpSpeed(void);

/// Called every 250 ms while a transfer waits for the host; returning true
/// cancels the transfer.
void   usbMtpSetWaitHook(bool (*hook)(void));

/// Bulk OUT (host -> console). `buf` must be 0x1000-aligned.
Result usbMtpReadPost(void* buf, uint32_t size, uint32_t* urb);
/// Non-blocking check: true when the posted read finished (then *rc/*got are set).
bool   usbMtpReadPoll(uint32_t urb, uint64_t timeout_ns, Result* rc, uint32_t* got);
Result usbMtpReadWait(uint32_t urb, uint32_t* got);
Result usbMtpRead(void* buf, uint32_t size, uint32_t* got);
void   usbMtpReadCancel(void);
/// Consume the zero-length packet a host sends after a data phase whose
/// length is a multiple of the packet size (gives up after `timeoutNs`).
void   usbMtpReadZlp(uint64_t timeoutNs);

/// Bulk IN (console -> host). `buf` must be 0x1000-aligned.
Result usbMtpWritePost(void* buf, uint32_t size, uint32_t* urb);
Result usbMtpWriteWait(uint32_t urb, uint32_t* got);
Result usbMtpWrite(void* buf, uint32_t size);
/// Finish a data phase whose length is a multiple of the packet size.
Result usbMtpWriteZlp(void);
/// Post `buf` as the last chunk of a data phase, sending a zero-length packet
/// after it when the phase's total length is a multiple of the packet size.
Result usbMtpWriteLast(void* buf, uint32_t size, bool needZlp);

#ifdef __cplusplus
}
#endif
