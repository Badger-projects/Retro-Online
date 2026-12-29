#include "net_serial.h"
#include "libretro.h"
#include "gambatte_log.h"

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

#include <chrono>
#include <string>

namespace {

const unsigned char kFrameRequest  = 1;
const unsigned char kFrameResponse = 2;
const unsigned char kFrameCommit   = 3;  // master confirms a RESPONSE: slave may commit
const unsigned char kFrameAck      = 4;  // slave confirms a COMMIT
const unsigned char kFrameHello    = 5;  // keepalive / peer discovery
const unsigned char kFrameHelloAck = 6;
const uint8_t kFlagFast = 0x01;  // REQUEST: fast CGB clock (SC bit 1)

// Datagram link timing. A phone hotspot loses the odd packet; TCP would spend
// its retransmission backoff (200 ms, 400 ms, 800 ms, 1.6 s ...) stalling every
// later byte behind it, which is longer than the link timeouts the game counts
// in frames. Here each end repeats its last frame every kRetryMs until the
// peer acknowledges it, so a lost datagram costs tens of milliseconds.
const uint64_t kRetryMs            = 50;
const uint64_t kRetryUs            = kRetryMs * 1000;
const uint64_t kHelloIdleMs        = 300;   // client looking for the server
const uint64_t kHelloConnMs        = 400;   // established link keepalive
const uint64_t kPeerTimeoutMs      = 4000;  // silence before the link is declared lost
const uint64_t kReqDeadlineConnMs  = 4000;  // master gives up on a REQUEST
const uint64_t kReqDeadlineIdleMs  = 1200;  // ... while no peer is associated yet
// The master sends COMMIT(seq) just before its next REQUEST may hit the wire;
// UDP can reorder them. When a newer REQUEST is queued behind a responded but
// unconfirmed head, give the COMMIT this long to show up before dropping it.
const uint64_t kCommitGraceMs      = 200;
const uint64_t kCommitGraceUs      = kCommitGraceMs * 1000;
const uint64_t kErrLogIntervalMs   = 3000;
const uint64_t kStatsIntervalMs    = 3000;
const uint64_t kOpenRetryMs        = 500;
// Crystal's WaitForLinkedFriend loop arms the slave (SC=0x80) and, a few
// instructions later, clocks SC=0x81 itself in the same iteration. That later
// clock replaces the armed transfer, so the byte its ISR sees is what send()
// returns. When our armed side has just committed a byte from the peer (which
// makes us the slave), send() must hand that same byte back.
const uint64_t kArmedEchoWindowMs  = 500;
const uint64_t kCheckPumpIntervalUs = 250;
const unsigned kCheckClockGate     = 3;

uint64_t now_us()
{
	using namespace std::chrono;
	return static_cast<uint64_t>(
			duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count());
}

uint64_t now_ms()
{
	return now_us() / 1000;
}

void sleep_ms(unsigned ms)
{
#ifdef _WIN32
	Sleep(ms);
#else
	struct timespec ts;
	ts.tv_sec = static_cast<time_t>(ms / 1000);
	ts.tv_nsec = static_cast<long>(ms % 1000) * 1000000L;
	nanosleep(&ts, 0);
#endif
}

void set_nonblocking(int fd, bool on)
{
#ifdef _WIN32
	u_long v = on ? 1 : 0;
	ioctlsocket(static_cast<SOCKET>(static_cast<uintptr_t>(fd)), FIONBIO, &v);
#else
	int v = on ? 1 : 0;
	ioctl(fd, FIONBIO, &v);
#endif
}

void close_socket(int fd)
{
	if (fd < 0)
		return;
#ifdef _WIN32
	closesocket(static_cast<SOCKET>(static_cast<uintptr_t>(fd)));
#else
	close(fd);
#endif
}

int lastErrorCode()
{
#ifdef _WIN32
	return WSAGetLastError();
#else
	return errno;
#endif
}

bool isWouldBlock(int e)
{
#ifdef _WIN32
	return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS || e == WSAEALREADY ||
	       e == WSAENOBUFS || e == WSAETIMEDOUT;
#else
	return e == EAGAIN || e == EWOULDBLOCK || e == EINPROGRESS || e == EALREADY ||
	       e == ENOBUFS;
#endif
}

bool isInterrupted(int e)
{
#ifdef _WIN32
	return e == WSAEINTR;
#else
	return e == EINTR;
#endif
}

std::string sockErrText(int e)
{
#ifdef _WIN32
	char buf[32];
	snprintf(buf, sizeof(buf), "WSA error %d", e);
	return std::string(buf);
#else
	return std::string(strerror(e));
#endif
}

std::string ipToString(uint32_t ip)
{
	struct in_addr a;
	a.s_addr = ip;
	char buf[32];
	buf[0] = '\0';
	const char* s = inet_ntoa(a);
	if (s)
		snprintf(buf, sizeof(buf), "%s", s);
	return std::string(buf);
}

}  // namespace

