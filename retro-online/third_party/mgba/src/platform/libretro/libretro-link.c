/* Copyright (c) 2026 Retro Online contributors
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#include "libretro-link.h"
#include "libretro-rfu.h"

#include <mgba/core/log.h>
#include <mgba/core/timing.h>
#include <mgba/internal/gba/gba.h>
#include <mgba/internal/gba/io.h>
#include <mgba/internal/gba/sio.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif
#else
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <time.h>
#endif

#define LINK_POLL_CYCLES 4096
#define LINK_FRAME_SIZE 12
#define LINK_RETRY_MS 25
#define LINK_RETRY_US (LINK_RETRY_MS * 1000)
#define LINK_HELLO_IDLE_MS 300
#define LINK_HELLO_CONN_MS 400
#define LINK_PEER_TIMEOUT_MS 3000
#define LINK_REQ_DEADLINE_MS 4000
#define LINK_OPEN_RETRY_MS 500
#define LINK_ERR_LOG_INTERVAL_MS 3000
#define LINK_STATS_INTERVAL_MS 3000
#define LINK_MAX_TRANSFER_LOG 400
#define LINK_FRAME_RFU_DATA 0x40
#define LINK_FRAME_RFU_ACK 0x41
#define LINK_RFU_HEADER 8
#define LINK_RFU_RETRY_US 20000
#define LINK_RECV_BUF_SIZE 160

static struct GBALinkDriver* g_link;

static uint64_t _linkNowUs(void) {
#ifdef _WIN32
	static LARGE_INTEGER freq;
	LARGE_INTEGER counter;
	if (!freq.QuadPart) {
		QueryPerformanceFrequency(&freq);
	}
	QueryPerformanceCounter(&counter);
	return (uint64_t) ((double) counter.QuadPart * 1000000.0 / (double) freq.QuadPart);
#else
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t) ts.tv_sec * 1000000ULL + (uint64_t) ts.tv_nsec / 1000;
#endif
}

static uint64_t _linkNowMs(void) {
	return _linkNowUs() / 1000;
}

static void _linkSleepMs(unsigned ms) {
#ifdef _WIN32
	Sleep(ms);
#else
	struct timespec ts;
	ts.tv_sec = ms / 1000;
	ts.tv_nsec = (long) (ms % 1000) * 1000000L;
	nanosleep(&ts, NULL);
#endif
}

static void _linkSetNonblocking(int fd, bool on) {
#ifdef _WIN32
	u_long v = on ? 1 : 0;
	ioctlsocket((SOCKET) (uintptr_t) fd, FIONBIO, &v);
#else
	int v = on ? 1 : 0;
	ioctl(fd, FIONBIO, &v);
#endif
}

static void _linkCloseSocket(int fd) {
	if (fd < 0) {
		return;
	}
#ifdef _WIN32
	closesocket((SOCKET) (uintptr_t) fd);
#else
	close(fd);
#endif
}

static int _linkLastError(void) {
#ifdef _WIN32
	return WSAGetLastError();
#else
	return errno;
#endif
}

static bool _linkWouldBlock(int e) {
#ifdef _WIN32
	return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS || e == WSAEALREADY || e == WSAENOBUFS;
#else
	return e == EAGAIN || e == EWOULDBLOCK || e == EINPROGRESS || e == EALREADY || e == ENOBUFS;
#endif
}

static bool _linkInterrupted(int e) {
#ifdef _WIN32
	return e == WSAEINTR;
#else
	return e == EINTR;
#endif
}

static void _linkErrText(int e, char* out, size_t size) {
#ifdef _WIN32
	snprintf(out, size, "WSA error %d", e);
#else
	snprintf(out, size, "%s", strerror(e));
#endif
}

static void _linkLogErr(struct GBALinkDriver* link, uint64_t nowMs, const char* fmt, ...) {
	if (link->lastErrLogMs && nowMs >= link->lastErrLogMs && nowMs - link->lastErrLogMs < LINK_ERR_LOG_INTERVAL_MS) {
		return;
	}
	link->lastErrLogMs = nowMs;
	char buf[200];
	va_list args;
	va_start(args, fmt);
	vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	mLOG(GBA_SIO, ERROR, "%s", buf);
}

static uint16_t _get16(const unsigned char* p) {
	return (uint16_t) (p[0] | (p[1] << 8));
}

static uint32_t _get32(const unsigned char* p) {
	return (uint32_t) p[0] | ((uint32_t) p[1] << 8) | ((uint32_t) p[2] << 16) | ((uint32_t) p[3] << 24);
}

static void _put16(unsigned char* p, uint16_t v) {
	p[0] = v & 0xFF;
	p[1] = (v >> 8) & 0xFF;
}

static void _put32(unsigned char* p, uint32_t v) {
	p[0] = v & 0xFF;
	p[1] = (v >> 8) & 0xFF;
	p[2] = (v >> 16) & 0xFF;
	p[3] = (v >> 24) & 0xFF;
}

static uint16_t _linkNewSeq(struct GBALinkDriver* link) {
	link->sendSeq += 1 + (uint16_t) ((_linkNowUs() >> 6) & 0x7F);
	if (!link->sendSeq) {
		link->sendSeq = 1;
	}
	return link->sendSeq;
}

static bool _linkSendRaw(struct GBALinkDriver* link, const unsigned char* buf, size_t len) {
	if (link->sockfd < 0 || !link->peerSet) {
		return false;
	}
	struct sockaddr_in to;
	memset(&to, 0, sizeof(to));
	to.sin_family = AF_INET;
	to.sin_port = htons(link->peerPort);
	to.sin_addr.s_addr = link->peerIp;
#ifdef _WIN32
	int n = sendto((SOCKET) (uintptr_t) link->sockfd, (const char*) buf, (int) len, 0,
	               (const struct sockaddr*) &to, (int) sizeof(to));
#else
	long n = sendto(link->sockfd, buf, len, 0, (const struct sockaddr*) &to, (socklen_t) sizeof(to));
#endif
	if (n >= 0 && (size_t) n == len) {
		link->txFrames++;
		return true;
	}
	return false;
}

static void _linkSendFrame(struct GBALinkDriver* link, uint8_t type, uint16_t seq, uint8_t kind, uint8_t flags, uint8_t mode, uint32_t data) {
	unsigned char buf[LINK_FRAME_SIZE];
	memset(buf, 0, sizeof(buf));
	buf[0] = type;
	_put16(buf + 1, seq);
	buf[3] = kind;
	buf[4] = flags;
	buf[5] = mode;
	_put32(buf + 8, data);
	_linkSendRaw(link, buf, LINK_FRAME_SIZE);
}

static void _linkPump(struct GBALinkDriver* link, uint64_t nowMs);

/* ------------------------------------------------------------------------ */
/* RFU transport (stop-and-wait reliable datagrams over the same UDP socket) */
/* ------------------------------------------------------------------------ */

