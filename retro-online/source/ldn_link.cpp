// Local wireless (LDN) Game Link helper. See ldn_link.h.
#include "ldn_link.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "fs_utils.h"

#ifdef __SWITCH__
#include <switch.h>

namespace {

// Room identity shared by every Retro Online build (Switch 1 and Switch 2).
constexpr u16 kSceneId = 0x524F;   // "RO"
constexpr s32 kLocalCommId = -1;
const char kAdvert[] = "Retro Online GB Link v1";  // advertise data, compared while scanning
// 16-byte keydata for LdnSecurityMode_Product (our own; both consoles use the same).
const u8 kPassphrase[0x10] = {0x52, 0x4F, 0x2D, 0x47, 0x42, 0x4C, 0x49, 0x4E,
                              0x4B, 0x2D, 0x52, 0x4F, 0x31, 0x2E, 0x36, 0x00};

void sleepMs(int ms) { svcSleepThread(static_cast<s64>(ms) * 1000000LL); }

// LdnIpv4Address::addr is in host byte order (MSB = first octet; the socket
// layer needs htonl()). The previous LSB-first printing showed reversed IPs
// like 1.115.254.169 for 169.254.115.1.
std::string ipToString(u32 hostOrder) {
    char b[32];
    snprintf(b, sizeof(b), "%u.%u.%u.%u", (hostOrder >> 24) & 0xFFu, (hostOrder >> 16) & 0xFFu, (hostOrder >> 8) & 0xFFu,
             hostOrder & 0xFFu);
    return b;
}

void logNetwork(const char* tag, int index, const LdnNetworkInfo& n) {
    const auto& ii = n.network_id.intent_id;
    const bool adv = n.advertise_data_size == sizeof(kAdvert) && memcmp(n.advertise_data, kAdvert, sizeof(kAdvert)) == 0;
    fsx::log_msg("ldn: %s[%d] ssid='%.*s' canal=%d nodos=%u scene=0x%04X lcomm=%lld adv=%u match=%d", tag, index,
                 (int)n.common.ssid.len, n.common.ssid.str, (int)n.common.channel, (unsigned)n.node_count,
                 (unsigned)ii.scene_id, (long long)ii.local_communication_id, (unsigned)n.advertise_data_size, adv ? 1 : 0);
}

void fillConfig(LdnSecurityConfig& sec, LdnUserConfig& user, LdnNetworkConfig& net) {
    memset(&sec, 0, sizeof(sec));
    memset(&user, 0, sizeof(user));
    memset(&net, 0, sizeof(net));
    snprintf(user.user_name, sizeof(user.user_name), "Retro Online");
    net.intent_id.local_communication_id = kLocalCommId;
    net.intent_id.scene_id = kSceneId;
    net.node_count_max = 2;
    sec.security_mode = LdnSecurityMode_Product;
    sec.passphrase_size = sizeof(kPassphrase);
    memcpy(sec.passphrase, kPassphrase, sizeof(kPassphrase));
}

void setErr(std::string* error, const char* what, Result rc) {
    char b[96];
    snprintf(b, sizeof(b), "%s (0x%08X)", what, static_cast<unsigned>(rc));
    if (error) *error = b;
}

}  // namespace