NetSerial::NetSerial()
: is_stopped_(true)
, is_server_(false)
, port_(56400)
, hostname_()
, sockfd_(-1)
, peerIp_(0)
, peerPort_(0)
, peerSet_(false)
, connected_(false)
, connectStartMs_(0)
, nextOpenAttemptMs_(0)
, lastPeerRxMs_(0)
, lastConnectErrLogMs_(0)
, lastRxErrLogMs_(0)
, connectedAtMs_(0)
, lastStatsMs_(0)
, nextHelloMs_(0)
, pending_(false)
, respGot_(false)
, pendingSeq_(0)
, pendingFlags_(0)
, pendingData_(0)
, respData_(0)
, respFlags_(0)
, reqStartUs_(0)
, nextReqRetryUs_(0)
, pendingDeadlineUs_(0)
, commitPending_(false)
, commitSeq_(0)
, nextCommitUs_(0)
, reqHead_(0)
, reqCount_(0)
, lastConsumedValid_(false)
, lastConsumedSeq_(0)
, lastAckedValid_(false)
, lastAckedSeq_(0)
, sendSeq_(0)
, lastCheckPumpUs_(0)
, checksUntilClock_(0)
, bytesTx_(0)
, bytesRx_(0)
, reqSent_(0)
, respRecv_(0)
, reqConsumed_(0)
, respSent_(0)
, timeouts_(0)
, drops_(0)
, pumps_(0)
, maxWaitMs_(0)
, sendCount_(0)
, lastRxAnyMs_(0)
, lastCheckCommitMs_(0)
, lastCheckCommitIn_(0)
, commits_(0)
, provisional_(0)
, superseded_(0)
, retries_(0)
, commitsSent_(0)
, acksSent_(0)
{
}

NetSerial::~NetSerial()
{
	stop();
}

bool NetSerial::start(bool is_server, int port, const std::string& hostname)
{
	stop();

	gambatte_log(RETRO_LOG_INFO, "Starting GameLink network %s on %s:%d\n",
			is_server ? "server" : "client", hostname.c_str(), port);
	is_server_ = is_server;
	port_ = port;
	hostname_ = hostname;
	is_stopped_ = false;
	sockfd_ = -1;
	peerIp_ = 0;
	peerPort_ = 0;
	peerSet_ = false;
	connected_ = false;
	connectStartMs_ = 0;
	nextOpenAttemptMs_ = 0;
	lastPeerRxMs_ = 0;
	lastConnectErrLogMs_ = 0;
	lastRxErrLogMs_ = 0;
	connectedAtMs_ = 0;
	lastStatsMs_ = 0;
	nextHelloMs_ = 0;
	bytesTx_ = bytesRx_ = 0;
	reqSent_ = respRecv_ = reqConsumed_ = respSent_ = 0;
	timeouts_ = drops_ = pumps_ = maxWaitMs_ = sendCount_ = 0;
	commits_ = provisional_ = superseded_ = 0;
	retries_ = commitsSent_ = acksSent_ = 0;
	lastRxAnyMs_ = 0;
	resetProtocol();

	uint64_t now = now_ms();
	if (!openSocket(now)) {
		nextOpenAttemptMs_ = now + kOpenRetryMs;
		return false;
	}
	connectStartMs_ = now;
	return connected_;
}

void NetSerial::stop()
{
	if (is_stopped_)
		return;
	gambatte_log(RETRO_LOG_INFO, "Stopping GameLink network\n");
	is_stopped_ = true;
	if (sockfd_ >= 0) {
		close_socket(sockfd_);
		sockfd_ = -1;
	}
	connected_ = false;
	peerSet_ = false;
	resetProtocol();
}

