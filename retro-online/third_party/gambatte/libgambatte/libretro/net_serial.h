#ifndef _NET_SERIAL_H
#define _NET_SERIAL_H

#if defined(__HAIKU__)
#include <sys/socket.h>
#include <sys/select.h>
#endif

#include <cstdint>
#include <cstddef>
#include <string>
#include <time.h>
#include <gambatte.h>

/* Game Link over the network (UDP).
 *
 * The link between the two consoles goes through a phone hotspot: mostly a
 * few milliseconds of latency, but every so often a packet is lost and TCP
 * spends seconds in retransmission backoff, which is far longer than the
 * Game Boy link timeouts the game itself counts in frames. A datagram link
 * with its own short retransmission timer recovers from a loss in one or two
 * RTTs instead of seconds, so the protocol lives on top of UDP:
 *
 *   REQUEST  [1, seq, flags, data]  master -> slave, repeated every kRetryMs
 *                                   until the matching RESPONSE arrives
 *   RESPONSE [2, seq, 0, data]      slave -> master, repeated whenever a
 *                                   repeated REQUEST for the same seq arrives
 *   COMMIT   [3, seq, 0, 0]         master -> slave, tells the slave it may
 *                                   hand the byte to its game; repeated until
 *                                   ACK(seq)
 *   ACK      [4, seq, 0, 0]         slave -> master, the COMMIT was seen
 *   HELLO    [5, 0, 0, 0]           keepalive / peer discovery (client -> server)
 *   HELLOACK [6, 0, 0, 0]           answer to HELLO
 *
 * As before, check() (slave, armed by the game) answers a REQUEST with the
 * byte the game is offering (SB) as a provisional RESPONSE and only hands
 * the master's byte to the game once the matching COMMIT arrives. send()
 * (master) sends a REQUEST and waits for the matching RESPONSE; if a COMMIT
 * for a request of our own slave side arrives while waiting, that byte is
 * returned instead ("commit"), which is how Crystal's handshake resolves
 * simultaneous clocks. The server learns the client's address from the
 * datagrams it receives; the client sends to the configured server address.
 */

class NetSerial : public gambatte::SerialIO
{
	public:
		NetSerial();
		~NetSerial();

		bool start(bool is_server, int port, const std::string& hostname);
		void stop();
		// Keeps the link alive (hello, retransmissions, peer timeout) even
		// while the game is not touching the serial port. Safe every frame.
		void service();

		virtual bool check(unsigned char out, unsigned char& in, bool& fastCgb);
		virtual unsigned char send(unsigned char data, bool fastCgb);

	private:
		struct Request
		{
			uint8_t seq;
			uint8_t flags;
			uint8_t data;
			uint8_t responded;   // provisional RESPONSE sent, waiting for COMMIT
			uint8_t committed;   // master confirmed the RESPONSE: safe to hand to the game
			uint8_t replyData;   // byte sent in the provisional RESPONSE
			uint8_t roleCeded;   // symmetric crossing answered as server: peer got the slave role
			uint64_t arrivalUs;
			uint64_t respondedUs;
			uint64_t graceUs;    // when a newer REQUEST started waiting for this head's COMMIT
		};

		enum
		{
			kReqQueueCap = 16
		};

		// Socket / connection management.
		bool openSocket(uint64_t nowMs);
		bool resolveHost(uint64_t nowMs);
		void pumpRx();
		void handleDatagram(const unsigned char* f);
		void tickTimers(uint64_t nowMs);
		void markConnected();
		void losePeer(const char* reason);
		void logErrThrottled(uint64_t nowMs, const char* format, ...);

		// Protocol.
		void resetProtocol();
		void sendFrame(uint8_t type, uint8_t seq, uint8_t flags, uint8_t data);
		void sendCommit();
		void pushRequest(uint8_t seq, uint8_t flags, uint8_t data, uint64_t atUs);
		void dropReqHead();
		bool takeCommittedHead(unsigned char& outData);
		unsigned char processReqQueue(unsigned char out, unsigned char& in, bool& fastCgb);
		void maybeLogStats(uint64_t nowMs);

		bool is_stopped_;
		bool is_server_;
		int  port_;
		std::string hostname_;

		int sockfd_;
		uint32_t peerIp_;     // network byte order
		uint16_t peerPort_;   // host byte order
		bool peerSet_;        // server: client address known; client: server address resolved
		bool connected_;      // peer is answering (kept fresh by HELLO)
		uint64_t connectStartMs_;
		uint64_t nextOpenAttemptMs_;
		uint64_t lastPeerRxMs_;
		uint64_t lastConnectErrLogMs_;
		uint64_t lastRxErrLogMs_;
		uint64_t connectedAtMs_;
		uint64_t lastStatsMs_;
		uint64_t nextHelloMs_;

		// Master side: request currently waited for in send().
		bool pending_;
		bool respGot_;
		uint8_t pendingSeq_;
		uint8_t pendingFlags_;
		uint8_t pendingData_;
		uint8_t respData_;
		uint8_t respFlags_;
		uint64_t reqStartUs_;
		uint64_t nextReqRetryUs_;
		uint64_t pendingDeadlineUs_;

		// Master side: last accepted RESPONSE, its COMMIT still unacknowledged.
		bool commitPending_;
		uint8_t commitSeq_;
		uint64_t nextCommitUs_;

		// Slave side protocol state.
		Request req_[kReqQueueCap];
		unsigned reqHead_;
		unsigned reqCount_;
		bool lastConsumedValid_;
		uint8_t lastConsumedSeq_;
		bool lastAckedValid_;
		uint8_t lastAckedSeq_;
		uint8_t sendSeq_;
		uint64_t lastCheckPumpUs_;
		unsigned checksUntilClock_;

		// Counters (kept across reconnects until the next start()).
		uint64_t bytesTx_;
		uint64_t bytesRx_;
		uint64_t reqSent_;
		uint64_t respRecv_;
		uint64_t reqConsumed_;
		uint64_t respSent_;
		uint64_t timeouts_;
		uint64_t drops_;
		uint64_t pumps_;
		uint64_t maxWaitMs_;
		uint64_t sendCount_;
		uint64_t lastRxAnyMs_;
		uint64_t lastCheckCommitMs_;
		uint8_t lastCheckCommitIn_;
		uint64_t commits_;
		uint64_t provisional_;
		uint64_t superseded_;
		uint64_t retries_;
		uint64_t commitsSent_;
		uint64_t acksSent_;
};

#endif