static void _rfuTransportReset(struct GBALinkDriver* link) {
	link->rfuTxNext = 0;
	link->rfuRxExpected = 0;
	link->rfuOutCount = 0;
	memset(link->rfuOutSentUs, 0, sizeof(link->rfuOutSentUs));
	memset(link->rfuReorderUsed, 0, sizeof(link->rfuReorderUsed));
	/* New stream identity: the peer adopts our sequence numbers again even if
	 * only one side restarted its RFU stream (new game session, app restart). */
	uint16_t s = (uint16_t) (_linkNowUs() ^ ((uintptr_t) link >> 3));
	if (!s) {
		s = 0x5A5A;
	}
	link->rfuSession = s;
	link->rfuPeerSession = 0;
	link->rfuHavePeerSession = false;
}

static void _rfuSendAck(struct GBALinkDriver* link, uint16_t ack, uint16_t session) {
	unsigned char buf[LINK_RFU_HEADER];
	memset(buf, 0, sizeof(buf));
	buf[0] = LINK_FRAME_RFU_ACK;
	_put16(buf + 2, ack);
	_put16(buf + 4, session);
	_linkSendRaw(link, buf, sizeof(buf));
}

/* Sliding-window transport: every queued packet is sent immediately (up to
 * GBALINK_RFU_QUEUE in flight) and retransmitted individually until its own
 * ACK arrives. The RFU protocol exchanges tens of packets per second during
 * trades, and a stop-and-wait queue would serialise them at one packet per
 * round trip, stalling the game. */
static void _rfuTransportTick(struct GBALinkDriver* link, uint64_t nowUs) {
	if (!link->rfu || link->sockfd < 0 || !link->peerSet) {
		return;
	}
	for (unsigned i = 0; i < link->rfuOutCount; ++i) {
		uint64_t sent = link->rfuOutSentUs[i];
		if (sent != 0 && nowUs >= sent && nowUs - sent < LINK_RFU_RETRY_US) {
			continue;
		}
		uint8_t len = link->rfuOutLen[i];
		if (len == 0 || len > GBALINK_RFU_FRAME_MAX) {
			continue;
		}
		unsigned char frame[LINK_RFU_HEADER + GBALINK_RFU_FRAME_MAX];
		memset(frame, 0, LINK_RFU_HEADER);
		frame[0] = LINK_FRAME_RFU_DATA;
		_put16(frame + 2, link->rfuOutSeq[i]);
		_put16(frame + 4, link->rfuSession);
		_put16(frame + 6, len);
		memcpy(frame + LINK_RFU_HEADER, link->rfuOutData[i], len);
		link->rfuOutSentUs[i] = nowUs;
		_linkSendRaw(link, frame, LINK_RFU_HEADER + len);
	}
}

static void _rfuHandleAck(struct GBALinkDriver* link, uint16_t ack, uint16_t ackSession) {
	if (!link->rfu || link->rfuOutCount == 0) {
		return;
	}
	if (ackSession != link->rfuSession) {
		/* ACK for an older stream of ours (before a transport reset). */
		return;
	}
	for (unsigned i = 0; i < link->rfuOutCount; ++i) {
		if (link->rfuOutSeq[i] != ack) {
			continue;
		}
		for (unsigned j = i + 1; j < link->rfuOutCount; ++j) {
			link->rfuOutSeq[j - 1] = link->rfuOutSeq[j];
			link->rfuOutLen[j - 1] = link->rfuOutLen[j];
			link->rfuOutSentUs[j - 1] = link->rfuOutSentUs[j];
			memcpy(link->rfuOutData[j - 1], link->rfuOutData[j], link->rfuOutLen[j]);
		}
		link->rfuOutCount--;
		break;
	}
	_rfuTransportTick(link, _linkNowUs());
}

static void _rfuDeliver(struct GBALinkDriver* link, const unsigned char* payload, uint16_t len) {
	link->rfuRxPkts++;
	if (link->rfuRxPkts <= 12 || (link->rfuRxPkts % 64) == 0) {
		mLOG(GBA_SIO, INFO, "Wireless Adapter (RFU): net rx #%u (%u bytes)", (unsigned) link->rfuRxPkts, (unsigned) len);
	}
	GBARfuNetReceive(payload, len, link->isServer ? 1 : 0);
}

static void _rfuHandleData(struct GBALinkDriver* link, const unsigned char* frame, size_t n) {
	uint16_t seq = _get16(frame + 2);
	uint16_t peerSession = _get16(frame + 4);
	uint16_t len = _get16(frame + 6);
	if (len > GBALINK_RFU_FRAME_MAX || n < (size_t) LINK_RFU_HEADER + len) {
		return;
	}
	const unsigned char* payload = frame + LINK_RFU_HEADER;
	if (!link->rfuHavePeerSession || peerSession != link->rfuPeerSession) {
		/* The peer started a new RFU stream: resynchronise on its sequence. */
		link->rfuPeerSession = peerSession;
		link->rfuHavePeerSession = true;
		link->rfuRxExpected = seq;
		memset(link->rfuReorderUsed, 0, sizeof(link->rfuReorderUsed));
	}
	int16_t diff = (int16_t) (seq - link->rfuRxExpected);
	if (diff == 0) {
		_rfuSendAck(link, seq, peerSession);
		_rfuDeliver(link, payload, len);
		link->rfuRxExpected++;
		for (;;) {
			bool found = false;
			for (unsigned i = 0; i < GBALINK_RFU_REORDER; ++i) {
				if (link->rfuReorderUsed[i] && link->rfuReorderSeq[i] == link->rfuRxExpected) {
					link->rfuReorderUsed[i] = false;
					_rfuDeliver(link, link->rfuReorderData[i], link->rfuReorderLen[i]);
					link->rfuRxExpected++;
					found = true;
					break;
				}
			}
			if (!found) {
				break;
			}
		}
	} else if (diff > 0 && diff < GBALINK_RFU_REORDER) {
		/* Out of order but inside the window: buffer it for later delivery. */
		for (unsigned i = 0; i < GBALINK_RFU_REORDER; ++i) {
			if (link->rfuReorderUsed[i] && link->rfuReorderSeq[i] == seq) {
				break;
			}
			if (!link->rfuReorderUsed[i]) {
				link->rfuReorderUsed[i] = true;
				link->rfuReorderSeq[i] = seq;
				link->rfuReorderLen[i] = (uint8_t) len;
				memcpy(link->rfuReorderData[i], payload, len);
				break;
			}
		}
		_rfuSendAck(link, seq, peerSession);
	} else {
		/* Duplicate / already delivered: acknowledge so the sender drops it. */
		_rfuSendAck(link, seq, peerSession);
	}
}