bool NetSerial::openSocket(uint64_t nowMs)
{
	int fd = static_cast<int>(socket(AF_INET, SOCK_DGRAM, 0));
	if (fd < 0) {
		logErrThrottled(nowMs, "Error opening socket: %s\n",
				sockErrText(lastErrorCode()).c_str());
		return false;
	}
	set_nonblocking(fd, true);
#ifdef _WIN32
	// Do not surface ICMP port-unreachable as a read error: the peer console
	// may simply not be running the app yet while the client looks for it.
	BOOL off = FALSE;
	DWORD bytes = 0;
	WSAIoctl(static_cast<SOCKET>(static_cast<uintptr_t>(fd)), SIO_UDP_CONNRESET,
			&off, sizeof(off), 0, 0, &bytes, 0, 0);
#endif

	struct sockaddr_in addr;
	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_port = htons(static_cast<uint16_t>(is_server_ ? port_ : 0));
	addr.sin_addr.s_addr = htonl(INADDR_ANY);

#ifdef _WIN32
	int rc = bind(static_cast<SOCKET>(static_cast<uintptr_t>(fd)),
			reinterpret_cast<struct sockaddr*>(&addr), static_cast<int>(sizeof(addr)));
#else
	int rc = bind(fd, reinterpret_cast<struct sockaddr*>(&addr),
			static_cast<socklen_t>(sizeof(addr)));
#endif
	if (rc < 0) {
		int e = lastErrorCode();
		logErrThrottled(nowMs, is_server_ ? "Error on binding: %s\n" : "Error opening socket: %s\n",
				sockErrText(e).c_str());
		close_socket(fd);
		return false;
	}

	sockfd_ = fd;
	if (is_server_) {
		gambatte_log(RETRO_LOG_INFO, "GameLink network server started! (port %d)\n", port_);
	} else if (!resolveHost(nowMs)) {
		close_socket(fd);
		sockfd_ = -1;
		return false;
	}
	nextHelloMs_ = 0;
	return true;
}

bool NetSerial::resolveHost(uint64_t nowMs)
{
	if (hostname_.empty()) {
		logErrThrottled(nowMs, "Error connecting to server: no server address configured\n");
		return false;
	}

	unsigned long in = inet_addr(hostname_.c_str());
	uint32_t ip = 0;
	if (in != INADDR_NONE) {
		ip = static_cast<uint32_t>(in);
	} else {
		struct hostent* h = gethostbyname(hostname_.c_str());
		if (h == 0) {
			logErrThrottled(nowMs, "Error connecting to server: no such host: %s\n",
					hostname_.c_str());
			return false;
		}
		memcpy(&ip, h->h_addr, sizeof(ip));
	}
	peerIp_ = ip;
	peerPort_ = static_cast<uint16_t>(port_);
	peerSet_ = true;
	return true;
}

void NetSerial::logErrThrottled(uint64_t nowMs, const char* format, ...)
{
	if (lastConnectErrLogMs_ != 0 && nowMs - lastConnectErrLogMs_ < kErrLogIntervalMs)
		return;
	lastConnectErrLogMs_ = nowMs;
	char buf[256];
	va_list ap;
	va_start(ap, format);
	vsnprintf(buf, sizeof(buf), format, ap);
	va_end(ap);
	gambatte_log(RETRO_LOG_ERROR, "%s", buf);
}

void NetSerial::markConnected()
{
	uint64_t now = now_ms();
	connected_ = true;
	connectedAtMs_ = now;
	lastPeerRxMs_ = now;
	if (is_server_)
		gambatte_log(RETRO_LOG_INFO,
				"GameLink network server connected to client! (%s:%u)\n",
				ipToString(peerIp_).c_str(), static_cast<unsigned>(peerPort_));
	else
		gambatte_log(RETRO_LOG_INFO,
				"GameLink network client connected to server! (%s:%d)\n",
				ipToString(peerIp_).c_str(), static_cast<int>(peerPort_));
}

void NetSerial::losePeer(const char* reason)
{
	if (!connected_)
		return;
	gambatte_log(RETRO_LOG_ERROR, "Error reading from socket: %s\n", reason);
	gambatte_log(RETRO_LOG_INFO,
			"GameLink link closed: tx=%lluB rx=%lluB req_sent=%llu resp_recv=%llu req_consumed=%llu resp_sent=%llu timeouts=%llu drops=%llu\n",
			static_cast<unsigned long long>(bytesTx_),
			static_cast<unsigned long long>(bytesRx_),
			static_cast<unsigned long long>(reqSent_),
			static_cast<unsigned long long>(respRecv_),
			static_cast<unsigned long long>(reqConsumed_),
			static_cast<unsigned long long>(respSent_),
			static_cast<unsigned long long>(timeouts_),
			static_cast<unsigned long long>(drops_));
	connected_ = false;
	if (is_server_)
		peerSet_ = false;
	resetProtocol();
	nextHelloMs_ = 0;
}

void NetSerial::resetProtocol()
{
	reqHead_ = 0;
	reqCount_ = 0;
	// Start away from zero so a delayed copy of a request from before a reset
	// is unlikely to collide with the sequence number of a new request.
	sendSeq_ = static_cast<uint8_t>((now_us() >> 9) ^ (now_us() >> 17) ^ 0x5A);
	pending_ = false;
	respGot_ = false;
	respData_ = 0;
	respFlags_ = 0;
	commitPending_ = false;
	commitSeq_ = 0;
	nextCommitUs_ = 0;
	lastConsumedValid_ = false;
	lastConsumedSeq_ = 0;
	lastAckedValid_ = false;
	lastAckedSeq_ = 0;
	lastCheckPumpUs_ = 0;
	checksUntilClock_ = 0;
	lastCheckCommitMs_ = 0;
	lastCheckCommitIn_ = 0;
}

