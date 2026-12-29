// SPDX-License-Identifier: MIT
// Desktop test for the MTP responder (the real protocol core + objects code
// running in MtpServer's worker thread against the loopback USB transport).
// A small MTP host is emulated here: command containers out, data phases in
// both directions, zero-length packets, property lists, uploads, renames,
// moves, deletes and the name/path protections.
//
//   mtp-test <root-dir> <log-home>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "fs_utils.h"
#include "mtp_server.h"
#include "mtp_usb.h"
#include "mtp_usb_loopback.h"

namespace {

// MTP container types, operations, responses and properties (see mtp_core.c).
const uint16_t CT_CMD = 1, CT_DATA = 2, CT_RESP = 3;
const uint16_t OP_GetDeviceInfo = 0x1001, OP_OpenSession = 0x1002, OP_CloseSession = 0x1003;
const uint16_t OP_GetStorageIDs = 0x1004, OP_GetStorageInfo = 0x1005, OP_GetNumObjects = 0x1006;
const uint16_t OP_GetObjectHandles = 0x1007, OP_GetObjectInfo = 0x1008, OP_GetObject = 0x1009;
const uint16_t OP_DeleteObject = 0x100B, OP_SendObjectInfo = 0x100C, OP_SendObject = 0x100D;
const uint16_t OP_GetDevicePropDesc = 0x1014, OP_GetDevicePropValue = 0x1015;
const uint16_t OP_MoveObject = 0x1019, OP_GetPartialObject = 0x101B;
const uint16_t OP_GetObjectPropsSupported = 0x9801, OP_GetObjectPropDesc = 0x9802;
const uint16_t OP_GetObjectPropValue = 0x9803, OP_SetObjectPropValue = 0x9804;
const uint16_t OP_GetObjectPropList = 0x9805, OP_SendObjectPropList = 0x9808;
const uint16_t OP_GetPartialObject64 = 0x95C1;

const uint16_t RC_OK = 0x2001, RC_OperationNotSupported = 0x2005, RC_SessionNotOpen = 0x2003;
const uint16_t RC_InvalidStorageID = 0x2008, RC_InvalidObjectHandle = 0x2009;
const uint16_t RC_AccessDenied = 0x200F, RC_StoreFull = 0x200C, RC_InvalidParentObject = 0x201A;
const uint16_t RC_InvalidParameter = 0x201D, RC_InvalidDataset = 0xA806, RC_SpecByDepthUnsupported = 0xA808;

const uint16_t FMT_Undefined = 0x3000, FMT_Association = 0x3001;
const uint16_t PR_ObjectFormat = 0xDC02, PR_ObjectSize = 0xDC04, PR_ObjectFileName = 0xDC07;
const uint16_t PR_DateModified = 0xDC09, PR_ParentObject = 0xDC0B;
const uint16_t DT_UINT64 = 0x0008, DT_STR = 0xFFFF;

const uint32_t STORAGE_ID = 0x00010001u;
const uint32_t ROOT_PARENT = 0xFFFFFFFFu;

int g_checks = 0, g_fails = 0;
#define CHECK(cond, what)                                                              \
    do {                                                                               \
        ++g_checks;                                                                    \
        if (!(cond)) {                                                                 \
            ++g_fails;                                                                 \
            fprintf(stderr, "FAIL: %s (%s:%d)\n", what, __FILE__, __LINE__);           \
        }                                                                              \
    } while (0)
#define CHECK_EQ(a, b, what)                                                           \
    do {                                                                               \
        ++g_checks;                                                                    \
        unsigned long long va = (unsigned long long)(a), vb = (unsigned long long)(b); \
        if (va != vb) {                                                                \
            ++g_fails;                                                                 \
            fprintf(stderr, "FAIL: %s: got 0x%llX, expected 0x%llX (%s:%d)\n", what, va, vb, __FILE__, __LINE__); \
        }                                                                              \
    } while (0)

struct Resp {
    uint16_t type = 0, code = 0;
    uint32_t tid = 0;
    uint32_t p[5] = {};
};

uint32_t g_tid = 1;
uint32_t pkt() { return usbMtpPacketSize(); }

void sendTransfer(const void* data, size_t len) { mtplb::hostSendOut(data, static_cast<uint32_t>(len)); }

std::vector<uint8_t> recvTransfer(int timeoutMs = 8000) {
    std::vector<uint8_t> v;
    if (!mtplb::hostRecvIn(v, timeoutMs)) {
        fprintf(stderr, "TIMEOUT waiting for a transfer from the device\n");
        std::exit(2);
    }
    return v;
}

void putHeader(std::vector<uint8_t>& b, uint32_t len, uint16_t type, uint16_t code, uint32_t tid) {
    b.assign(12, 0);
    memcpy(b.data(), &len, 4);
    memcpy(b.data() + 4, &type, 2);
    memcpy(b.data() + 6, &code, 2);
    memcpy(b.data() + 8, &tid, 4);
}

void sendCmd(uint16_t op, const std::vector<uint32_t>& params = {}) {
    std::vector<uint8_t> b;
    putHeader(b, 12 + 4 * static_cast<uint32_t>(params.size()), CT_CMD, op, g_tid);
    for (uint32_t p : params) {
        uint8_t x[4];
        memcpy(x, &p, 4);
        b.insert(b.end(), x, x + 4);
    }
    sendTransfer(b.data(), b.size());
}

Resp parseResp(const std::vector<uint8_t>& v) {
    Resp r;
    if (v.size() < 12) {
        fprintf(stderr, "short response (%zu bytes)\n", v.size());
        std::exit(2);
    }
    uint32_t len = 0;
    memcpy(&len, v.data(), 4);
    memcpy(&r.type, v.data() + 4, 2);
    memcpy(&r.code, v.data() + 6, 2);
    memcpy(&r.tid, v.data() + 8, 4);
    r.type &= ~0x8000;  // some stacks set the "response" bit on the type
    const size_t np = len >= 12 ? (len - 12) / 4 : 0;
    for (size_t i = 0; i < np && i < 5; i++) memcpy(&r.p[i], v.data() + 12 + 4 * i, 4);
    return r;
}

Resp finishResp() {
    Resp r = parseResp(recvTransfer());
    CHECK_EQ(r.type, CT_RESP, "response container type");
    CHECK_EQ(r.tid, g_tid, "transaction id echoed");
    ++g_tid;
    return r;
}

Resp cmd(uint16_t op, const std::vector<uint32_t>& params = {}) {
    sendCmd(op, params);
    return finishResp();
}

// Sends a command, reads the data-in container (collecting the data phase and
// consuming the trailing zero-length packet when the length is a multiple of
// the packet size) and then the response.
Resp cmdDataIn(uint16_t op, const std::vector<uint32_t>& params, std::vector<uint8_t>& data) {
    data.clear();
    sendCmd(op, params);
    std::vector<uint8_t> first = recvTransfer();
    {
        // Operations that fail before their data phase answer with a response only.
        Resp early = parseResp(first);
        if ((early.type & ~0x8000) == CT_RESP) {
            CHECK_EQ(early.tid, g_tid, "transaction id echoed");
            ++g_tid;
            return early;
        }
    }
    uint32_t len = 0;
    uint16_t type = 0, code = 0;
    memcpy(&len, first.data(), 4);
    memcpy(&type, first.data() + 4, 2);
    memcpy(&code, first.data() + 6, 2);
    CHECK_EQ(type, CT_DATA, "data-in container type");
    CHECK_EQ(code, op, "data-in container code");
    data.insert(data.end(), first.begin() + 12, first.end());
    while (data.size() + 12 < len) {
        std::vector<uint8_t> more = recvTransfer();
        data.insert(data.end(), more.begin(), more.end());
    }
    CHECK_EQ(data.size() + 12, len, "data-in container length matches");
    if (len % pkt() == 0) {
        std::vector<uint8_t> z = recvTransfer();
        CHECK(z.empty(), "data-in phase ends with a zero-length packet");
    }
    return finishResp();
}

// Host -> device dataset (SendObjectInfo, SendObjectPropList, SetObjectPropValue).
void sendDataset(uint16_t op, const std::vector<uint8_t>& payload) {
    std::vector<uint8_t> b;
    putHeader(b, 12 + static_cast<uint32_t>(payload.size()), CT_DATA, op, g_tid);
    b.insert(b.end(), payload.begin(), payload.end());
    const uint32_t len = static_cast<uint32_t>(b.size()), p = pkt();
    if (len <= p) {
        sendTransfer(b.data(), len);
    } else {
        sendTransfer(b.data(), p);
        sendTransfer(b.data() + p, len - p);
    }
    if (len % p == 0) sendTransfer(nullptr, 0);
}

Resp cmdDataset(uint16_t op, const std::vector<uint32_t>& params, const std::vector<uint8_t>& payload) {
    sendCmd(op, params);
    sendDataset(op, payload);
    return finishResp();
}

// SendObject data phase: container header + file bytes.
void sendUpload(const std::vector<uint8_t>& payload) {
    std::vector<uint8_t> b;
    putHeader(b, 12 + static_cast<uint32_t>(payload.size()), CT_DATA, OP_SendObject, g_tid);
    b.insert(b.end(), payload.begin(), payload.end());
    const uint32_t len = static_cast<uint32_t>(b.size()), p = pkt();
    if (len <= p) {
        sendTransfer(b.data(), len);
    } else {
        sendTransfer(b.data(), p);
        sendTransfer(b.data() + p, len - p);
    }
    if (len % p == 0) sendTransfer(nullptr, 0);
}

Resp cmdUpload(const std::vector<uint32_t>& params, const std::vector<uint8_t>& payload) {
    sendCmd(OP_SendObject, params);
    sendUpload(payload);
    return finishResp();
}

// ---------------------------------------------------------------- dataset helpers
void putU16(std::vector<uint8_t>& d, uint16_t v) {
    uint8_t b[2];
    memcpy(b, &v, 2);
    d.insert(d.end(), b, b + 2);
}
void putU32(std::vector<uint8_t>& d, uint32_t v) {
    uint8_t b[4];
    memcpy(b, &v, 4);
    d.insert(d.end(), b, b + 4);
}
void putU64(std::vector<uint8_t>& d, uint64_t v) {
    uint8_t b[8];
    memcpy(b, &v, 8);
    d.insert(d.end(), b, b + 8);
}
void putStr(std::vector<uint8_t>& d, const std::string& s) {
    d.push_back(static_cast<uint8_t>(s.size() + 1));
    for (unsigned char c : s) {
        d.push_back(c);
        d.push_back(0);
    }
    d.push_back(0);
    d.push_back(0);
}

uint16_t rdU16(const std::vector<uint8_t>& d, size_t o) {
    uint16_t v = 0;
    memcpy(&v, d.data() + o, 2);
    return v;
}
uint32_t rdU32(const std::vector<uint8_t>& d, size_t o) {
    uint32_t v = 0;
    memcpy(&v, d.data() + o, 4);
    return v;
}
uint64_t rdU64(const std::vector<uint8_t>& d, size_t o) {
    uint64_t v = 0;
    memcpy(&v, d.data() + o, 8);
    return v;
}

// Reads a PTP string at *off (ASCII subset is enough for the test names).
std::string rdStr(const std::vector<uint8_t>& d, size_t* off) {
    if (*off >= d.size()) return "";
    const size_t n = d[(*off)++];
    std::string s;
    for (size_t i = 0; i < n; i++) {
        const uint16_t ch = rdU16(d, *off + i * 2);
        if (ch != 0) s.push_back(static_cast<char>(ch & 0x7F));
    }
    *off += n * 2;
    return s;
}

std::vector<uint8_t> objInfoPayload(uint16_t format, uint32_t size, uint32_t parent, const std::string& name) {
    std::vector<uint8_t> d;
    putU32(d, STORAGE_ID);   // storage id
    putU16(d, format);
    putU16(d, 0);            // protection
    putU32(d, size);         // ObjectCompressedSize (32-bit in SendObjectInfo)
    putU16(d, 0);            // thumb format
    putU32(d, 0);
    putU32(d, 0);
    putU32(d, 0);            // thumb size / w / h
    putU32(d, 0);
    putU32(d, 0);
    putU32(d, 0);            // image w / h / depth
    putU32(d, parent);
    putU16(d, 0);            // association type
    putU32(d, 0);            // association description
    putU32(d, 0);            // sequence number
    putStr(d, name);
    putStr(d, "20260101T000000");
    putStr(d, "20260101T000000");
    putStr(d, "");
    return d;
}

std::vector<uint8_t> propListPayload(const std::string& name, uint64_t size) {
    std::vector<uint8_t> d;
    putU32(d, 2);                     // 2 properties
    putU32(d, 0);                     // object handle (ignored)
    putU16(d, PR_ObjectFileName);
    putU16(d, DT_STR);
    putStr(d, name);
    putU32(d, 0);
    putU16(d, PR_ObjectSize);
    putU16(d, DT_UINT64);
    putU64(d, size);
    return d;
}

struct ObjInfo {
    uint32_t storage = 0, size = 0, parent = 0;
    uint16_t format = 0;
    std::string name, created, modified;
};

ObjInfo parseObjInfo(const std::vector<uint8_t>& d) {
    ObjInfo o;
    o.storage = rdU32(d, 0);
    o.format = rdU16(d, 4);
    o.size = rdU32(d, 8);
    o.parent = rdU32(d, 38);
    size_t off = 52;  // fixed part of ObjectInfo
    o.name = rdStr(d, &off);
    o.created = rdStr(d, &off);
    o.modified = rdStr(d, &off);
    return o;
}

// ---------------------------------------------------------------- MTP operations
Resp getObjectHandles(uint32_t parent, std::vector<uint32_t>& out, uint32_t format = 0) {
    out.clear();
    std::vector<uint8_t> data;
    Resp r = cmdDataIn(OP_GetObjectHandles, {STORAGE_ID, format, parent}, data);
    if (r.code == RC_OK && data.size() >= 4) {
        const uint32_t n = rdU32(data, 0);
        for (uint32_t i = 0; i < n && 4 + (i + 1) * 4 <= data.size(); i++) out.push_back(rdU32(data, 4 + i * 4));
    }
    return r;
}

Resp getObjectInfo(uint32_t handle, ObjInfo& info) {
    std::vector<uint8_t> data;
    Resp r = cmdDataIn(OP_GetObjectInfo, {handle}, data);
    if (r.code == RC_OK) info = parseObjInfo(data);
    return r;
}

Resp getObjectPropValue(uint32_t handle, uint16_t prop, std::vector<uint8_t>& data) {
    return cmdDataIn(OP_GetObjectPropValue, {handle, prop}, data);
}

Resp getObject(uint32_t handle, std::vector<uint8_t>& data) {
    return cmdDataIn(OP_GetObject, {handle}, data);
}

Resp sendObjectInfo(uint32_t parent, uint16_t format, uint32_t size, const std::string& name, Resp* out) {
    Resp r = cmdDataset(OP_SendObjectInfo, {STORAGE_ID, parent, 0}, objInfoPayload(format, size, parent, name));
    if (out) *out = r;
    return r;
}

uint32_t findChild(uint32_t parent, const std::string& name) {
    std::vector<uint32_t> hs;
    getObjectHandles(parent, hs);
    for (uint32_t h : hs) {
        ObjInfo oi;
        if (getObjectInfo(h, oi).code == RC_OK && oi.name == name) return h;
    }
    return 0;
}

std::vector<uint8_t> pattern(size_t n, uint8_t seed) {
    std::vector<uint8_t> v(n);
    for (size_t i = 0; i < n; i++) v[i] = static_cast<uint8_t>((i * 31 + seed) & 0xFF);
    return v;
}

std::vector<uint8_t> readFile(const std::string& path, bool* ok = nullptr) {
    std::vector<uint8_t> v;
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) {
        if (ok) *ok = false;
        return v;
    }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n > 0) {
        v.resize(static_cast<size_t>(n));
        if (fread(v.data(), 1, v.size(), f) != v.size()) v.clear();
    }
    fclose(f);
    if (ok) *ok = true;
    return v;
}