static void _rfuQueuePacket(void* ctx, uint16_t client_id, const void* buf, size_t len) {
	UNUSED(client_id);
	struct GBALinkDriver* link = (struct GBALinkDriver*) ctx;
	if (!link || !link->rfu || len == 0 || len > GBALINK_RFU_FRAME_MAX || link->sockfd < 0 || !link->peerSet) {
		return;
	}
	if (link->rfuOutCount >= GBALINK_RFU_QUEUE) {
		return;
	}
	unsigned idx = link->rfuOutCount;
	link->rfuOutSeq[idx] = link->rfuTxNext++;
	memcpy(link->rfuOutData[idx], buf, len);
	link->rfuOutLen[idx] = (uint8_t) len;
	link->rfuOutSentUs[idx] = 0;
	link->rfuOutCount++;
	link->rfuTxPkts++;
	if (link->rfuTxPkts <= 12 || (link->rfuTxPkts % 64) == 0) {
		mLOG(GBA_SIO, INFO, "Wireless Adapter (RFU): net tx #%u (%u bytes)", (unsigned) link->rfuTxPkts, (unsigned) len);
	}
	_rfuTransportTick(link, _linkNowUs());
}

static void _rfuPollThunk(void* ctx) {
	struct GBALinkDriver* link = (struct GBALinkDriver*) ctx;
	if (!link || !link->rfu || link->inPump) {
		return;
	}
	uint64_t nowUs = _linkNowUs();
	_linkPump(link, nowUs / 1000);
	_rfuTransportTick(link, nowUs);
}

static void _linkCompleteMaster(struct GBALinkDriver* link, bool gotPeer, uint32_t data);

static void _linkResetSession(struct GBALinkDriver* link) {
	link->pending = false;
	link->blocking = false;
	link->respGot = false;
	link->respData = 0;
	link->resultKind = 0;
	link->haveLastReq = false;
	link->lastReqSeq = 0;
	link->lastRespData = 0;
	link->queuedCount = 0;
	link->peerMode = 0;
	link->sendSeq = 0;
}

static void _linkMarkConnected(struct GBALinkDriver* link) {
	uint64_t now = _linkNowMs();
	struct in_addr a;
	a.s_addr = link->peerIp;
	link->connected = true;
	link->lastPeerRxMs = now;
	link->nextHelloMs = now + LINK_HELLO_CONN_MS;
	if (link->isServer) {
		mLOG(GBA_SIO, INFO, "GameLink network server connected to client! (%s:%u)", inet_ntoa(a),
		     (unsigned) link->peerPort);
	} else {
		mLOG(GBA_SIO, INFO, "GameLink network client connected to server! (%s:%d)", inet_ntoa(a),
		     (int) link->peerPort);
	}
}

static void _linkLosePeer(struct GBALinkDriver* link, const char* reason) {
	if (!link->connected) {
		return;
	}
	if (link->pending && !link->blocking) {
		/* Do not leave the guest waiting forever on a transfer whose peer
		 * is gone: finish it as "no slave". */
		_linkCompleteMaster(link, false, 0);
	}
	mLOG(GBA_SIO, ERROR, "Error reading from socket: %s", reason);
	mLOG(GBA_SIO, INFO, "GameLink link closed: tx=%lluB rx=%lluB master=%llu slave=%llu timeouts=%llu drops=%llu",
	     (unsigned long long) (link->txFrames * LINK_FRAME_SIZE),
	     (unsigned long long) (link->rxFrames * LINK_FRAME_SIZE),
	     (unsigned long long) link->masterTransfers, (unsigned long long) link->slaveTransfers,
	     (unsigned long long) link->timeouts, (unsigned long long) link->drops);
	link->connected = false;
	if (link->isServer) {
		link->peerSet = false;
	}
	_linkResetSession(link);
	if (link->rfu) {
		/* Tell the emulated Wireless Adapter that the other console is gone
		 * so the game itself notices the disconnection. */
		GBARfuPeerLost();
		_rfuTransportReset(link);
	}
	link->nextHelloMs = 0;
}

static bool _linkResolveHost(struct GBALinkDriver* link, uint64_t nowMs) {
	if (!link->host[0]) {
		_linkLogErr(link, nowMs, "Error connecting to server: no server address configured");
		return false;
	}
	unsigned long in = inet_addr(link->host);
	uint32_t ip = 0;
	if (in != INADDR_NONE) {
		ip = (uint32_t) in;
	} else {
		struct hostent* h = gethostbyname(link->host);
		if (!h) {
			_linkLogErr(link, nowMs, "Error connecting to server: no such host: %s", link->host);
			return false;
		}
		memcpy(&ip, h->h_addr, sizeof(ip));
	}
	link->peerIp = ip;
	link->peerPort = (uint16_t) link->port;
	link->peerSet = true;
	return true;
}

static bool _linkOpenSocket(struct GBALinkDriver* link, uint64_t nowMs) {
	int fd = (int) socket(AF_INET, SOCK_DGRAM, 0);
	if (fd < 0) {
		char err[48];
		_linkErrText(_linkLastError(), err, sizeof(err));
		_linkLogErr(link, nowMs, "Error opening socket: %s", err);
		return false;
	}
	_linkSetNonblocking(fd, true);
#ifdef _WIN32
	/* Do not turn an ICMP port-unreachable into a read error: the peer console
	 * may simply not be running the app yet while the client looks for it. */
	BOOL off = FALSE;
	DWORD bytes = 0;
	WSAIoctl((SOCKET) (uintptr_t) fd, SIO_UDP_CONNRESET, &off, sizeof(off), NULL, 0, &bytes, NULL, NULL);
#endif
	struct sockaddr_in addr;
	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_port = htons((uint16_t) (link->isServer ? link->port : 0));
	addr.sin_addr.s_addr = htonl(INADDR_ANY);
#ifdef _WIN32
	int rc = bind((SOCKET) (uintptr_t) fd, (const struct sockaddr*) &addr, (int) sizeof(addr));
#else
	int rc = bind(fd, (const struct sockaddr*) &addr, (socklen_t) sizeof(addr));
#endif
	if (rc < 0) {
		char err[48];
		_linkErrText(_linkLastError(), err, sizeof(err));
		_linkLogErr(link, nowMs, link->isServer ? "Error on binding: %s" : "Error opening socket: %s", err);
		_linkCloseSocket(fd);
		return false;
	}
	link->sockfd = fd;
	link->peerSet = false;
	link->connected = false;
	if (link->isServer) {
		mLOG(GBA_SIO, INFO, "GameLink network server started! (port %d)", link->port);
	} else {
		mLOG(GBA_SIO, INFO, "Starting GameLink network client on %s:%d", link->host, link->port);
		if (!_linkResolveHost(link, nowMs)) {
			_linkCloseSocket(fd);
			link->sockfd = -1;
			return false;
		}
	}
	link->nextHelloMs = 0;
	link->nextOpenAttemptMs = 0;
	if (link->rfu) {
		_rfuTransportReset(link);
	}
	return true;
}

/* ------------------------------------------------------------------------ */
/* GBA side                                                                  */
/* ------------------------------------------------------------------------ */

static uint32_t _linkReadOut(struct GBALinkDriver* link, uint8_t kind) {
	struct GBA* gba = link->gba;
	switch (kind) {
	case GBALINK_KIND_MULTI:
		return gba->memory.io[GBA_REG(SIOMLT_SEND)] & 0xFFFF;
	case GBALINK_KIND_NORMAL8:
		return gba->memory.io[GBA_REG(SIODATA8)] & 0xFF;
	case GBALINK_KIND_NORMAL32:
		return (uint32_t) gba->memory.io[GBA_REG(SIODATA32_LO)] |
		       ((uint32_t) gba->memory.io[GBA_REG(SIODATA32_HI)] << 16);
	default:
		return 0;
	}
}