void NetSerial::sendFrame(uint8_t type, uint8_t seq, uint8_t flags, uint8_t data)
{
	if (sockfd_ < 0 || !peerSet_)
		return;
	struct sockaddr_in to;
	memset(&to, 0, sizeof(to));
	to.sin_family = AF_INET;
	to.sin_port = htons(peerPort_);
	to.sin_addr.s_addr = peerIp_;
	unsigned char buf[4] = { type, seq, flags, data };
#ifdef _WIN32
	long n = static_cast<long>(sendto(static_cast<SOCKET>(static_cast<uintptr_t>(sockfd_)),
			reinterpret_cast<const char*>(buf), 4, 0,
			reinterpret_cast<const struct sockaddr*>(&to), static_cast<int>(sizeof(to))));
#else
	long n = static_cast<long>(sendto(sockfd_, buf, 4, 0,
			reinterpret_cast<const struct sockaddr*>(&to), static_cast<socklen_t>(sizeof(to))));
#endif
	if (n == 4)
		bytesTx_ += 4;
}

void NetSerial::sendCommit()
{
	if (!commitPending_ || !connected_ || sockfd_ < 0)
		return;
	sendFrame(kFrameCommit, commitSeq_, 0, 0);
	commitsSent_++;
	nextCommitUs_ = now_us() + kRetryUs;
}

void NetSerial::pumpRx()
{
	if (sockfd_ < 0)
		return;
	pumps_++;

	unsigned char buf[64];
	for (int iter = 0; iter < 32; iter++) {
		struct sockaddr_in from;
		memset(&from, 0, sizeof(from));
#ifdef _WIN32
		int flen = static_cast<int>(sizeof(from));
		long n = static_cast<long>(recvfrom(static_cast<SOCKET>(static_cast<uintptr_t>(sockfd_)),
				reinterpret_cast<char*>(buf), static_cast<int>(sizeof(buf)), 0,
				reinterpret_cast<struct sockaddr*>(&from), &flen));
#else
		socklen_t flen = static_cast<socklen_t>(sizeof(from));
		long n = static_cast<long>(recvfrom(sockfd_, buf, sizeof(buf), 0,
				reinterpret_cast<struct sockaddr*>(&from), &flen));
#endif
		if (n < 0) {
			int e = lastErrorCode();
			if (isInterrupted(e))
				continue;
			if (isWouldBlock(e))
				return;
#ifdef _WIN32
			if (e == WSAECONNRESET || e == WSAEMSGSIZE)
				continue;
#else
			if (e == ECONNREFUSED || e == EMSGSIZE)
				continue;
#endif
			uint64_t now = now_ms();
			if (lastRxErrLogMs_ == 0 || now - lastRxErrLogMs_ >= kErrLogIntervalMs) {
				lastRxErrLogMs_ = now;
				gambatte_log(RETRO_LOG_ERROR, "Error reading from socket: %s\n",
						sockErrText(e).c_str());
			}
			return;
		}
		if (n != 4)
			continue;
		unsigned char type = buf[0];
		if (type < kFrameRequest || type > kFrameHelloAck)
			continue;

		uint32_t sip = static_cast<uint32_t>(from.sin_addr.s_addr);
		uint16_t sport = static_cast<uint16_t>(ntohs(from.sin_port));
		uint64_t now = now_ms();

		if (!is_server_) {
			// The client only listens to the configured server.
			if (!peerSet_ || sip != peerIp_ || sport != peerPort_)
				continue;
		} else if (!peerSet_) {
			peerIp_ = sip;
			peerPort_ = sport;
			peerSet_ = true;
			connected_ = false;
			resetProtocol();
			markConnected();
		} else if (sip != peerIp_ || sport != peerPort_) {
			// A restarted client comes from a new port and announces itself
			// with HELLO; only that may move the server to a new endpoint.
			if (type != kFrameHello)
				continue;
			peerIp_ = sip;
			peerPort_ = sport;
			connected_ = false;
			resetProtocol();
			markConnected();
		}

		bytesRx_ += 4;
		lastPeerRxMs_ = now;
		lastRxAnyMs_ = now;
		if (!connected_)
			markConnected();
		handleDatagram(buf);
		if (is_stopped_ || sockfd_ < 0)
			return;
	}
}