bool LdnLink::startHost(std::string* myIp, std::string* error) {
    stop();
    lastError_.clear();
    fsx::log_msg("ldn: startHost (protocol=%d)", protocol_);
    Result rc = ldnInitialize(LdnServiceType_User);
    fsx::log_msg("ldn: startHost: ldnInitialize -> 0x%08X", static_cast<unsigned>(rc));
    if (R_FAILED(rc)) {
        setErr(error, "ldnInitialize", rc);
        lastError_ = error ? *error : "";
        return false;
    }
    bool inited = true;
    // 0 = auto: use Protocol 3 (NX+Ounce) so Switch 1 (NX) and Switch 2
    // (Ounce) derive the same keys (protocol 1 = NX only fails ldnConnect
    // with Ldn error 0x61 when the room was created on the other generation).
    const int hostProto = (protocol_ == 0) ? 3 : protocol_;
    if (hostProto == 1 || hostProto == 3) {
        Result prc = ldnSetProtocol(static_cast<LdnProtocol>(hostProto));
        fsx::log_msg("ldn: ldnSetProtocol(%d%s) -> 0x%08X", hostProto, protocol_ == 0 ? " auto" : "",
                     static_cast<unsigned>(prc));
    }
    LdnSecurityConfig sec;
    LdnUserConfig user;
    LdnNetworkConfig net;
    fillConfig(sec, user, net);
    fsx::log_msg("ldn: startHost: ldnOpenAccessPoint()");
    rc = ldnOpenAccessPoint();
    fsx::log_msg("ldn: startHost: ldnOpenAccessPoint -> 0x%08X", static_cast<unsigned>(rc));
    if (R_FAILED(rc)) {
        setErr(error, "ldnOpenAccessPoint", rc);
        if (inited) ldnExit();
        lastError_ = error ? *error : "";
        return false;
    }
    fsx::log_msg("ldn: startHost: ldnCreateNetwork()");
    rc = ldnCreateNetwork(&sec, &user, &net);
    fsx::log_msg("ldn: startHost: ldnCreateNetwork -> 0x%08X", static_cast<unsigned>(rc));
    if (R_FAILED(rc)) {
        setErr(error, "ldnCreateNetwork", rc);
        ldnCloseAccessPoint();
        ldnExit();
        lastError_ = error ? *error : "";
        return false;
    }
    rc = ldnSetAdvertiseData(kAdvert, sizeof(kAdvert));
    if (R_FAILED(rc)) {
        fsx::log_msg("ldn: AVISO ldnSetAdvertiseData -> 0x%08X", static_cast<unsigned>(rc));
    }
    // Read the room address (AP node, nodes[0]) and the console's regular
    // interface address (ldnGetIpv4Address, informational).
    LdnNetworkInfo info;
    LdnIpv4Address addr = {0};
    LdnSubnetMask mask = {0};
    bool haveNifm = false;
    for (int i = 0; i < 30; ++i) {
        if (R_SUCCEEDED(ldnGetIpv4Address(&addr, &mask)) && addr.addr != 0) {
            haveNifm = true;
            break;
        }
        sleepMs(50);
    }
    memset(&info, 0, sizeof(info));
    bool haveInfo = R_SUCCEEDED(ldnGetNetworkInfo(&info));
    if (haveInfo) {
        fsx::log_msg("ldn: sala creada (ssid='%.*s' canal=%d nodos=%u plataforma=%u)", (int)info.common.ssid.len,
                     info.common.ssid.str, (int)info.common.channel, (unsigned)info.node_count,
                     info.node_count > 0 ? (unsigned)info.nodes[0].platform : 0u);
    }
    const u32 roomAddr = (haveInfo && info.node_count > 0) ? info.nodes[0].ip_addr.addr : 0;
    fsx::log_msg("ldn: startHost: ip sala(nodes[0])=%s  ip interfaz(ldnGetIpv4Address)=%s", roomAddr ? ipToString(roomAddr).c_str() : "-",
                 haveNifm ? ipToString(addr.addr).c_str() : "-");
    myIp_ = roomAddr ? ipToString(roomAddr) : (haveNifm ? ipToString(addr.addr) : std::string());
    hostIp_ = myIp_;
    role_ = Host;
    active_ = true;
    nodes_ = 1;
    peerJoined_ = false;
    if (myIp) *myIp = myIp_;
    return true;
}