static enum GBASIOMode _linkKindMode(uint8_t kind) {
	switch (kind) {
	case GBALINK_KIND_MULTI:
		return GBA_SIO_MULTI;
	case GBALINK_KIND_NORMAL8:
		return GBA_SIO_NORMAL_8;
	case GBALINK_KIND_NORMAL32:
		return GBA_SIO_NORMAL_32;
	default:
		return (enum GBASIOMode) -1;
	}
}

static uint32_t _linkNoSlaveData(uint8_t kind) {
	switch (kind) {
	case GBALINK_KIND_MULTI:
		return 0xFFFF;
	case GBALINK_KIND_NORMAL8:
		return 0xFF;
	default:
		return 0xFFFFFFFF;
	}
}

/* Completes the master's in-flight transfer (RESPONSE received, deadline hit
 * or peer lost). Runs in the emulator thread, from the poll event / service
 * path, never from inside _linkStart: the guest keeps executing while the
 * REQUEST travels to the peer. */
static void _linkCompleteMaster(struct GBALinkDriver* link, bool gotPeer, uint32_t data) {
	struct GBASIO* sio = link->d.p;
	struct GBA* gba = link->gba;
	if (!link->pending) {
		return;
	}
	uint8_t kind = link->pendingKind;
	uint32_t out = link->pendingOut;
	uint16_t seq = link->pendingSeq;
	uint64_t elapsedMs = (_linkNowUs() - link->pendingStartUs) / 1000;
	link->pending = false;
	if (gotPeer) {
		link->respRecv++;
	} else {
		link->timeouts++;
	}
	if (kind == GBALINK_KIND_MULTI) {
		link->multiResult[0] = (uint16_t) out;
		link->multiResult[1] = gotPeer ? (uint16_t) data : 0xFFFF;
		link->multiResult[2] = 0xFFFF;
		link->multiResult[3] = 0xFFFF;
	} else {
		link->normalResult = gotPeer ? data : _linkNoSlaveData(kind);
	}
	link->resultKind = kind;
	if (link->masterTransfers <= LINK_MAX_TRANSFER_LOG || (link->masterTransfers % 200) == 0 || !gotPeer) {
		mLOG(GBA_SIO, INFO, "GameLink master xfer seq=%u kind=%u out=%08X -> %08X%s (%llums) @%llums",
		     (unsigned) seq, (unsigned) kind, (unsigned) out, (unsigned) (gotPeer ? data : _linkNoSlaveData(kind)),
		     gotPeer ? "" : " (timeout, no slave)", (unsigned long long) elapsedMs,
		     (unsigned long long) (_linkNowMs() % 100000));
	}
	if (!sio || !gba || sio->mode != _linkKindMode(kind)) {
		/* The guest switched serial mode while the transfer was in flight;
		 * its new SIOCNT write already replaced the busy bit. */
		return;
	}
	switch (kind) {
	case GBALINK_KIND_MULTI:
		GBASIOMultiplayerFinishTransfer(sio, link->multiResult, 0);
		break;
	case GBALINK_KIND_NORMAL8:
		GBASIONormal8FinishTransfer(sio, (uint8_t) link->normalResult, 0);
		break;
	case GBALINK_KIND_NORMAL32:
		GBASIONormal32FinishTransfer(sio, link->normalResult, 0);
		break;
	}
}

/* Starts the slave's share of a transfer the master just clocked. */
static void _linkSlaveBegin(struct GBALinkDriver* link, uint8_t kind, uint8_t flags, uint32_t masterData, uint32_t outData) {
	struct GBASIO* sio = link->d.p;
	struct GBA* gba = link->gba;
	enum GBASIOMode mode = _linkKindMode(kind);
	if (kind == GBALINK_KIND_MULTI) {
		link->multiResult[0] = (uint16_t) masterData;
		link->multiResult[1] = (uint16_t) outData;
		link->multiResult[2] = 0xFFFF;
		link->multiResult[3] = 0xFFFF;
	} else {
		link->normalResult = masterData;
	}
	link->resultKind = kind;
	sio->siocnt |= 0x80;
	uint16_t siocnt = sio->siocnt;
	if (kind == GBALINK_KIND_MULTI) {
		/* On real hardware the master's clock sets the pace. */
		siocnt = (siocnt & ~3) | (flags & 3);
	}
	int32_t cycles = GBASIOTransferCycles(mode, siocnt, 1);
	if (cycles <= 0) {
		cycles = 4096;
	}
	mTimingDeschedule(&gba->timing, &sio->completeEvent);
	mTimingSchedule(&gba->timing, &sio->completeEvent, cycles);
	link->slaveTransfers++;
}

/* Answers a REQUEST: sends the slave's current outgoing data and clocks its
 * shift register. Called either straight from _linkSlaveHandleRequest (slave
 * idle) or from _linkSlaveCheckQueue (slave was still shifting the previous
 * transfer when the master's next request arrived). */
static void _linkSlaveExecute(struct GBALinkDriver* link, uint16_t seq, uint8_t kind, uint8_t flags, uint32_t masterData) {
	struct GBASIO* sio = link->d.p;
	uint8_t myMode = (uint8_t) sio->mode;
	bool modeOk = (sio->mode == _linkKindMode(kind));
	uint32_t out = modeOk ? _linkReadOut(link, kind) : _linkNoSlaveData(kind);
	link->haveLastReq = true;
	link->lastReqSeq = seq;
	link->lastRespKind = kind;
	link->lastRespData = out;
	link->reqHandled++;
	_linkSendFrame(link, GBALINK_FRAME_RESPONSE, seq, kind, 0, myMode, out);
	link->respSent++;
	if (link->reqHandled <= LINK_MAX_TRANSFER_LOG || (link->reqHandled % 200) == 0) {
		mLOG(GBA_SIO, INFO, "GameLink slave: seq=%u kind=%u in=%08X out=%08X%s @%llums",
		     (unsigned) seq, (unsigned) kind, (unsigned) masterData, (unsigned) out,
		     modeOk ? "" : " (mode mismatch)",
		     (unsigned long long) (_linkNowMs() % 100000));
	}
	if (!modeOk) {
		return;
	}
	_linkSlaveBegin(link, kind, flags, masterData, out);
}