void NetSerial::handleDatagram(const unsigned char* f)
{
	uint8_t type = f[0];
	uint8_t seq = f[1];
	uint8_t flags = f[2];
	uint8_t data = f[3];

	switch (type) {
	case kFrameRequest: {
		if (reqCount_ > 0 && req_[reqHead_].seq == seq) {
			Request& h = req_[reqHead_];
			if (h.responded || h.committed) {
				// Retransmission of the request we already answered: the
				// master may have lost our RESPONSE, repeat the same byte.
				sendFrame(kFrameResponse, h.seq, 0, h.replyData);
				respSent_++;
			}
			break;
		}
		if (lastConsumedValid_ && seq == lastConsumedSeq_)
			break;   // delayed copy of a request already handed to the game
		bool queued = false;
		for (unsigned i = 0; i < reqCount_; i++) {
			if (req_[(reqHead_ + i) % kReqQueueCap].seq == seq) {
				queued = true;
				break;
			}
		}
		if (!queued)
			pushRequest(seq, flags, data, now_us());
		break;
	}
	case kFrameResponse:
		if (pending_ && seq == pendingSeq_) {
			if (!respGot_) {
				respGot_ = true;
				respData_ = data;
				respFlags_ = flags;
			}
		} else if (commitPending_ && seq == commitSeq_) {
			// The slave is still answering this request: our COMMIT may have
			// been lost, repeat it now.
			nextCommitUs_ = 0;
		}
		break;
	case kFrameCommit:
		if (reqCount_ > 0 && req_[reqHead_].seq == seq) {
			Request& h = req_[reqHead_];
			if (!h.committed) {
				h.committed = 1;
				commits_++;
			}
			lastAckedValid_ = true;
			lastAckedSeq_ = seq;
			sendFrame(kFrameAck, seq, 0, 0);
			acksSent_++;
		} else if (lastAckedValid_ && seq == lastAckedSeq_) {
			sendFrame(kFrameAck, seq, 0, 0);
			acksSent_++;
		}
		break;
	case kFrameAck:
		if (commitPending_ && seq == commitSeq_)
			commitPending_ = false;
		break;
	case kFrameHello:
		sendFrame(kFrameHelloAck, 0, 0, 0);
		break;
	case kFrameHelloAck:
	default:
		break;
	}
}

void NetSerial::tickTimers(uint64_t nowMs)
{
	if (is_stopped_ || sockfd_ < 0)
		return;

	if (connected_ && nowMs > lastPeerRxMs_ && nowMs - lastPeerRxMs_ > kPeerTimeoutMs)
		losePeer("peer timed out");

	if (connected_ && commitPending_ && now_us() >= nextCommitUs_)
		sendCommit();

	if (peerSet_ && nowMs >= nextHelloMs_) {
		nextHelloMs_ = nowMs + (connected_ ? kHelloConnMs : kHelloIdleMs);
		sendFrame(kFrameHello, 0, 0, 0);
	}
}

void NetSerial::service()
{
	if (is_stopped_)
		return;
	uint64_t nowMs = now_ms();
	if (sockfd_ < 0) {
		if (nextOpenAttemptMs_ != 0 && nowMs < nextOpenAttemptMs_)
			return;
		if (!openSocket(nowMs)) {
			nextOpenAttemptMs_ = nowMs + kOpenRetryMs;
			return;
		}
		nextOpenAttemptMs_ = 0;
	}
	pumpRx();
	if (is_stopped_ || sockfd_ < 0)
		return;
	tickTimers(nowMs);
	checksUntilClock_ = 0;
	maybeLogStats(nowMs);
}

void NetSerial::pushRequest(uint8_t seq, uint8_t flags, uint8_t data, uint64_t atUs)
{
	if (reqCount_ == kReqQueueCap) {
		reqHead_ = (reqHead_ + 1) % kReqQueueCap;
		reqCount_--;
		drops_++;
	}
	unsigned idx = (reqHead_ + reqCount_) % kReqQueueCap;
	req_[idx].seq = seq;
	req_[idx].flags = flags;
	req_[idx].data = data;
	req_[idx].responded = 0;
	req_[idx].committed = 0;
	req_[idx].replyData = 0;
	req_[idx].roleCeded = 0;
	req_[idx].arrivalUs = atUs;
	req_[idx].respondedUs = 0;
	req_[idx].graceUs = 0;
	reqCount_++;
}

void NetSerial::dropReqHead()
{
	reqHead_ = (reqHead_ + 1) % kReqQueueCap;
	reqCount_--;
}