bool writeFile(const std::string& path, const std::vector<uint8_t>& v) {
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return false;
    if (!v.empty() && fwrite(v.data(), 1, v.size(), f) != v.size()) {
        fclose(f);
        return false;
    }
    fclose(f);
    return true;
}

bool exists(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    fclose(f);
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: mtp-test <root-dir> <log-home>\n");
        return 2;
    }
    const std::string root = argv[1];
    const std::string home = argv[2];
    fsx::set_home_dir(home);
    fsx::ensure_dir(root + "/roms/gb");
    fsx::ensure_dir(root + "/roms/snes");
    fsx::ensure_dir(root + "/docs");
    fsx::ensure_dir(root + "/Nintendo");

    const std::vector<uint8_t> alpha = pattern(5000, 7);
    const std::vector<uint8_t> exact = pattern(1012, 9);  // 12 + 1012 = 1024 -> ZLP in data-in
    const std::vector<uint8_t> big = pattern(2036, 11);   // 12 + 2036 = 2048 -> ZLP in data-out
    writeFile(root + "/roms/gb/alpha.gb", alpha);
    writeFile(root + "/exact1012.bin", exact);
    writeFile(root + "/roms/snes/beta.sfc", std::vector<uint8_t>(12, 0x5A));
    writeFile(root + "/docs/notes.txt", std::vector<uint8_t>{'h', 'o', 'l', 'a', '\n'});
    writeFile(root + "/Nintendo/system.txt", std::vector<uint8_t>{'x'});

    // ---- start the MTP device thread against the loopback transport ----
    mtplb::hostConnect(true, 3);  // USB 3, 1024-byte bulk packets
    MtpServer server;
    std::string err;
    CHECK(server.start(root, "Retro Online test", &err), "MtpServer::start");
    if (!err.empty()) fprintf(stderr, "start error: %s\n", err.c_str());
    for (int i = 0; i < 300 && server.state() != MtpServer::Connected; i++)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    CHECK(server.running(), "MtpServer running");
    CHECK_EQ(server.state(), MtpServer::Connected, "MtpServer connected state");
    CHECK_EQ(server.speed(), 3, "MtpServer speed (USB 3)");
    CHECK_EQ(pkt(), 1024, "packet size at USB 3");

    // ---- 1. GetDeviceInfo works before OpenSession ----
    {
        std::vector<uint8_t> d;
        Resp r = cmdDataIn(OP_GetDeviceInfo, {}, d);
        CHECK_EQ(r.code, RC_OK, "GetDeviceInfo OK");
        size_t off = 0;
        CHECK_EQ(rdU16(d, off), 100, "DeviceInfo standard version");
        off += 2;
        const uint32_t vend = rdU32(d, off);
        off += 4;
        CHECK_EQ(vend, 6, "DeviceInfo vendor extension (Microsoft)");
        off += 2;
        const std::string vendDesc = rdStr(d, &off);
        CHECK(vendDesc.find("android.com") != std::string::npos, "DeviceInfo vendor extension description");
        off += 2;  // functional mode
        const uint32_t nOps = rdU32(d, off);
        off += 4;
        std::vector<uint16_t> ops;
        for (uint32_t i = 0; i < nOps; i++) {
            ops.push_back(rdU16(d, off));
            off += 2;
        }
        auto hasOp = [&](uint16_t op) { return std::find(ops.begin(), ops.end(), op) != ops.end(); };
        CHECK(hasOp(OP_SendObjectPropList) && hasOp(OP_GetObjectPropList) && hasOp(OP_GetPartialObject64),
              "DeviceInfo announces the Windows extension ops");
        const uint32_t nEvents = rdU32(d, off);
        off += 4 + 2 * nEvents;
        const uint32_t nDevProps = rdU32(d, off);
        off += 4 + 2 * nDevProps;
        const uint32_t nCapture = rdU32(d, off);
        off += 4 + 2 * nCapture;
        const uint32_t nFormats = rdU32(d, off);
        off += 4 + 2 * nFormats;
        const std::string manuf = rdStr(d, &off);
        const std::string model = rdStr(d, &off);
        const std::string version = rdStr(d, &off);
        const std::string serial = rdStr(d, &off);
        CHECK(manuf == "Nintendo", "DeviceInfo manufacturer");
        CHECK(model == "Nintendo Switch 2", "DeviceInfo model / friendly name");
        CHECK(version == "Retro Online test", "DeviceInfo device version");
        CHECK(serial == "retro-online-mtp", "DeviceInfo serial");
    }

    // ---- 2. session handling ----
    CHECK_EQ(cmd(OP_GetStorageIDs).code, RC_SessionNotOpen, "GetStorageIDs before OpenSession");
    CHECK_EQ(cmd(OP_OpenSession, {1}).code, RC_OK, "OpenSession");
    {
        std::vector<uint8_t> d;
        Resp r = cmdDataIn(OP_GetStorageIDs, {}, d);
        CHECK_EQ(r.code, RC_OK, "GetStorageIDs OK");
        CHECK_EQ(rdU32(d, 0), 1, "one storage");
        CHECK_EQ(rdU32(d, 4), STORAGE_ID, "storage id");
    }
    {
        std::vector<uint8_t> d;
        Resp r = cmdDataIn(OP_GetStorageInfo, {STORAGE_ID}, d);
        CHECK_EQ(r.code, RC_OK, "GetStorageInfo OK");
        CHECK_EQ(rdU16(d, 0), 0x0004, "storage type removable RAM");
        CHECK_EQ(rdU16(d, 4), 0x0000, "storage access read-write");
        CHECK(rdU64(d, 6) > 0, "storage total capacity > 0");
        CHECK(rdU64(d, 14) > 0, "storage free space > 0");
        size_t off = 26;
        CHECK(rdStr(d, &off) == "SD Card", "storage description");
    }
    {
        std::vector<uint8_t> d;
        CHECK_EQ(cmdDataIn(OP_GetStorageInfo, {0x12345678}, d).code, RC_InvalidStorageID,
                 "GetStorageInfo bad storage id");
    }

    // ---- 3. listing: root hides "Nintendo" ----
    std::vector<uint32_t> rootHs;
    CHECK_EQ(getObjectHandles(ROOT_PARENT, rootHs).code, RC_OK, "GetObjectHandles root OK");
    std::vector<std::string> rootNames;
    for (uint32_t h : rootHs) {
        ObjInfo oi;
        getObjectInfo(h, oi);
        rootNames.push_back(oi.name);
    }
    std::sort(rootNames.begin(), rootNames.end());
    CHECK_EQ(rootNames.size(), 3, "root has docs, roms and exact1012.bin");
    CHECK(std::find(rootNames.begin(), rootNames.end(), "Nintendo") == rootNames.end(), "Nintendo folder is hidden");
    CHECK(std::find(rootNames.begin(), rootNames.end(), "roms") != rootNames.end(), "roms listed");
    CHECK(std::find(rootNames.begin(), rootNames.end(), "docs") != rootNames.end(), "docs listed");
    const uint32_t hRoms = findChild(ROOT_PARENT, "roms");
    const uint32_t hDocs = findChild(ROOT_PARENT, "docs");
    const uint32_t hExact = findChild(ROOT_PARENT, "exact1012.bin");
    CHECK(hRoms && hDocs && hExact, "root children handles");

    std::vector<uint32_t> hs;
    getObjectHandles(hRoms, hs);
    CHECK_EQ(hs.size(), 2, "roms has gb and snes");
    const uint32_t hGb = findChild(hRoms, "gb");
    const uint32_t hSnes = findChild(hRoms, "snes");
    CHECK(hGb && hSnes, "roms children handles");
    const uint32_t hAlpha = findChild(hGb, "alpha.gb");
    const uint32_t hBeta = findChild(hSnes, "beta.sfc");
    CHECK(hAlpha && hBeta, "rom file handles");

    // ---- 4. object info and properties ----
    {
        ObjInfo oi;
        CHECK_EQ(getObjectInfo(hRoms, oi).code, RC_OK, "GetObjectInfo dir");
        CHECK_EQ(oi.format, FMT_Association, "folder format");
        CHECK(oi.name == "roms", "folder name");
        CHECK_EQ(getObjectInfo(hAlpha, oi).code, RC_OK, "GetObjectInfo file");
        CHECK_EQ(oi.format, FMT_Undefined, "file format");
        CHECK_EQ(oi.size, 5000, "file size");
        CHECK(oi.name == "alpha.gb", "file name");
        CHECK(oi.modified.size() == 15 && oi.modified[8] == 'T', "file modification date");
        ObjInfo gb;
        getObjectInfo(hGb, gb);
        CHECK_EQ(oi.parent, hGb, "file parent handle");
        CHECK_EQ(gb.parent, hRoms, "folder parent handle");
    }
    {
        std::vector<uint8_t> d;
        CHECK_EQ(getObjectPropValue(hAlpha, PR_ObjectSize, d).code, RC_OK, "GetObjectPropValue size OK");
        CHECK_EQ(rdU64(d, 0), 5000, "ObjectSize property");
        CHECK_EQ(getObjectPropValue(hAlpha, PR_ObjectFileName, d).code, RC_OK, "GetObjectPropValue name OK");
        size_t off = 0;
        CHECK(rdStr(d, &off) == "alpha.gb", "ObjectFileName property");
        CHECK_EQ(getObjectPropValue(hAlpha, PR_DateModified, d).code, RC_OK, "GetObjectPropValue date OK");
        off = 0;
        const std::string mod = rdStr(d, &off);
        CHECK(mod.size() == 15 && mod[8] == 'T', "DateModified property");
        CHECK_EQ(getObjectPropValue(hAlpha, 0xDC99, d).code, 0xA801, "unknown property rejected");
    }

    // ---- 5. GetObjectPropList (depth 1, depth 0, depth 2 refused) ----
    {
        std::vector<uint8_t> d;
        Resp r = cmdDataIn(OP_GetObjectPropList, {hRoms, 0, 0xFFFFFFFF, 0, 1}, d);
        CHECK_EQ(r.code, RC_OK, "GetObjectPropList depth 1 OK");
        const uint32_t count = rdU32(d, 0);
        CHECK_EQ(count, 20, "GetObjectPropList: 2 children x 10 properties");
        size_t off = 4;
        int names = 0;
        for (uint32_t i = 0; i < count && off + 8 <= d.size(); i++) {
            const uint32_t handle = rdU32(d, off);
            const uint16_t prop = rdU16(d, off + 4), type = rdU16(d, off + 6);
            off += 8;
            (void)handle;
            if (type == DT_STR) {
                const std::string v = rdStr(d, &off);
                if (prop == PR_ObjectFileName) names++;
                (void)v;
            } else if (type == 0x0004) {
                off += 2;
            } else if (type == 0x0006) {
                off += 4;
            } else if (type == 0x0008) {
                off += 8;
            } else if (type == 0x000A) {
                off += 16;
            } else {
                CHECK(false, "unexpected property type in list");
                break;
            }
            CHECK_EQ(handle == hGb || handle == hSnes, true, "prop list handles are the children");
        }
        CHECK_EQ(names, 2, "prop list returned both file names");
        CHECK_EQ(off, d.size(), "prop list fully parsed");
        // depth 0: one object
        r = cmdDataIn(OP_GetObjectPropList, {hAlpha, 0, 0xFFFFFFFF, 0, 0}, d);
        CHECK_EQ(r.code, RC_OK, "GetObjectPropList depth 0 OK");
        CHECK_EQ(rdU32(d, 0), 10, "GetObjectPropList depth 0: 10 properties");
        // single property, format filter
        r = cmdDataIn(OP_GetObjectPropList, {hRoms, FMT_Association, PR_ObjectFileName, 0, 1}, d);
        CHECK_EQ(r.code, RC_OK, "GetObjectPropList filtered OK");
        CHECK_EQ(rdU32(d, 0), 2, "GetObjectPropList filtered: 2 folder names");
        // depth 2 refused (clients fall back to GetObjectHandles)
        r = cmdDataIn(OP_GetObjectPropList, {ROOT_PARENT, 0, 0xFFFFFFFF, 0, 2}, d);
        CHECK_EQ(r.code, RC_SpecByDepthUnsupported, "GetObjectPropList depth 2 refused");
    }

    // ---- 6. downloads (full, ZLP, partial, 64-bit partial, empty range) ----
    {
        std::vector<uint8_t> d;
        Resp r = getObject(hAlpha, d);
        CHECK_EQ(r.code, RC_OK, "GetObject alpha OK");
        CHECK(d == alpha, "GetObject alpha bytes identical");
    }
    {
        std::vector<uint8_t> d;
        Resp r = getObject(hExact, d);
        CHECK_EQ(r.code, RC_OK, "GetObject exact1012 OK");
        CHECK(d == exact, "GetObject exact1012 bytes identical");
    }
    {
        std::vector<uint8_t> d;
        Resp r = cmdDataIn(OP_GetPartialObject, {hAlpha, 100, 64}, d);
        CHECK_EQ(r.code, RC_OK, "GetPartialObject OK");
        CHECK_EQ(r.p[0], 64, "GetPartialObject returned count");
        CHECK(d.size() == 64 && std::equal(d.begin(), d.end(), alpha.begin() + 100), "GetPartialObject bytes");
        r = cmdDataIn(OP_GetPartialObject64, {hAlpha, 4000, 0, 1000}, d);
        CHECK_EQ(r.code, RC_OK, "GetPartialObject64 OK");
        CHECK_EQ(r.p[0], 1000, "GetPartialObject64 returned count");
        CHECK(d.size() == 1000 && std::equal(d.begin(), d.end(), alpha.begin() + 4000), "GetPartialObject64 bytes");
        r = cmdDataIn(OP_GetPartialObject, {hAlpha, 6000, 10}, d);
        CHECK_EQ(r.code, RC_OK, "GetPartialObject past EOF OK");
        CHECK_EQ(d.size(), 0, "GetPartialObject past EOF returns no data");
        // downloading a folder handle is refused
        r = cmdDataIn(OP_GetObject, {hRoms}, d);
        CHECK_EQ(r.code, RC_InvalidObjectHandle, "GetObject on a folder refused");
    }

    // ---- 7. upload with SendObjectInfo + SendObject (plain and ZLP-sized) ----
    {
        const std::vector<uint8_t> up = pattern(5000, 21);
        Resp si;
        sendObjectInfo(hGb, FMT_Undefined, static_cast<uint32_t>(up.size()), "uploaded.gb", &si);
        CHECK_EQ(si.code, RC_OK, "SendObjectInfo file OK");
        CHECK_EQ(si.p[0], STORAGE_ID, "SendObjectInfo storage");
        CHECK_EQ(si.p[1], hGb, "SendObjectInfo parent");
        const uint32_t hNew = si.p[2];
        CHECK(hNew != 0, "SendObjectInfo returns handle");
        Resp so = cmdUpload({}, up);
        CHECK_EQ(so.code, RC_OK, "SendObject OK");
        CHECK(readFile(root + "/roms/gb/uploaded.gb") == up, "uploaded file bytes on disk");
        ObjInfo oi;
        CHECK_EQ(getObjectInfo(hNew, oi).code, RC_OK, "GetObjectInfo of uploaded file");
        CHECK_EQ(oi.size, up.size(), "uploaded file size");
        CHECK(oi.name == "uploaded.gb", "uploaded file name");
    }
    {
        // 2036 bytes -> 2048 with the header: the host sends a zero-length packet after the data.
        Resp si;
        sendObjectInfo(hGb, FMT_Undefined, static_cast<uint32_t>(big.size()), "zlp_data.gb", &si);
        CHECK_EQ(si.code, RC_OK, "SendObjectInfo (ZLP-sized upload) OK");
        Resp so = cmdUpload({}, big);
        CHECK_EQ(so.code, RC_OK, "SendObject (ZLP-sized upload) OK");
        CHECK(readFile(root + "/roms/gb/zlp_data.gb") == big, "ZLP-sized upload bytes on disk");
    }
    {
        // empty file through SendObjectInfo + SendObject
        Resp si;
        sendObjectInfo(hGb, FMT_Undefined, 0, "empty.gb", &si);
        CHECK_EQ(si.code, RC_OK, "SendObjectInfo empty file OK");
        Resp so = cmdUpload({}, {});
        CHECK_EQ(so.code, RC_OK, "SendObject empty file OK");
        bool ok = false;
        const std::vector<uint8_t> got = readFile(root + "/roms/gb/empty.gb", &ok);
        CHECK(ok && got.empty(), "empty file created on disk");
    }

    // ---- 8. upload with SendObjectPropList (Windows style, 64-bit size) ----
    {
        const uint32_t hWinParent = hDocs;
        Resp r = cmdDataset(OP_SendObjectPropList, {STORAGE_ID, hWinParent, FMT_Undefined, 0, static_cast<uint32_t>(big.size())},
                            propListPayload("win_upload.bin", big.size()));
        CHECK_EQ(r.code, RC_OK, "SendObjectPropList OK");
        CHECK_EQ(r.p[1], hWinParent, "SendObjectPropList parent");
        Resp so = cmdUpload({}, big);
        CHECK_EQ(so.code, RC_OK, "SendObject after SendObjectPropList OK");
        CHECK(readFile(root + "/docs/win_upload.bin") == big, "Windows-style upload bytes on disk");
    }

    // ---- 9. folder creation, rename, move ----
    uint32_t hNewDir = 0;
    {
        Resp si;
        sendObjectInfo(ROOT_PARENT, FMT_Association, 0, "newdir", &si);
        CHECK_EQ(si.code, RC_OK, "SendObjectInfo folder OK");
        hNewDir = si.p[2];
        CHECK(hNewDir != 0, "folder handle");
        std::vector<uint32_t> empty;
        CHECK_EQ(getObjectHandles(hNewDir, empty).code, RC_OK, "new folder lists OK");
        CHECK_EQ(empty.size(), 0, "new folder is empty");
    }
    {
        // rename uploaded.gb -> renamed.gb
        const uint32_t hUp = findChild(hGb, "uploaded.gb");
        CHECK(hUp != 0, "uploaded.gb listed");
        std::vector<uint8_t> payload;
        putStr(payload, "renamed.gb");
        Resp r = cmdDataset(OP_SetObjectPropValue, {hUp, PR_ObjectFileName}, payload);
        CHECK_EQ(r.code, RC_OK, "SetObjectPropValue rename OK");
        CHECK(!exists(root + "/roms/gb/uploaded.gb") && exists(root + "/roms/gb/renamed.gb"), "rename on disk");
        ObjInfo oi;
        getObjectInfo(hUp, oi);
        CHECK(oi.name == "renamed.gb", "GetObjectInfo after rename");
        // move to /docs
        r = cmd(OP_MoveObject, {hUp, STORAGE_ID, hDocs});
        CHECK_EQ(r.code, RC_OK, "MoveObject OK");
        CHECK(!exists(root + "/roms/gb/renamed.gb") && exists(root + "/docs/renamed.gb"), "move on disk");
        getObjectInfo(hUp, oi);
        CHECK_EQ(oi.parent, hDocs, "parent after move");
        CHECK(findChild(hDocs, "renamed.gb") == hUp, "moved file listed in destination");
        // move a folder into itself is refused
        r = cmd(OP_MoveObject, {hGb, STORAGE_ID, hGb});
        CHECK_EQ(r.code, RC_InvalidParentObject, "moving a folder into itself refused");
    }

    // ---- 10. deletes (file, recursive folder) ----
    {
        const uint32_t hEmpty = findChild(hGb, "empty.gb");
        CHECK(hEmpty != 0, "empty.gb listed");
        CHECK_EQ(cmd(OP_DeleteObject, {hEmpty}).code, RC_OK, "DeleteObject file OK");
        CHECK(!exists(root + "/roms/gb/empty.gb"), "deleted file gone from disk");
        ObjInfo oi;
        CHECK_EQ(getObjectInfo(hEmpty, oi).code, RC_InvalidObjectHandle, "deleted handle is invalid");
        // recursive folder delete: newdir/tree.txt
        Resp si;
        sendObjectInfo(hNewDir, FMT_Undefined, 1, "tree.txt", &si);
        CHECK_EQ(si.code, RC_OK, "SendObjectInfo inside new folder OK");
        CHECK_EQ(cmdUpload({}, std::vector<uint8_t>{'z'}).code, RC_OK, "upload inside new folder OK");
        CHECK(exists(root + "/newdir/tree.txt"), "nested file on disk");
        CHECK_EQ(cmd(OP_DeleteObject, {hNewDir}).code, RC_OK, "DeleteObject folder recursive OK");
        CHECK(!exists(root + "/newdir/tree.txt"), "recursive delete removed the nested file");
    }

    // ---- 11. path/name protections and error codes ----
    {
        Resp si;
        sendObjectInfo(ROOT_PARENT, FMT_Association, 0, "Nintendo", &si);
        CHECK_EQ(si.code, RC_InvalidParameter, "creating a hidden root name refused");
        sendObjectInfo(ROOT_PARENT, FMT_Undefined, 1, "bad/name.txt", &si);
        CHECK_EQ(si.code, RC_InvalidParameter, "name with slash refused");
        sendObjectInfo(ROOT_PARENT, FMT_Undefined, 1, "caf\xC3\xA9.txt", &si);
        CHECK_EQ(si.code, RC_InvalidParameter, "non-ASCII name refused");
        sendObjectInfo(ROOT_PARENT, FMT_Undefined, 1, "a:b.txt", &si);
        CHECK_EQ(si.code, RC_InvalidParameter, "name with colon refused");
        sendObjectInfo(999999, FMT_Undefined, 1, "x.txt", &si);
        CHECK_EQ(si.code, RC_InvalidParentObject, "unknown parent refused");
        sendObjectInfo(findChild(hRoms, "gb"), FMT_Undefined, 1, "..", &si);
        CHECK_EQ(si.code, RC_InvalidParameter, "'..' name refused");
        CHECK_EQ(cmd(OP_DeleteObject, {0xFFFFFFFFu}).code, RC_AccessDenied, "deleting root refused");
        ObjInfo oi;
        CHECK_EQ(getObjectInfo(999999, oi).code, RC_InvalidObjectHandle, "unknown handle refused");
        const uint32_t hNotes = findChild(hDocs, "notes.txt");
        std::vector<uint8_t> payload;
        putStr(payload, "Nintendo");
        CHECK_EQ(cmdDataset(OP_SetObjectPropValue, {hRoms, PR_ObjectFileName}, payload).code, RC_InvalidParameter,
                 "renaming a root child to a hidden name refused");
        CHECK(hNotes != 0, "notes.txt present");
        CHECK_EQ(cmd(0x1099).code, RC_OperationNotSupported, "unsupported operation refused");
        {
            std::vector<uint8_t> d;
            CHECK_EQ(cmdDataIn(OP_GetObjectInfo, {hRoms}, d).code, RC_OK, "GetObjectInfo still OK");
        }
    }

    // ---- 12. device property (friendly name) ----
    {
        std::vector<uint8_t> d;
        Resp r = cmdDataIn(OP_GetDevicePropValue, {0xD402}, d);
        CHECK_EQ(r.code, RC_OK, "GetDevicePropValue FriendlyName OK");
        size_t off = 0;
        CHECK(rdStr(d, &off) == "Nintendo Switch 2", "FriendlyName value");
        r = cmdDataIn(OP_GetDevicePropDesc, {0xD402}, d);
        CHECK_EQ(r.code, RC_OK, "GetDevicePropDesc FriendlyName OK");
    }

    // ---- 13. close session; errors after close ----
    CHECK_EQ(cmd(OP_CloseSession).code, RC_OK, "CloseSession");
    CHECK_EQ(cmd(OP_GetStorageIDs).code, RC_SessionNotOpen, "GetStorageIDs after CloseSession");
    CHECK_EQ(cmd(OP_OpenSession, {1}).code, RC_OK, "re-OpenSession");
    CHECK_EQ(cmd(OP_CloseSession).code, RC_OK, "CloseSession again");

    // ---- 14. clean stop of the worker thread ----
    {
        const auto t0 = std::chrono::steady_clock::now();
        server.stop();
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
        CHECK(!server.running(), "MtpServer stopped");
        CHECK(ms < 2500, "MtpServer::stop returns quickly");
        printf("stop took %lld ms\n", static_cast<long long>(ms));
    }

    printf("MTP TEST %s: %d checks, %d failures\n", g_fails == 0 ? "OK" : "FAILED", g_checks, g_fails);
    return g_fails == 0 ? 0 : 1;
}