static void _linkSlaveHandleRequest(struct GBALinkDriver* link, uint16_t seq, uint8_t kind, uint8_t flags, uint32_t masterData) {
	struct GBASIO* sio = link->d.p;
	struct GBA* gba = link->gba;
	uint8_t myMode = (uint8_t) sio->mode;
	if (link->haveLastReq) {
		int16_t diff = (int16_t) (seq - link->lastReqSeq);
		if (diff == 0) {
			/* Retransmission: the master missed our RESPONSE, repeat it and
			 * do not clock the slave's shift register twice. */
			_linkSendFrame(link, GBALINK_FRAME_RESPONSE, seq, link->lastRespKind, 0, myMode, link->lastRespData);
			link->respSent++;
			return;
		}
		if (diff < 0) {
			/* Delayed copy of an older REQUEST: already answered, ignore. */
			return;
		}
	}
	if (mTimingIsScheduled(&gba->timing, &sio->completeEvent)) {
		/* The slave is still shifting the previous transfer. Do not answer
		 * yet: the outgoing data must be the one the guest loads for this
		 * transfer after finishing the previous one. Queue it and answer
		 * from _linkSlaveCheckQueue once the shift register is free. */
		unsigned i;
		for (i = 0; i < link->queuedCount; ++i) {
			if (link->queued[i].seq == seq) {
				return;
			}
		}
		if (link->queuedCount < GBALINK_MAX_QUEUED) {
			struct GBALinkQueued* q = &link->queued[link->queuedCount++];
			q->seq = seq;
			q->kind = kind;
			q->flags = flags;
			q->masterData = masterData;
		} else {
			link->drops++;
		}
		return;
	}
	_linkSlaveExecute(link, seq, kind, flags, masterData);
}

static void _linkSlaveCheckQueue(struct GBALinkDriver* link) {
	if (link->isServer || !link->gba) {
		return;
	}
	struct GBASIO* sio = link->d.p;
	if (!sio || mTimingIsScheduled(&link->gba->timing, &sio->completeEvent)) {
		return;
	}
	if (link->queuedCount == 0) {
		return;
	}
	struct GBALinkQueued q = link->queued[0];
	unsigned i;
	for (i = 1; i < link->queuedCount; ++i) {
		link->queued[i - 1] = link->queued[i];
	}
	link->queuedCount--;
	_linkSlaveExecute(link, q.seq, q.kind, q.flags, q.masterData);
}

static void _linkUpdateReady(struct GBALinkDriver* link) {
	struct GBASIO* sio = link->d.p;
	if (!sio || sio->mode != GBA_SIO_MULTI) {
		return;
	}
	bool ready = link->connected && link->peerMode == (uint8_t) GBA_SIO_MULTI;
	uint16_t v = sio->siocnt;
	/* Master/slave and id follow the link: with no peer the GBA is alone
	 * (slave bit set, as mGBA reports for a lone console); the server turns
	 * into the master once a client is connected. */
	v = GBASIOMultiplayerSetSlave(v, !link->isServer || !link->connected);
	v = GBASIOMultiplayerSetId(v, link->isServer ? 0 : 1);
	v = GBASIOMultiplayerSetReady(v, ready);
	sio->siocnt = v;
	sio->rcnt = GBASIORegisterRCNTSetSd(sio->rcnt, ready);
}

/* ------------------------------------------------------------------------ */
/* Transport                                                                 */
/* ------------------------------------------------------------------------ */

static void _linkHandleFrame(struct GBALinkDriver* link, const unsigned char* f) {
	uint8_t type = f[0];
	uint16_t seq = _get16(f + 1);
	uint8_t kind = f[3];
	uint8_t flags = f[4];
	uint8_t mode = f[5];
	uint32_t data = _get32(f + 8);
	struct GBASIO* sio = link->d.p;

	switch (type) {
	case GBALINK_FRAME_REQUEST:
		link->peerMode = mode;
		if (link->isServer) {
			break;
		}
		_linkSlaveHandleRequest(link, seq, kind, flags, data);
		break;
	case GBALINK_FRAME_RESPONSE:
		link->peerMode = mode;
		if (link->pending && seq == link->pendingSeq && kind == link->pendingKind) {
			if (link->blocking) {
				link->respGot = true;
				link->respData = data;
				link->respKind = kind;
			} else {
				_linkCompleteMaster(link, true, data);
			}
		}
		break;
	case GBALINK_FRAME_HELLO:
		link->peerMode = mode;
		_linkSendFrame(link, GBALINK_FRAME_HELLO_ACK, 0, 0, 0, sio ? (uint8_t) sio->mode : 0, 0);
		break;
	case GBALINK_FRAME_HELLO_ACK:
		link->peerMode = mode;
		break;
	default:
		break;
	}
}

static void _linkPump(struct GBALinkDriver* link, uint64_t nowMs) {
	if (link->sockfd < 0 || link->inPump) {
		return;
	}
	link->inPump = true;
	unsigned char buf[LINK_RECV_BUF_SIZE];
	int iter;
	for (iter = 0; iter < 32; ++iter) {
		struct sockaddr_in from;
		memset(&from, 0, sizeof(from));
#ifdef _WIN32
		int flen = (int) sizeof(from);
		int n = recvfrom((SOCKET) (uintptr_t) link->sockfd, (char*) buf, (int) sizeof(buf), 0,
		                 (struct sockaddr*) &from, &flen);
#else
		socklen_t flen = (socklen_t) sizeof(from);
		long n = recvfrom(link->sockfd, buf, sizeof(buf), 0, (struct sockaddr*) &from, &flen);
#endif
		if (n < 0) {
			int e = _linkLastError();
			if (_linkInterrupted(e)) {
				continue;
			}
			if (_linkWouldBlock(e)) {
				break;
			}
#ifdef _WIN32
			if (e == WSAECONNRESET || e == WSAEMSGSIZE) {
				continue;
			}
#else
			if (e == ECONNREFUSED || e == EMSGSIZE) {
				continue;
			}
#endif
			char err[48];
			_linkErrText(e, err, sizeof(err));
			_linkLogErr(link, nowMs, "Error reading from socket: %s", err);
			break;
		}
		if (n < 4) {
			continue;
		}
		uint8_t type = buf[0];
		/* RFU ACK frames are only LINK_RFU_HEADER (8) bytes long, shorter
		 * than the 12-byte cable frames: do not filter them out here. */
		bool rfuData = (type == LINK_FRAME_RFU_DATA && n >= LINK_RFU_HEADER);
		bool rfuAck = (type == LINK_FRAME_RFU_ACK && n >= 4);
		bool cable = (type >= GBALINK_FRAME_REQUEST && type <= GBALINK_FRAME_HELLO_ACK && n == LINK_FRAME_SIZE);
		if (!rfuData && !rfuAck && !cable) {
			continue;
		}
		uint32_t sip = from.sin_addr.s_addr;
		uint16_t sport = ntohs(from.sin_port);
		if (!link->isServer) {
			if (!link->peerSet || sip != link->peerIp || sport != link->peerPort) {
				continue;
			}
		} else if (!link->peerSet) {
			/* The client introduces itself with a HELLO. */
			if (type != GBALINK_FRAME_HELLO) {
				continue;
			}
			link->peerIp = sip;
			link->peerPort = sport;
			link->peerSet = true;
			link->connected = false;
			_linkResetSession(link);
			if (link->rfu) {
				GBARfuPeerLost();
				_rfuTransportReset(link);
			}
			_linkMarkConnected(link);
		} else if (sip != link->peerIp || sport != link->peerPort) {
			/* A restarted client comes from a fresh port and says HELLO first. */
			if (type != GBALINK_FRAME_HELLO) {
				continue;
			}
			link->peerIp = sip;
			link->peerPort = sport;
			link->connected = false;
			_linkResetSession(link);
			if (link->rfu) {
				GBARfuPeerLost();
				_rfuTransportReset(link);
			}
			_linkMarkConnected(link);
		}
		link->rxFrames++;
		link->lastPeerRxMs = nowMs;
		if (!link->connected) {
			_linkMarkConnected(link);
		}
		if (rfuData) {
			_rfuHandleData(link, buf, (size_t) n);
		} else if (rfuAck) {
			_rfuHandleAck(link, _get16(buf + 2), _get16(buf + 4));
		} else {
			_linkHandleFrame(link, buf);
		}
	}
	link->inPump = false;
}