bool LdnLink::startJoin(std::string* hostIp, std::string* myIp, std::string* error) {
    stop();
    lastError_.clear();
    fsx::log_msg("ldn: startJoin (protocol=%d)", protocol_);
    Result rc = ldnInitialize(LdnServiceType_User);
    fsx::log_msg("ldn: startJoin: ldnInitialize -> 0x%08X", static_cast<unsigned>(rc));
    if (R_FAILED(rc)) {
        setErr(error, "ldnInitialize", rc);
        lastError_ = error ? *error : "";
        return false;
    }
    const int joinProto = (protocol_ == 0) ? 3 : protocol_;
    if (joinProto == 1 || joinProto == 3) {
        Result prc = ldnSetProtocol(static_cast<LdnProtocol>(joinProto));
        fsx::log_msg("ldn: ldnSetProtocol(%d%s) -> 0x%08X", joinProto, protocol_ == 0 ? " auto" : "",
                     static_cast<unsigned>(prc));
    }
    LdnSecurityConfig sec;
    LdnUserConfig user;
    LdnNetworkConfig net;
    fillConfig(sec, user, net);
    fsx::log_msg("ldn: startJoin: ldnOpenStation()");
    rc = ldnOpenStation();
    fsx::log_msg("ldn: startJoin: ldnOpenStation -> 0x%08X", static_cast<unsigned>(rc));
    if (R_FAILED(rc)) {
        setErr(error, "ldnOpenStation", rc);
        ldnExit();
        lastError_ = error ? *error : "";
        return false;
    }
    // Filter by scene_id ONLY. local_communication_id=-1 (kLocalCommId) is
    // rewritten by the LDN service to the NACP's first LocalCommunicationId,
    // or 0 when the NACP has none (homebrew NROs) -- filtering by it dropped
    // every room (scan returned 0 networks). scene_id is preserved as-is.
    LdnScanFilter filter;
    memset(&filter, 0, sizeof(filter));
    filter.network_id.intent_id.scene_id = kSceneId;
    filter.flags = LdnScanFilterFlag_SceneId;
    LdnNetworkInfo list[0x18];
    LdnNetworkInfo chosen;
    bool found = false;
    for (int attempt = 0; attempt < 5 && !found; ++attempt) {
        memset(list, 0, sizeof(list));
        s32 total = 0;
        fsx::log_msg("ldn: startJoin: ldnScan() intento %d (filtro scene=0x%04X)", attempt + 1, (unsigned)kSceneId);
        rc = ldnScan(0, &filter, list, 0x18, &total);
        fsx::log_msg("ldn: startJoin: ldnScan -> 0x%08X (total=%d)", static_cast<unsigned>(rc), (int)total);
        if (R_FAILED(rc)) {
            setErr(error, "ldnScan", rc);
            lastError_ = error ? *error : "";
            ldnCloseStation();
            ldnExit();
            return false;
        }
        fsx::log_msg("ldn: escaneo %d -> %d red(es)", attempt + 1, (int)total);
        for (s32 i = 0; i < total && i < 8; ++i) logNetwork("escaneo", (int)i, list[i]);
        for (s32 i = 0; i < total; ++i) {
            const auto& ii = list[i].network_id.intent_id;
            if (ii.scene_id == kSceneId && list[i].advertise_data_size == sizeof(kAdvert) &&
                memcmp(list[i].advertise_data, kAdvert, sizeof(kAdvert)) == 0) {
                chosen = list[i];
                found = true;
                fsx::log_msg("ldn: sala encontrada (ssid='%.*s' canal=%d nodos=%u)", (int)chosen.common.ssid.len,
                             chosen.common.ssid.str, (int)chosen.common.channel, (unsigned)chosen.node_count);
                break;
            }
        }
        if (!found && attempt == 0) {
            // Diagnostic: unfiltered scan, to tell "no radio networks" from
            // "room visible but filtered out".
            LdnScanFilter none;
            memset(&none, 0, sizeof(none));
            LdnNetworkInfo raw[0x18];
            memset(raw, 0, sizeof(raw));
            s32 rawTotal = 0;
            Result rrc = ldnScan(0, &none, raw, 0x18, &rawTotal);
            fsx::log_msg("ldn: escaneo SIN filtro -> rc=0x%08X total=%d", static_cast<unsigned>(rrc), (int)rawTotal);
            for (s32 i = 0; i < rawTotal && i < 8; ++i) logNetwork("sinfiltro", (int)i, raw[i]);
        }
        if (!found) sleepMs(500);
    }
    if (!found) {
        fsx::log_msg("ldn: startJoin: ninguna sala local tras 3 escaneos");
        if (error) *error = "no se encontró ninguna sala local";
        lastError_ = error ? *error : "";
        ldnCloseStation();
        ldnExit();
        return false;
    }
    fsx::log_msg("ldn: startJoin: ldnConnect()");
    rc = ldnConnect(&sec, &user, 0, 0, &chosen);
    fsx::log_msg("ldn: startJoin: ldnConnect -> 0x%08X", static_cast<unsigned>(rc));
    if (R_FAILED(rc)) {
        setErr(error, "ldnConnect", rc);
        lastError_ = error ? *error : "";
        ldnCloseStation();
        ldnExit();
        return false;
    }
    // Give the service a moment, then read the room's IPv4 address.
    LdnIpv4Address myAddr = {0};
    LdnSubnetMask mask = {0};
    LdnNetworkInfo info;
    memset(&info, 0, sizeof(info));
    for (int i = 0; i < 30; ++i) {
        if (R_SUCCEEDED(ldnGetNetworkInfo(&info)) && info.node_count >= 1) break;
        sleepMs(50);
    }
    const u32 scannedHost = chosen.nodes[0].ip_addr.addr;  // AP address seen while scanning
    const u32 infoHost = (info.node_count > 0) ? info.nodes[0].ip_addr.addr : 0;
    myAddr.addr = 0;
    ldnGetIpv4Address(&myAddr, &mask);
    hostIp_ = ipToString(infoHost ? infoHost : scannedHost);
    myIp_ = myAddr.addr ? ipToString(myAddr.addr) : std::string();
    fsx::log_msg("ldn: startJoin: ip anfitrion(scanned)=%s ip anfitrion(info)=%s ip local=%s", ipToString(scannedHost).c_str(),
                 infoHost ? ipToString(infoHost).c_str() : "-", myAddr.addr ? ipToString(myAddr.addr).c_str() : "-");
    role_ = Join;
    active_ = true;
    nodes_ = info.node_count > 0 ? info.node_count : 2;
    peerJoined_ = true;
    fsx::log_msg("ldn: unido a la sala (sala=%s yo=%s nodos=%d)", hostIp_.c_str(), myIp_.c_str(), nodes_);
    if (hostIp) *hostIp = hostIp_;
    if (myIp) *myIp = myIp_;
    return true;
}

