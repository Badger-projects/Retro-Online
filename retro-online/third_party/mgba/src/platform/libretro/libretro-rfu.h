/* Copyright (c) 2026 Retro Online contributors
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#ifndef LIBRETRO_RFU_H
#define LIBRETRO_RFU_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* GBA Wireless Adapter (RFU) state machine over the network link.
 *
 * The state machine is an independent port of gameplaySP's rfu.c (GPL-2.0+,
 * David Guillen Fandos), which emulates the AGB-015 adapter as seen from the
 * GBA serial port (STWI command protocol) and its host/client radio protocol.
 * Register accesses and packet transport are provided by the caller. */

typedef void (*GBARfuSendFn)(void* ctx, uint16_t client_id, const void* buf, size_t len);
typedef void (*GBARfuPollFn)(void* ctx);

/* Hooks implemented by the link driver (libretro-link.c). */
uint16_t GBARfuGetSIOCNT(void);
/* Pushes a word as the RFU master would (writes SIODATA32, clears the start
 * bit); returns true when the serial IRQ is enabled and should be raised. */
bool GBARfuPushWord(uint32_t word);

void GBARfuSetTransport(void* ctx, GBARfuSendFn send, GBARfuPollFn poll);
void GBARfuReset(void);
/* Radio link to the peer console was lost: drop connected clients (or leave
 * client state) so the game's RFU library reports the disconnection. */
void GBARfuPeerLost(void);
uint32_t GBARfuTransfer(uint32_t value);
bool GBARfuUpdate(unsigned cycles);
void GBARfuFrameUpdate(void);
void GBARfuNetReceive(const void* buf, size_t len, uint16_t client_id);

#endif