static void _linkTick(struct GBALinkDriver* link, uint64_t nowMs, uint64_t nowUs) {
	struct GBASIO* sio = link->d.p;
	if (link->sockfd < 0) {
		return;
	}
	if (link->connected && nowMs > link->lastPeerRxMs && nowMs - link->lastPeerRxMs > LINK_PEER_TIMEOUT_MS) {
		_linkLosePeer(link, "peer timed out");
	}
	if (link->pending && !link->blocking) {
		if (!link->connected) {
			_linkCompleteMaster(link, false, 0);
		} else if (nowUs >= link->reqDeadlineUs) {
			_linkCompleteMaster(link, false, 0);
		} else if (nowUs >= link->nextReqRetryUs) {
			_linkSendFrame(link, GBALINK_FRAME_REQUEST, link->pendingSeq, link->pendingKind, link->pendingFlags,
			               sio ? (uint8_t) sio->mode : (uint8_t) _linkKindMode(link->pendingKind), link->pendingOut);
			link->retries++;
			link->nextReqRetryUs = nowUs + LINK_RETRY_US;
		}
	}
	if (link->peerSet && nowMs >= link->nextHelloMs) {
		link->nextHelloMs = nowMs + (link->connected ? LINK_HELLO_CONN_MS : LINK_HELLO_IDLE_MS);
		_linkSendFrame(link, GBALINK_FRAME_HELLO, 0, 0, 0, sio ? (uint8_t) sio->mode : 0, 0);
	}
	if (link->connected && (link->lastStatsMs == 0 || nowMs - link->lastStatsMs >= LINK_STATS_INTERVAL_MS)) {
		link->lastStatsMs = nowMs;
		mLOG(GBA_SIO, INFO, "GameLink stats: tx=%llu rx=%llu master=%llu slave=%llu req=%llu resp=%llu timeouts=%llu retx=%llu drops=%llu",
		     (unsigned long long) (link->txFrames * LINK_FRAME_SIZE),
		     (unsigned long long) (link->rxFrames * LINK_FRAME_SIZE),
		     (unsigned long long) link->masterTransfers, (unsigned long long) link->slaveTransfers,
		     (unsigned long long) link->reqSent, (unsigned long long) link->respRecv,
		     (unsigned long long) link->timeouts, (unsigned long long) link->retries,
		     (unsigned long long) link->drops);
	}
}

static void _linkPollEvent(struct mTiming* timing, void* context, uint32_t cyclesLate) {
	UNUSED(cyclesLate);
	struct GBALinkDriver* link = (struct GBALinkDriver*) context;
	if (!link->active) {
		return;
	}
	if (link->gba) {
		mTimingSchedule(timing, &link->pollEvent, LINK_POLL_CYCLES);
	}
	uint64_t nowUs = _linkNowUs();
	uint64_t nowMs = nowUs / 1000;
	_linkPump(link, nowMs);
	_linkTick(link, nowMs, nowUs);
	if (link->rfu && link->gba) {
		if (GBARfuUpdate(LINK_POLL_CYCLES)) {
			GBARaiseIRQ(link->gba, GBA_IRQ_SIO, 0);
		}
		_rfuTransportTick(link, _linkNowUs());
	}
	_linkSlaveCheckQueue(link);
	_linkUpdateReady(link);
}

void GBALinkService(struct GBALinkDriver* link) {
	if (!link->active) {
		return;
	}
	uint64_t nowUs = _linkNowUs();
	uint64_t nowMs = nowUs / 1000;
	if (link->sockfd < 0) {
		if (link->nextOpenAttemptMs && nowMs < link->nextOpenAttemptMs) {
			return;
		}
		if (!_linkOpenSocket(link, nowMs)) {
			link->nextOpenAttemptMs = nowMs + LINK_OPEN_RETRY_MS;
			return;
		}
	}
	_linkPump(link, nowMs);
	_linkTick(link, nowMs, nowUs);
	if (link->rfu) {
		GBARfuFrameUpdate();
		_rfuTransportTick(link, nowUs);
	}
	_linkSlaveCheckQueue(link);
	_linkUpdateReady(link);
}

/* ------------------------------------------------------------------------ */
/* GBASIODriver callbacks                                                    */
/* ------------------------------------------------------------------------ */

static bool _linkInit(struct GBASIODriver* d) {
	struct GBALinkDriver* link = (struct GBALinkDriver*) d;
	struct GBASIO* sio = d->p;
	link->gba = sio ? sio->p : NULL;
	link->pollEvent.context = link;
	link->pollEvent.callback = _linkPollEvent;
	link->pollEvent.name = "GBA Link Poll";
	link->pollEvent.priority = 0x80;
	if (link->rfu) {
		GBARfuSetTransport(link, _rfuQueuePacket, _rfuPollThunk);
		GBARfuReset();
	}
	if (link->gba) {
		mTimingSchedule(&link->gba->timing, &link->pollEvent, LINK_POLL_CYCLES);
	}
	return true;
}

static void _linkDeinit(struct GBASIODriver* d) {
	struct GBALinkDriver* link = (struct GBALinkDriver*) d;
	if (link->gba) {
		mTimingDeschedule(&link->gba->timing, &link->pollEvent);
	}
	if (link->active) {
		mLOG(GBA_SIO, INFO, "Stopping GameLink network");
	}
	if (link->sockfd >= 0) {
		_linkCloseSocket(link->sockfd);
		link->sockfd = -1;
	}
	link->active = false;
	link->connected = false;
	link->peerSet = false;
	if (link->rfu) {
		GBARfuSetTransport(NULL, NULL, NULL);
	}
	if (g_link == link) {
		g_link = NULL;
	}
}

static void _linkReset(struct GBASIODriver* d) {
	struct GBALinkDriver* link = (struct GBALinkDriver*) d;
	_linkResetSession(link);
	link->resultKind = 0;
	link->rfuPending = false;
	if (link->rfu) {
		GBARfuReset();
	}
	if (link->active && link->gba) {
		mTimingDeschedule(&link->gba->timing, &link->pollEvent);
		mTimingSchedule(&link->gba->timing, &link->pollEvent, LINK_POLL_CYCLES);
	}
}

static uint32_t _linkDriverId(const struct GBASIODriver* d) {
	UNUSED(d);
	return 0x4B4E4C47; /* "GLNK" */
}