void LdnLink::refresh() {
    if (!active_) return;
    LdnNetworkInfo info;
    memset(&info, 0, sizeof(info));
    if (R_SUCCEEDED(ldnGetNetworkInfo(&info)) && info.node_count >= 1) {
        nodes_ = info.node_count;
        peerJoined_ = info.node_count >= 2;
    }
}

void LdnLink::stop() {
    if (active_) {
        LdnState st = LdnState_None;
        if (R_SUCCEEDED(ldnGetState(&st))) {
            if (st == LdnState_AccessPointCreated) {
                ldnDestroyNetwork();
                ldnCloseAccessPoint();
            } else if (st == LdnState_AccessPoint) {
                ldnCloseAccessPoint();
            } else if (st == LdnState_StationConnected) {
                ldnDisconnect();
                ldnCloseStation();
            } else if (st == LdnState_Station) {
                ldnCloseStation();
            }
        }
        ldnExit();
    }
    role_ = None;
    active_ = false;
    nodes_ = 0;
    peerJoined_ = false;
    myIp_.clear();
    hostIp_.clear();
}

#else  // !__SWITCH__: desktop harness stub (simulated room with RETRO_LDN_FAKE)

namespace {
bool envIs(const char* name, const char* value) {
    const char* v = getenv(name);
    return v && strcmp(v, value) == 0;
}
}  // namespace

bool LdnLink::startHost(std::string* myIp, std::string* error) {
    stop();
    lastError_.clear();
    if (!envIs("RETRO_LDN_FAKE", "host")) {
        if (error) *error = "LDN no disponible en el arnés de escritorio";
        lastError_ = error ? *error : "";
        return false;
    }
    role_ = Host;
    active_ = true;
    myIp_ = "10.13.37.1";
    hostIp_ = myIp_;
    nodes_ = envIs("RETRO_LDN_FAKE_PEER", "1") ? 2 : 1;
    peerJoined_ = nodes_ >= 2;
    if (myIp) *myIp = myIp_;
    return true;
}

bool LdnLink::startJoin(std::string* hostIp, std::string* myIp, std::string* error) {
    stop();
    lastError_.clear();
    if (!envIs("RETRO_LDN_FAKE", "join")) {
        if (error) *error = "LDN no disponible en el arnés de escritorio";
        lastError_ = error ? *error : "";
        return false;
    }
    const char* h = getenv("RETRO_LDN_FAKE_HOST");
    hostIp_ = (h && *h) ? h : "10.13.37.1";
    myIp_ = "10.13.37.2";
    role_ = Join;
    active_ = true;
    nodes_ = 2;
    peerJoined_ = true;
    if (hostIp) *hostIp = hostIp_;
    if (myIp) *myIp = myIp_;
    return true;
}

void LdnLink::refresh() {}

void LdnLink::stop() {
    role_ = None;
    active_ = false;
    nodes_ = 0;
    peerJoined_ = false;
    myIp_.clear();
    hostIp_.clear();
}

#endif