// A COMMIT can arrive while send() is waiting for the answer to a master
// attempt of our own: that means the peer's master clock was really for our
// slave side (Crystal's handshake loop writes SC=0x81 even after its armed
// window caught a byte, and that later clock overwrites the armed transfer).
// Hand that byte to the caller and forget the confirmed request.
bool NetSerial::takeCommittedHead(unsigned char& outData)
{
	if (reqCount_ > 0 && req_[reqHead_].committed) {
		Request r = req_[reqHead_];
		dropReqHead();
		reqConsumed_++;
		lastConsumedValid_ = true;
		lastConsumedSeq_ = r.seq;
		outData = r.data;
		if (reqConsumed_ <= 400 || (reqConsumed_ % 200) == 0) {
			gambatte_log(RETRO_LOG_INFO,
					"GameLink slave: req seq=%u in=%02X fast=%u -> reply %02X @%llums (during send)\n",
					static_cast<unsigned>(r.seq), static_cast<unsigned>(r.data),
					static_cast<unsigned>((r.flags & kFlagFast) ? 1 : 0),
					static_cast<unsigned>(r.replyData),
					static_cast<unsigned long long>(now_ms() % 100000));
		}
		return true;
	}
	return false;
}

// Handles the head of the request queue. Returns true when a request has been
// confirmed by the master's COMMIT and its byte is ready for the game. May
// send the provisional RESPONSE first. A request the master has moved past is
// discarded once a newer REQUEST has waited kCommitGraceMs for its COMMIT.
unsigned char NetSerial::processReqQueue(unsigned char out, unsigned char& in, bool& fastCgb)
{
	for (;;) {
		if (reqCount_ == 0)
			return 0;
		Request& h = req_[reqHead_];
		if (h.committed) {
			Request r = h;
			lastConsumedValid_ = true;
			lastConsumedSeq_ = r.seq;
			dropReqHead();
			reqConsumed_++;
			in = r.data;
			fastCgb = (r.flags & kFlagFast) != 0;
			lastCheckCommitMs_ = now_ms();
			lastCheckCommitIn_ = r.data;
			if (reqConsumed_ <= 400 || (reqConsumed_ % 200) == 0) {
				gambatte_log(RETRO_LOG_INFO,
						"GameLink slave: req seq=%u in=%02X fast=%u -> reply %02X @%llums\n",
						static_cast<unsigned>(r.seq), static_cast<unsigned>(r.data),
						static_cast<unsigned>(fastCgb ? 1 : 0), static_cast<unsigned>(r.replyData),
						static_cast<unsigned long long>(now_ms() % 100000));
			}
			return 1;
		}
		if (reqCount_ > 1) {
			// A newer REQUEST is already queued. If the head already sent its
			// RESPONSE the master's COMMIT may still be on its way (datagrams
			// can be reordered or lost once): wait a short grace first.
			if (h.responded) {
				uint64_t now = now_us();
				if (h.graceUs == 0)
					h.graceUs = now;
				if (now <= h.graceUs || now - h.graceUs < kCommitGraceUs)
					return 0;
			}
			dropReqHead();
			superseded_++;
			continue;
		}
		if (h.responded)
			return 0;   // provisional RESPONSE sent; waiting for the COMMIT
		// First look at this REQUEST: answer provisionally with the byte the
		// game is offering right now (SB). The game is not told until COMMIT.
		h.responded = 1;
		h.replyData = out;
		h.respondedUs = now_us();
		sendFrame(kFrameResponse, h.seq, 0, out);
		respSent_++;
		provisional_++;
		if (provisional_ <= 400 || (provisional_ % 200) == 0) {
			gambatte_log(RETRO_LOG_INFO,
					"GameLink slave: provisional seq=%u in=%02X fast=%u -> reply %02X @%llums\n",
					static_cast<unsigned>(h.seq), static_cast<unsigned>(h.data),
					static_cast<unsigned>((h.flags & kFlagFast) ? 1 : 0), static_cast<unsigned>(out),
					static_cast<unsigned long long>(now_ms() % 100000));
		}
		return 0;
	}
}

void NetSerial::maybeLogStats(uint64_t now)
{
	if (sockfd_ < 0 || !connected_)
		return;
	if (lastStatsMs_ != 0 && now - lastStatsMs_ < kStatsIntervalMs)
		return;
	lastStatsMs_ = now;
	gambatte_log(RETRO_LOG_INFO,
			"GameLink stats: tx=%lluB rx=%lluB req_sent=%llu resp_recv=%llu req_consumed=%llu resp_sent=%llu timeouts=%llu drops=%llu pumps=%llu max_wait=%llums comm_ok=%llu prov=%llu superseded=%llu retx=%llu commit_tx=%llu acks=%llu\n",
			static_cast<unsigned long long>(bytesTx_),
			static_cast<unsigned long long>(bytesRx_),
			static_cast<unsigned long long>(reqSent_),
			static_cast<unsigned long long>(respRecv_),
			static_cast<unsigned long long>(reqConsumed_),
			static_cast<unsigned long long>(respSent_),
			static_cast<unsigned long long>(timeouts_),
			static_cast<unsigned long long>(drops_),
			static_cast<unsigned long long>(pumps_),
			static_cast<unsigned long long>(maxWaitMs_),
			static_cast<unsigned long long>(commits_),
			static_cast<unsigned long long>(provisional_),
			static_cast<unsigned long long>(superseded_),
			static_cast<unsigned long long>(retries_),
			static_cast<unsigned long long>(commitsSent_),
			static_cast<unsigned long long>(acksSent_));
}

