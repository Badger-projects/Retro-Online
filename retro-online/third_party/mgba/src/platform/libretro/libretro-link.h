/* Copyright (c) 2026 Retro Online contributors
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#ifndef LIBRETRO_LINK_H
#define LIBRETRO_LINK_H

#include <mgba-util/common.h>

CXX_GUARD_START

#include <mgba/internal/gba/sio.h>
#include <mgba/core/timing.h>

struct GBA;

/* Game Boy Advance Game Link over the network (two consoles, one link cable).
 *
 * The server end of the socket is the GBA "player 0" (the one that clocks the
 * transfers, the master); the client end is player 1 (the slave, which only
 * answers the master's clock). This is the same role split mGBA's local
 * multiplayer lockstep uses between its first and second player, moved onto
 * UDP datagrams with the same retransmission scheme as the Game Boy link:
 *
 *   REQUEST  master -> slave   kind (MULTI), baud and the master's outgoing
 *                              data; repeated every GBALINK_RETRY_MS until the
 *                              matching RESPONSE
 *   RESPONSE slave -> master   the slave's outgoing data for that kind (or
 *                              0xFFFF when the slave is not in MULTI mode);
 *                              repeated for every repeated REQUEST of the
 *                              same sequence number
 *   HELLO    client -> server  keepalive / lets the server learn the client
 *   HELLOACK server -> client  answer to HELLO
 *
 * The slave performs its side of a transfer when the REQUEST arrives (the
 * way a real shift register shifts when the master clocks it) and answers
 * with the data it had loaded.
 *
 * The master waits in start() for the RESPONSE (synchronously). An
 * asynchronous variant was tried: letting the guest run during each word
 * avoids the per-word stall, but Pokémon's link code clocks a 9-word burst
 * every VBlank and flags LAG_MASTER as soon as a burst crosses a frame
 * boundary, after which it never starts another burst. So the master has to
 * finish its burst within the emulated frame, which also means the guest's
 * frame takes as long in real time as the round trips of the burst. That is
 * inherent to the GBA cable protocol: each word of the burst depends on the
 * previous word's response (one round trip per word).
 *
 * NORMAL8/NORMAL32 transfers are not networked: they are completed locally.
 * Gen 3 Pokémon games use 32-bit normal transfers at the main menu and when
 * entering the Union Room only to look for the Wireless Adapter (the
 * "NINTENDO" SIO32 ID probe); with no adapter the probe must fail quickly and
 * locally instead of stalling the game on every probe word.
 */

enum GBALinkMode {
	GBALINK_OFF = 0,
	GBALINK_SERVER = 1,
	GBALINK_CLIENT = 2,
};

enum {
	GBALINK_KIND_MULTI = 1,
	GBALINK_KIND_NORMAL8 = 2,
	GBALINK_KIND_NORMAL32 = 3,
};

enum {
	GBALINK_FRAME_REQUEST = 1,
	GBALINK_FRAME_RESPONSE = 2,
	GBALINK_FRAME_HELLO = 5,
	GBALINK_FRAME_HELLO_ACK = 6,
};

#define GBALINK_MAX_QUEUED 2
#define GBALINK_RFU_QUEUE 32
#define GBALINK_RFU_REORDER 32
#define GBALINK_RFU_FRAME_MAX 128

struct GBALinkQueued {
	uint32_t masterData;
	uint16_t seq;
	uint8_t kind;
	uint8_t flags;
};

struct GBALinkDriver {
	struct GBASIODriver d;
	struct GBA* gba;
	struct mTimingEvent pollEvent;

	bool active;
	bool isServer;
	int port;
	char host[48];

	int sockfd;
	uint32_t peerIp;
	uint16_t peerPort;
	bool peerSet;
	bool connected;
	uint64_t nextOpenAttemptMs;
	uint64_t lastErrLogMs;
	uint64_t lastPeerRxMs;
	uint64_t nextHelloMs;
	uint64_t lastStatsMs;
	uint8_t peerMode;

	/* Master side: REQUEST in flight, completed when the RESPONSE arrives. */
	uint16_t sendSeq;
	bool pending;
	bool blocking; /* start() is waiting synchronously for the RESPONSE */
	bool respGot;
	uint32_t respData;
	uint8_t respKind;
	uint16_t pendingSeq;
	uint32_t pendingOut;
	uint64_t pendingStartUs;
	uint8_t pendingKind;
	uint8_t pendingFlags;
	uint64_t nextReqRetryUs;
	uint64_t reqDeadlineUs;

	/* Result of the transfer this core is currently completing. */
	uint16_t multiResult[4];
	uint32_t normalResult;
	uint8_t resultKind;

	/* Slave side: last answered REQUEST and transfers queued on the core. */
	uint16_t lastReqSeq;
	bool haveLastReq;
	uint32_t lastRespData;
	uint8_t lastRespKind;
	uint8_t queuedCount;
	struct GBALinkQueued queued[GBALINK_MAX_QUEUED];

	/* Wireless Adapter (RFU) emulation over the same UDP socket. The RFU
	 * packets are carried with their own stop-and-wait reliability layer. */
	bool rfu;
	bool rfuPending;
	uint32_t rfuResult;
	bool inPump;
	uint32_t rfuResets;
	uint32_t rfuTransfers;
	uint32_t rfuTxPkts;
	uint32_t rfuRxPkts;
	uint32_t rfuPushes;
	uint16_t rfuTxNext;
	uint16_t rfuRxExpected;
	uint16_t rfuSession;
	uint16_t rfuPeerSession;
	bool rfuHavePeerSession;
	uint16_t rfuOutSeq[GBALINK_RFU_QUEUE];
	uint8_t rfuOutCount;
	uint8_t rfuOutLen[GBALINK_RFU_QUEUE];
	uint64_t rfuOutSentUs[GBALINK_RFU_QUEUE];
	uint8_t rfuOutData[GBALINK_RFU_QUEUE][GBALINK_RFU_FRAME_MAX];
	/* Out-of-order receive buffer: the sender pipelines up to
	 * GBALINK_RFU_QUEUE packets, so datagrams may arrive reordered. */
	uint16_t rfuReorderSeq[GBALINK_RFU_REORDER];
	uint8_t rfuReorderLen[GBALINK_RFU_REORDER];
	bool rfuReorderUsed[GBALINK_RFU_REORDER];
	uint8_t rfuReorderData[GBALINK_RFU_REORDER][GBALINK_RFU_FRAME_MAX];

	/* Counters (per game session). */
	uint64_t txFrames;
	uint64_t rxFrames;
	uint64_t reqSent;
	uint64_t respRecv;
	uint64_t reqHandled;
	uint64_t respSent;
	uint64_t timeouts;
	uint64_t retries;
	uint64_t masterTransfers;
	uint64_t slaveTransfers;
	uint64_t drops;
};

bool GBALinkStart(struct GBALinkDriver* link, struct GBA* gba, enum GBALinkMode mode, int port, const char* host);
void GBALinkStop(struct GBALinkDriver* link);
void GBALinkService(struct GBALinkDriver* link);

CXX_GUARD_END

#endif
