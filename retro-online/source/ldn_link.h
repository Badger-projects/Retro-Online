// Local wireless (LDN) Game Link helper.
// One console creates a local-wireless room (access point); the other scans
// for it and joins (station). Both end up with IPv4 addresses on the LDN
// network and the existing Gambatte TCP Game Link runs over them.
// On Switch it uses the ldn:u service (works on Switch 1 and Switch 2); the
// desktop harness compiles a stub that can simulate a room with RETRO_LDN_FAKE.
#pragma once

#include <string>

class LdnLink {
public:
    enum Role { None = 0, Host, Join };

    // Creates a local room. On success *myIp is this console's IPv4 address.
    bool startHost(std::string* myIp, std::string* error);
    // Scans for a room, joins it and reads the room's IPv4 address (the TCP
    // server lives there) and this console's own IPv4 address.
    bool startJoin(std::string* hostIp, std::string* myIp, std::string* error);
    void stop();

    // Polls ldnGetNetworkInfo (cheap). Called periodically while in game.
    void refresh();

    bool active() const { return active_; }
    int role() const { return role_; }
    int nodes() const { return nodes_; }
    bool peerJoined() const { return peerJoined_; }
    std::string myIp() const { return myIp_; }
    std::string hostIp() const { return hostIp_; }
    std::string lastError() const { return lastError_; }

    // 0 = default (NX), 1 = NX, 3 = experimental cross NX/Ounce protocol.
    void setProtocol(int protocol) { protocol_ = protocol; }

private:
    int role_ = None;
    bool active_ = false;
    int nodes_ = 0;
    bool peerJoined_ = false;
    int protocol_ = 0;
    std::string myIp_, hostIp_, lastError_;
};