bool NetSerial::check(unsigned char out, unsigned char& in, bool& fastCgb)
{
	if (is_stopped_ || sockfd_ < 0 || !connected_)
		return false;

	// Fast path: the queue alone decides (commit received, or provisional
	// response to send). No syscall, no clock unless a grace wait is active.
	if (processReqQueue(out, in, fastCgb))
		return true;

	// Sampling the clock is gated to at most one call per kCheckClockGate
	// checks (service() reopens the gate at every frame edge), and the socket
	// itself is pumped at most every kCheckPumpIntervalUs.
	if (checksUntilClock_ > 0) {
		checksUntilClock_--;
		return false;
	}
	checksUntilClock_ = kCheckClockGate;
	uint64_t now = now_us();
	if (lastCheckPumpUs_ != 0 && now - lastCheckPumpUs_ < kCheckPumpIntervalUs)
		return false;
	lastCheckPumpUs_ = now;

	pumpRx();
	if (is_stopped_ || sockfd_ < 0 || !connected_)
		return false;
	tickTimers(now / 1000);

	return processReqQueue(out, in, fastCgb) != 0;
}

unsigned char NetSerial::send(unsigned char data, bool fastCgb)
{
	if (is_stopped_ || sockfd_ < 0 || !connected_)
		return 0xFF;

	// Crystal's handshake loop has just had its armed window answered and
	// committed (we are the slave), but it still clocks SC=0x81 right after;
	// that transfer replaces the armed one and its ISR reads what send()
	// returns. Hand the committed byte back instead of clocking at the peer.
	if (lastCheckCommitMs_ != 0) {
		uint64_t nowMs = now_ms();
		uint64_t ageMs = nowMs >= lastCheckCommitMs_ ? nowMs - lastCheckCommitMs_ : 0;
		if (ageMs <= kArmedEchoWindowMs) {
			unsigned char b = lastCheckCommitIn_;
			lastCheckCommitMs_ = 0;
			sendCount_++;
			if (sendCount_ <= 400 || (sendCount_ % 200) == 0) {
				gambatte_log(RETRO_LOG_INFO,
						"GameLink send data=%02X fast=%u -> %02X (armed) @%llums\n",
						static_cast<unsigned>(data), static_cast<unsigned>(fastCgb ? 1 : 0),
						static_cast<unsigned>(b),
						static_cast<unsigned long long>(now_ms() % 100000));
			}
			return b;
		}
		lastCheckCommitMs_ = 0;
	}

	// A request that was committed while the game never picked it up (it went
	// straight into this send(), as Crystal's handshake does after a crossing)
	// can no longer be delivered; let it go so it does not look like a reply.
	while (reqCount_ > 0 && req_[reqHead_].committed) {
		dropReqHead();
		superseded_++;
	}

	uint8_t seq = sendSeq_++;
	uint8_t flags = fastCgb ? kFlagFast : 0;

	// Only one master request is outstanding at a time.
	pending_ = true;
	respGot_ = false;
	pendingSeq_ = seq;
	pendingFlags_ = flags;
	pendingData_ = data;
	respData_ = 0;
	respFlags_ = 0;

	const uint64_t startUs = now_us();
	const uint64_t reqTimeoutUs = connected_ ? kReqDeadlineConnMs * 1000 : kReqDeadlineIdleMs * 1000;
	const uint64_t deadlineUs = startUs + reqTimeoutUs;
	reqStartUs_ = startUs;
	nextReqRetryUs_ = startUs;   // first copy goes out at once
	reqSent_++;
	sendCount_++;

	unsigned char result = 0xFF;
	const char* how = "timeout";
	bool timedOut = false;
	bool firstCopy = true;

	for (;;) {
		uint64_t now = now_us();

		// 1) A RESPONSE carrying our sequence number? Commit it so the slave
		//    hands the byte to its game; we hand ours over now.
		if (respGot_) {
			result = respData_;
			how = "ok";
			respRecv_++;
			commitPending_ = true;
			commitSeq_ = seq;
			sendCommit();
			break;
		}

		// 2) The peer's master clock was really addressing our slave side
		//    (the COMMIT for a request we provisionally answered has arrived).
		//    A request whose symmetric-crossing answer already made the peer
		//    the slave is skipped: it must not turn us into a slave as well.
		if (reqCount_ > 0 && req_[reqHead_].committed && req_[reqHead_].roleCeded) {
			dropReqHead();
			superseded_++;
		}
		{
			unsigned char committedByte = 0xFF;
			if (takeCommittedHead(committedByte)) {
				result = committedByte;
				how = "commit";
				break;
			}
		}

		if (is_stopped_ || sockfd_ < 0 || !connected_) {
			how = "closed";
			result = 0xFF;
			break;
		}

		// 3) Retransmit the REQUEST until the RESPONSE shows up.
		if (now >= nextReqRetryUs_) {
			sendFrame(kFrameRequest, seq, flags, data);
			if (!firstCopy)
				retries_++;
			firstCopy = false;
			nextReqRetryUs_ = now + kRetryUs;
		}

		// 4) Deadline: only after the queues above had their chance with
		//    whatever the previous pump brought in.
		if (now >= deadlineUs) {
			how = "timeout";
			timedOut = true;
			result = 0xFF;
			break;
		}

		pumpRx();
		tickTimers(now / 1000);
		if (is_stopped_ || sockfd_ < 0 || !connected_) {
			how = "closed";
			result = 0xFF;
			break;
		}

		// Both ends clocking at once (Crystal's handshake does this when two
		// consoles reach the link menu together). While we wait for the answer
		// to our own REQUEST, answer the peer's request the way the cable would:
		// with the byte we are clocking out (SB). If both ends are in that
		// symmetric handshake clock (0x01 each), break the tie: the server
		// answers 0x01 so the client's send returns 0x01 (slave), the client
		// answers 0x02 so the server's send returns 0x02 (master). If the
		// peer's answer already arrived as 0x02 it made us master and the peer
		// gets its byte from our COMMIT, so nothing to answer here.
		if (reqCount_ > 0) {
			Request& h = req_[reqHead_];
			if (!h.responded) {
				bool need = !respGot_
						|| (respData_ == 0x01 && pendingData_ == 0x01 && h.data == 0x01);
				if (need) {
					uint8_t reply = pendingData_;
					bool tie = pendingData_ == 0x01 && h.data == 0x01;
					if (tie)
						reply = is_server_ ? 0x01 : 0x02;
					h.responded = 1;
					h.replyData = reply;
					// As the server in the symmetric tie we have already given
					// the slave role to the peer: a COMMIT for that request
					// must not make us a slave too, our role comes from the
					// RESPONSE to the REQUEST we are waiting on.
					h.roleCeded = (tie && is_server_) ? 1 : 0;
					h.respondedUs = now_us();
					sendFrame(kFrameResponse, h.seq, 0, reply);
					respSent_++;
					provisional_++;
					if (provisional_ <= 400 || (provisional_ % 200) == 0) {
						gambatte_log(RETRO_LOG_INFO,
								"GameLink crossing: answer seq=%u in=%02X -> reply %02X @%llums\n",
								static_cast<unsigned>(h.seq), static_cast<unsigned>(h.data),
								static_cast<unsigned>(reply),
								static_cast<unsigned long long>(now_ms() % 100000));
					}
				}
			}
		}

		if (respGot_)
			continue;   // handled at the top of the loop without sleeping
		sleep_ms(1);
	}

	pending_ = false;
	respGot_ = false;

	uint64_t elapsedMs = (now_us() - startUs) / 1000;
	if (elapsedMs > maxWaitMs_)
		maxWaitMs_ = elapsedMs;

	if (timedOut) {
		timeouts_++;
		if (timeouts_ <= 4 || (timeouts_ % 100) == 0) {
			gambatte_log(RETRO_LOG_WARN,
					"GameLink send timeout seq=%u data=%02X fast=%u after %llums (timeouts=%llu)\n",
					static_cast<unsigned>(seq), static_cast<unsigned>(data),
					static_cast<unsigned>(fastCgb ? 1 : 0),
					static_cast<unsigned long long>(elapsedMs),
					static_cast<unsigned long long>(timeouts_));
		}
	}

	if (sendCount_ <= 400 || (sendCount_ % 200) == 0 ||
			how[0] == 'f' || how[0] == 'c') {
		gambatte_log(RETRO_LOG_INFO,
				"GameLink master send seq=%u data=%02X fast=%u -> %02X (%s, %llums) @%llums\n",
				static_cast<unsigned>(seq), static_cast<unsigned>(data),
				static_cast<unsigned>(fastCgb ? 1 : 0), static_cast<unsigned>(result),
				how, static_cast<unsigned long long>(elapsedMs),
				static_cast<unsigned long long>(now_ms() % 100000));
	}
	return result;
}