static void _linkSetMode(struct GBASIODriver* d, enum GBASIOMode mode) {
	struct GBALinkDriver* link = (struct GBALinkDriver*) d;
	UNUSED(mode);
	/* Let the peer know about the new serial mode right away (it is what
	 * drives the Ready bit on the other side). */
	link->nextHelloMs = 0;
}

static bool _linkHandlesMode(struct GBASIODriver* d, enum GBASIOMode mode) {
	struct GBALinkDriver* link = (struct GBALinkDriver*) d;
	/* MULTI is the cable link protocol. NORMAL 32-bit is only handled to
	 * emulate the Wireless Adapter (RFU) serial protocol; without the RFU
	 * those transfers stay local (the Gen 3 Pokémon ID probe). */
	if (mode == GBA_SIO_MULTI) {
		return true;
	}
	return link->rfu && mode == GBA_SIO_NORMAL_32;
}

static int _linkConnectedDevices(struct GBASIODriver* d) {
	struct GBALinkDriver* link = (struct GBALinkDriver*) d;
	return link->connected ? 1 : 0;
}

static int _linkDeviceId(struct GBASIODriver* d) {
	struct GBALinkDriver* link = (struct GBALinkDriver*) d;
	return link->isServer ? 0 : 1;
}

static uint16_t _linkWriteRCNT(struct GBASIODriver* d, uint16_t value) {
	struct GBALinkDriver* link = (struct GBALinkDriver*) d;
	struct GBASIO* sio = d->p;
	if (link->rfu && sio && sio->mode == GBA_SIO_GPIO) {
		/* AgbRFU_SoftReset(): driving SD high (RCNT bit 5 = output, SD
		 * data bit 1) while it was low pulses the adapter reset line. */
		if ((value & 0x0020) && !(sio->rcnt & 0x0002)) {
			GBARfuReset();
			link->rfuPending = false;
			link->rfuResets++;
			mLOG(GBA_SIO, INFO, "Wireless Adapter (RFU): reset pulse #%u", (unsigned) link->rfuResets);
		}
	}
	return value;
}

static uint16_t _linkWriteSIOCNT(struct GBASIODriver* d, uint16_t value) {
	struct GBALinkDriver* link = (struct GBALinkDriver*) d;
	struct GBASIO* sio = d->p;
	if (!sio) {
		return value;
	}
	if (sio->mode == GBA_SIO_MULTI) {
		bool ready = link->connected && link->peerMode == (uint8_t) GBA_SIO_MULTI;
		value = GBASIOMultiplayerSetSlave(value, !link->isServer || !link->connected);
		value = GBASIOMultiplayerSetId(value, link->isServer ? 0 : 1);
		value = GBASIOMultiplayerSetReady(value, ready);
		return value;
	}
	if (link->rfu && sio->mode == GBA_SIO_NORMAL_32 && link->gba) {
		uint16_t oldval = sio->siocnt;
		uint16_t newval = value;
		/* RFU SI/SO handshake as seen by the STWI serial code. */
		if (newval & 0x0001) {
			/* GBA clock master: raising SO clears SI (device ack). */
			if ((newval & 0x0008) && !(oldval & 0x0008)) {
				newval &= (uint16_t) ~0x0004;
			}
		} else {
			/* GBA clock slave: raising SO sets SI, lowering SO clears it. */
			if ((newval & 0x0008) && !(oldval & 0x0008)) {
				newval |= 0x0004;
			}
			if (!(newval & 0x0008) && (oldval & 0x0008)) {
				newval &= (uint16_t) ~0x0004;
			}
		}
		/* Start of an internal-clock transfer: exchange the 32-bit word with
		 * the RFU state machine and complete after the serial transfer time. */
		/* Like the original STWI hardware path, starting a transfer needs the
		 * start bit set, the GBA as clock master and no transfer in flight.
		 * The game often raises the start bit first (slave clock) and only then
		 * switches to the internal clock, so this must not be edge-triggered. */
		if ((newval & 0x0080) && (newval & 0x0001) && !link->rfuPending) {
			struct GBA* gba = link->gba;
			uint32_t in = (uint32_t) gba->memory.io[GBA_REG(SIODATA32_LO)] |
			              ((uint32_t) gba->memory.io[GBA_REG(SIODATA32_HI)] << 16);
			uint32_t out = GBARfuTransfer(in);
			int32_t cycles = GBASIOTransferCycles(GBA_SIO_NORMAL_32, newval, 1);
			if (cycles <= 0) {
				cycles = 2048;
			}
			link->rfuResult = out;
			link->rfuPending = true;
			link->rfuTransfers++;
			if (link->rfuTransfers <= 16) {
				mLOG(GBA_SIO, INFO, "Wireless Adapter (RFU): word %u %08X -> %08X",
				     (unsigned) link->rfuTransfers, (unsigned) in, (unsigned) out);
			}
			mTimingDeschedule(&gba->timing, &sio->completeEvent);
			mTimingSchedule(&gba->timing, &sio->completeEvent, cycles);
		}
		return newval;
	}
	return value;
}

static bool _linkStart(struct GBASIODriver* d) {
	struct GBALinkDriver* link = (struct GBALinkDriver*) d;
	struct GBASIO* sio = d->p;
	struct GBA* gba = link->gba;
	if (!link->active || !gba) {
		return true;
	}
	uint8_t kind;
	switch (sio->mode) {
	case GBA_SIO_MULTI:
		kind = GBALINK_KIND_MULTI;
		break;
	case GBA_SIO_NORMAL_32:
		/* Wireless Adapter transfers are driven from _linkWriteSIOCNT. */
		return !link->rfu;
	case GBA_SIO_NORMAL_8:
	case GBA_SIO_UART:
	case GBA_SIO_JOYBUS:
	case GBA_SIO_GPIO:
	default:
		/* Not linked over the network: let the core complete the transfer
		 * locally with its dummy driver. */
		return true;
	}
	if (!link->isServer) {
		/* The client is the slave: its transfers are clocked by the master. */
		return false;
	}

	uint32_t out = _linkReadOut(link, kind);
	if (link->pending) {
		/* A new transfer started before the previous one completed: do not
		 * keep the old one around. */
		_linkCompleteMaster(link, false, 0);
	}
	link->masterTransfers++;
	link->multiResult[0] = (uint16_t) out;
	link->multiResult[1] = 0xFFFF;
	link->multiResult[2] = 0xFFFF;
	link->multiResult[3] = 0xFFFF;
	link->normalResult = _linkNoSlaveData(kind);
	link->resultKind = kind;
	if (!link->connected) {
		/* No peer: the core schedules the completion and finishMultiplayer
		 * reports the lone GBA (own data + three 0xFFFF slots). */
		return true;
	}

	/* Synchronous exchange: the GBA cable protocol needs the burst to finish
	 * inside the emulated frame (see the comment in libretro-link.h), so the
	 * guest waits here for the RESPONSE while the poll event keeps the link
	 * alive. */
	uint16_t seq = _linkNewSeq(link);
	uint64_t startUs = _linkNowUs();
	uint8_t flags = (kind == GBALINK_KIND_MULTI) ? (uint8_t) (sio->siocnt & 3) : 0;
	bool gotPeer = false;
	uint32_t peerData = 0;
	link->pending = true;
	link->blocking = true;
	link->respGot = false;
	link->pendingSeq = seq;
	link->pendingKind = kind;
	link->pendingOut = out;
	link->pendingFlags = flags;
	link->pendingStartUs = startUs;
	link->reqDeadlineUs = startUs + (uint64_t) LINK_REQ_DEADLINE_MS * 1000;
	link->nextReqRetryUs = startUs + LINK_RETRY_US;
	link->reqSent++;
	_linkSendFrame(link, GBALINK_FRAME_REQUEST, seq, kind, flags, (uint8_t) sio->mode, out);
	for (;;) {
		uint64_t nowUs = _linkNowUs();
		if (link->respGot) {
			gotPeer = true;
			peerData = link->respData;
			break;
		}
		if (!link->connected || link->sockfd < 0) {
			break;
		}
		if (nowUs >= link->nextReqRetryUs) {
			_linkSendFrame(link, GBALINK_FRAME_REQUEST, seq, kind, flags, (uint8_t) sio->mode, out);
			link->retries++;
			link->nextReqRetryUs = nowUs + LINK_RETRY_US;
		}
		if (nowUs >= link->reqDeadlineUs) {
			break;
		}
		_linkPump(link, nowUs / 1000);
		_linkTick(link, nowUs / 1000, nowUs);
		if (link->respGot) {
			continue;
		}
		_linkSleepMs(1);
	}
	link->pending = false;
	link->blocking = false;
	link->respGot = false;
	uint64_t elapsedMs = (_linkNowUs() - startUs) / 1000;
	if (gotPeer) {
		link->respRecv++;
	} else {
		link->timeouts++;
	}
	if (link->masterTransfers <= LINK_MAX_TRANSFER_LOG || (link->masterTransfers % 200) == 0 || !gotPeer) {
		mLOG(GBA_SIO, INFO, "GameLink master xfer seq=%u kind=%u out=%08X -> %08X%s (%llums) @%llums",
		     (unsigned) seq, (unsigned) kind, (unsigned) out, (unsigned) (gotPeer ? peerData : _linkNoSlaveData(kind)),
		     gotPeer ? "" : " (timeout, no slave)", (unsigned long long) elapsedMs,
		     (unsigned long long) (_linkNowMs() % 100000));
	}
	if (kind == GBALINK_KIND_MULTI) {
		link->multiResult[0] = (uint16_t) out;
		link->multiResult[1] = gotPeer ? (uint16_t) peerData : 0xFFFF;
		link->multiResult[2] = 0xFFFF;
		link->multiResult[3] = 0xFFFF;
	} else {
		link->normalResult = gotPeer ? peerData : _linkNoSlaveData(kind);
	}
	link->resultKind = kind;
	return true;
}

static void _linkFinishMultiplayer(struct GBASIODriver* d, uint16_t data[4]) {
	struct GBALinkDriver* link = (struct GBALinkDriver*) d;
	if (link->resultKind == GBALINK_KIND_MULTI) {
		memcpy(data, link->multiResult, sizeof(link->multiResult));
	} else {
		data[0] = data[1] = data[2] = data[3] = 0xFFFF;
	}
}

static uint8_t _linkFinishNormal8(struct GBASIODriver* d) {
	struct GBALinkDriver* link = (struct GBALinkDriver*) d;
	if (link->resultKind == GBALINK_KIND_NORMAL8) {
		return (uint8_t) link->normalResult;
	}
	return 0xFF;
}

static uint32_t _linkFinishNormal32(struct GBASIODriver* d) {
	struct GBALinkDriver* link = (struct GBALinkDriver*) d;
	if (link->rfuPending) {
		struct GBASIO* sio = d->p;
		if (sio) {
			/* The adapter signals "busy/ready" on SI after answering. */
			sio->siocnt |= 0x0004;
		}
		link->rfuPending = false;
		return link->rfuResult;
	}
	if (link->resultKind == GBALINK_KIND_NORMAL32) {
		return link->normalResult;
	}
	return 0xFFFFFFFF;
}

uint16_t GBARfuGetSIOCNT(void) {
	if (!g_link || !g_link->d.p) {
		return 0;
	}
	return g_link->d.p->siocnt;
}

bool GBARfuPushWord(uint32_t word) {
	if (!g_link || !g_link->d.p || !g_link->gba) {
		return false;
	}
	struct GBASIO* sio = g_link->d.p;
	struct GBA* gba = g_link->gba;
	gba->memory.io[GBA_REG(SIODATA32_LO)] = (uint16_t) (word & 0xFFFF);
	gba->memory.io[GBA_REG(SIODATA32_HI)] = (uint16_t) (word >> 16);
	sio->siocnt &= (uint16_t) ~0x0080;
	g_link->rfuPushes++;
	if (g_link->rfuPushes <= 12) {
		mLOG(GBA_SIO, INFO, "Wireless Adapter (RFU): push %u word=%08X", (unsigned) g_link->rfuPushes, (unsigned) word);
	}
	return (sio->siocnt & 0x4000) != 0;
}

bool GBALinkStart(struct GBALinkDriver* link, struct GBA* gba, enum GBALinkMode mode, int port, const char* host) {
	if (!gba || mode == GBALINK_OFF) {
		return false;
	}
	memset(link, 0, sizeof(*link));
	link->d.init = _linkInit;
	link->d.deinit = _linkDeinit;
	link->d.reset = _linkReset;
	link->d.driverId = _linkDriverId;
	link->d.setMode = _linkSetMode;
	link->d.handlesMode = _linkHandlesMode;
	link->d.connectedDevices = _linkConnectedDevices;
	link->d.deviceId = _linkDeviceId;
	link->d.writeSIOCNT = _linkWriteSIOCNT;
	link->d.writeRCNT = _linkWriteRCNT;
	link->d.start = _linkStart;
	link->d.finishMultiplayer = _linkFinishMultiplayer;
	link->d.finishNormal8 = _linkFinishNormal8;
	link->d.finishNormal32 = _linkFinishNormal32;
	link->gba = gba;
	link->rfu = true;
	g_link = link;
	link->isServer = mode == GBALINK_SERVER;
	link->port = port;
	snprintf(link->host, sizeof(link->host), "%s", host ? host : "");
	link->sockfd = -1;
	link->active = true;
	link->sendSeq = 0;
	if (link->isServer) {
		mLOG(GBA_SIO, INFO, "Starting GameLink network server on %s:%d", link->host, link->port);
	}
	GBASIOSetDriver(&gba->sio, &link->d);
	uint64_t now = _linkNowMs();
	if (!_linkOpenSocket(link, now)) {
		link->nextOpenAttemptMs = now + LINK_OPEN_RETRY_MS;
	}
	return true;
}

void GBALinkStop(struct GBALinkDriver* link) {
	if (!link->active || !link->gba) {
		return;
	}
	/* Calls _linkDeinit through GBASIOSetDriver. */
	GBASIOSetDriver(&link->gba->sio, NULL);
}
