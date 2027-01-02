#include "http_client.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>

#ifdef __SWITCH__
#include <switch.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#elif defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#endif

namespace {

constexpr size_t kMaxHeaderBytes = 64u * 1024u;
constexpr size_t kMaxBodyBytes = 16u * 1024u * 1024u;

std::string lower_copy(const std::string& s) {
    std::string out = s;
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

struct ParsedUrl {
    bool https = false;
    std::string host;
    int port = 0;
    std::string path; // includes query string, starts with '/'
    std::string host_header;
};

bool parse_url(const std::string& url, ParsedUrl& out) {
    const size_t schemeEnd = url.find("://");
    if (schemeEnd == std::string::npos) return false;
    const std::string scheme = lower_copy(url.substr(0, schemeEnd));
    if (scheme == "https") out.https = true;
    else if (scheme == "http") out.https = false;
    else return false;

    const std::string rest = url.substr(schemeEnd + 3);
    const size_t slash = rest.find('/');
    std::string authority = slash == std::string::npos ? rest : rest.substr(0, slash);
    out.path = slash == std::string::npos ? "/" : rest.substr(slash);
    const size_t at = authority.rfind('@');
    if (at != std::string::npos) authority.erase(0, at + 1);
    if (authority.empty()) return false;

    out.port = out.https ? 443 : 80;
    if (authority.front() == '[') {
        const size_t close = authority.find(']');
        if (close == std::string::npos) return false;
        out.host = authority.substr(1, close - 1);
        if (close + 1 < authority.size() && authority[close + 1] == ':')
            out.port = std::atoi(authority.c_str() + close + 2);
    } else {
        const size_t colon = authority.rfind(':');
        if (colon != std::string::npos) {
            out.host = authority.substr(0, colon);
            out.port = std::atoi(authority.c_str() + colon + 1);
        } else {
            out.host = authority;
        }
    }
    if (out.host.empty() || out.port <= 0 || out.port > 65535) return false;

    out.host_header = out.host;
    if (out.port != (out.https ? 443 : 80)) out.host_header += ":" + std::to_string(out.port);
    return true;
}

#ifdef __SWITCH__
std::string header_value(const std::string& headers, const std::string& name) {
    const std::string lname = lower_copy(name);
    size_t pos = headers.find("\r\n");
    if (pos == std::string::npos) return "";
    pos += 2;
    while (pos < headers.size()) {
        size_t end = headers.find("\r\n", pos);
        if (end == std::string::npos) end = headers.size();
        const std::string line = headers.substr(pos, end - pos);
        const size_t colon = line.find(':');
        if (colon != std::string::npos && lower_copy(line.substr(0, colon)) == lname) {
            size_t v = colon + 1;
            while (v < line.size() && (line[v] == ' ' || line[v] == '\t')) ++v;
            return line.substr(v);
        }
        pos = end + 2;
    }
    return "";
}

int parse_status_line(const std::string& headers) {
    if (headers.rfind("HTTP/", 0) != 0) return 0;
    const size_t sp = headers.find(' ');
    if (sp == std::string::npos) return 0;
    return std::atoi(headers.c_str() + sp + 1);
}

std::string build_request(const std::string& method, const ParsedUrl& url, const std::string& body,
                          const std::string& content_type, const std::string& user_agent) {
    std::string req;
    req.reserve(512 + body.size());
    req += method;
    req += " ";
    req += url.path;
    req += " HTTP/1.1\r\n";
    req += "Host: " + url.host_header + "\r\n";
    req += "User-Agent: " + user_agent + "\r\n";
    req += "Accept: application/json\r\n";
    req += "Connection: close\r\n";
    if (!content_type.empty()) req += "Content-Type: " + content_type + "\r\n";
    if (!body.empty() || method == "POST") {
        req += "Content-Length: " + std::to_string(body.size()) + "\r\n";
    }
    req += "\r\n";
    req += body;
    return req;
}
#endif

#ifdef _WIN32

std::wstring widen(const std::string& s) {
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(static_cast<size_t>(std::max(0, n)), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &out[0], n);
    return out;
}

HttpResult host_http_request(const std::string& method, const ParsedUrl& url, const std::string& body,
                             const std::string& content_type, const std::string& user_agent, int timeout_ms) {
    HttpResult res;
    const std::wstring wuser = widen(user_agent);
    HINTERNET session = WinHttpOpen(wuser.c_str(), WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME,
                                    WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) {
        res.error = "WinHttpOpen failed (" + std::to_string(GetLastError()) + ")";
        return res;
    }
    WinHttpSetTimeouts(session, timeout_ms, timeout_ms, timeout_ms, timeout_ms);
    const std::wstring whost = widen(url.host);
    HINTERNET conn = WinHttpConnect(session, whost.c_str(), static_cast<INTERNET_PORT>(url.port), 0);
    if (!conn) {
        res.error = "WinHttpConnect failed (" + std::to_string(GetLastError()) + ")";
        WinHttpCloseHandle(session);
        return res;
    }
    const std::wstring wmethod = widen(method);
    const std::wstring wpath = widen(url.path);
    const DWORD flags = url.https ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET req = WinHttpOpenRequest(conn, wmethod.c_str(), wpath.c_str(), nullptr, WINHTTP_NO_REFERER,
                                       WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!req) {
        res.error = "WinHttpOpenRequest failed (" + std::to_string(GetLastError()) + ")";
        WinHttpCloseHandle(conn);
        WinHttpCloseHandle(session);
        return res;
    }

    std::wstring headers = L"Accept: application/json\r\n";
    if (!content_type.empty()) headers += L"Content-Type: " + widen(content_type) + L"\r\n";
    const char* send_body = (body.empty() ? WINHTTP_NO_REQUEST_DATA : body.data());
    BOOL ok = WinHttpSendRequest(req, headers.c_str(), static_cast<DWORD>(-1L), const_cast<char*>(send_body),
                                 static_cast<DWORD>(body.size()), static_cast<DWORD>(body.size()), 0);
    if (!ok) {
        res.error = "WinHttpSendRequest failed (" + std::to_string(GetLastError()) + ")";
    } else if (!WinHttpReceiveResponse(req, nullptr)) {
        res.error = "WinHttpReceiveResponse failed (" + std::to_string(GetLastError()) + ")";
    }
    if (!res.error.empty()) {
        WinHttpCloseHandle(req);
        WinHttpCloseHandle(conn);
        WinHttpCloseHandle(session);
        return res;
    }

    DWORD status = 0;
    DWORD status_size = sizeof(status);
    WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                        &status, &status_size, WINHTTP_NO_HEADER_INDEX);
    res.status = static_cast<int>(status);

    for (;;) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(req, &avail)) {
            res.error = "WinHttpQueryDataAvailable failed (" + std::to_string(GetLastError()) + ")";
            break;
        }
        if (avail == 0) {
            res.ok = true;
            break;
        }
        if (res.body.size() + avail > kMaxBodyBytes) {
            res.error = "respuesta HTTP demasiado grande";
            break;
        }
        const size_t old = res.body.size();
        res.body.resize(old + avail);
        DWORD got = 0;
        if (!WinHttpReadData(req, &res.body[old], avail, &got)) {
            res.body.resize(old);
            res.error = "WinHttpReadData failed (" + std::to_string(GetLastError()) + ")";
            break;
        }
        res.body.resize(old + got);
    }

    WinHttpCloseHandle(req);
    WinHttpCloseHandle(conn);
    WinHttpCloseHandle(session);
    return res;
}

#elif defined(__SWITCH__)

using Clock = std::chrono::steady_clock;

long long remaining_ms(Clock::time_point deadline) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
}

bool wait_socket(int fd, bool for_write, Clock::time_point deadline, std::string& error) {
    for (;;) {
        const long long remain = remaining_ms(deadline);
        if (remain <= 0) {
            error = "tiempo de espera agotado";
            return false;
        }
        fd_set set;
        FD_ZERO(&set);
        FD_SET(fd, &set);
        timeval tv;
        tv.tv_sec = static_cast<time_t>(remain / 1000);
        tv.tv_usec = static_cast<suseconds_t>((remain % 1000) * 1000);
        const int rc = select(fd + 1, for_write ? nullptr : &set, for_write ? &set : nullptr, nullptr, &tv);
        if (rc > 0) return true;
        if (rc < 0 && errno == EINTR) continue;
        error = rc == 0 ? "tiempo de espera agotado" : std::string("select fallo: ") + std::strerror(errno);
        return false;
    }
}

int switch_tcp_connect(const ParsedUrl& url, int timeout_ms, std::string& error) {
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    const std::string port = std::to_string(url.port);
    addrinfo* list = nullptr;
    const int gai = getaddrinfo(url.host.c_str(), port.c_str(), &hints, &list);
    if (gai != 0) {
        error = std::string("DNS fallo (") + gai_strerror(gai) + ")";
        return -1;
    }
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
    int fd = -1;
    for (addrinfo* ai = list; ai; ai = ai->ai_next) {
        fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (fd < 0) continue;
        const int flags = fcntl(fd, F_GETFL, 0);
        fcntl(fd, F_SETFL, flags | O_NONBLOCK);
        int rc = connect(fd, ai->ai_addr, ai->ai_addrlen);
        if (rc < 0 && errno == EINPROGRESS) {
            std::string werr;
            if (!wait_socket(fd, true, deadline, werr)) {
                close(fd);
                fd = -1;
                error = "conexion TCP: " + werr;
                continue;
            }
            int soerr = 0;
            socklen_t slen = sizeof(soerr);
            if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &soerr, &slen) != 0) soerr = errno;
            if (soerr != 0) {
                error = std::string("conexion TCP fallo: ") + std::strerror(soerr);
                close(fd);
                fd = -1;
                continue;
            }
        } else if (rc < 0) {
            error = std::string("connect fallo: ") + std::strerror(errno);
            close(fd);
            fd = -1;
            continue;
        }
        fcntl(fd, F_SETFL, flags); // restore blocking mode for the HTTP/SSL layer
        break;
    }
    freeaddrinfo(list);
    return fd;
}

struct SwitchTransport {
    int fd = -1;
    bool tls = false;
    bool ssl_ready = false;
    bool ctx_open = false;
    bool conn_open = false;
    bool ssl_initialized = false;
    int ssl_fd = -1;
    SslContext ctx{};
    SslConnection conn{};

    ~SwitchTransport() { close_all(); }

    void close_all() {
        if (ssl_fd >= 0) {
            close(ssl_fd);
            ssl_fd = -1;
        }
        if (conn_open) {
            sslConnectionClose(&conn);
            conn_open = false;
        }
        if (ctx_open) {
            sslContextClose(&ctx);
            ctx_open = false;
        }
        if (ssl_initialized) {
            sslExit();
            ssl_initialized = false;
        }
        if (fd >= 0) {
            close(fd);
            fd = -1;
        }
    }
};

bool switch_ssl_open(SwitchTransport& t, const ParsedUrl& url, std::string& error) {
    Result rc = sslInitialize(3);
    if (R_FAILED(rc)) {
        error = "sslInitialize fallo";
        return false;
    }
    t.ssl_initialized = true;
    memset(&t.ctx, 0, sizeof(t.ctx));
    memset(&t.conn, 0, sizeof(t.conn));
    rc = sslCreateContext(&t.ctx, SslVersion_Auto);
    if (R_FAILED(rc)) {
        error = "sslCreateContext fallo";
        return false;
    }
    t.ctx_open = true;
    rc = sslContextCreateConnection(&t.ctx, &t.conn);
    if (R_FAILED(rc)) {
        error = "sslContextCreateConnection fallo";
        return false;
    }
    t.conn_open = true;
    rc = sslConnectionSetHostName(&t.conn, url.host.c_str(), static_cast<u32>(url.host.size()));
    if (R_FAILED(rc)) {
        error = "sslConnectionSetHostName fallo";
        return false;
    }
    t.ssl_fd = socketSslConnectionSetSocketDescriptor(&t.conn, t.fd);
    if (t.ssl_fd < 0 && errno != ENOENT) {
        error = "socketSslConnectionSetSocketDescriptor fallo";
        return false;
    }
    rc = sslConnectionDoHandshake(&t.conn, nullptr, nullptr, nullptr, 0);
    if (R_FAILED(rc)) {
        char buf[64];
        snprintf(buf, sizeof(buf), "handshake TLS fallo (0x%08X)", static_cast<unsigned>(rc));
        error = buf;
        return false;
    }
    t.tls = true;
    t.ssl_ready = true;
    return true;
}

bool switch_send_all(SwitchTransport& t, const char* data, size_t len, Clock::time_point deadline,
                     std::string& error) {
    size_t off = 0;
    while (off < len) {
        if (!wait_socket(t.fd, true, deadline, error)) return false;
        if (t.tls) {
            u32 sent = 0;
            const u32 chunk = static_cast<u32>(std::min<size_t>(len - off, 16u * 1024u));
            const Result rc = sslConnectionWrite(&t.conn, data + off, chunk, &sent);
            if (R_FAILED(rc) || sent == 0) {
                error = "SSL write fallo";
                return false;
            }
            off += sent;
        } else {
            const ssize_t n = send(t.fd, data + off, len - off, 0);
            if (n < 0) {
                if (errno == EINTR || errno == EAGAIN) continue;
                error = std::string("send fallo: ") + std::strerror(errno);
                return false;
            }
            if (n == 0) {
                error = "send devolvio 0";
                return false;
            }
            off += static_cast<size_t>(n);
        }
    }
    return true;
}

// Returns >0 bytes read, 0 on orderly close, -1 on error/timeout.
ssize_t switch_recv_some(SwitchTransport& t, char* buf, size_t max, Clock::time_point deadline,
                         std::string& error) {
    if (t.tls) {
        s32 pending = 0;
        if (R_SUCCEEDED(sslConnectionPending(&t.conn, &pending)) && pending > 0) {
            // Data already decrypted/buffered by the SSL service: read returns immediately.
        } else if (!wait_socket(t.fd, false, deadline, error)) {
            return -1;
        }
        u32 got = 0;
        const Result rc = sslConnectionRead(&t.conn, buf, static_cast<u32>(std::min<size_t>(max, 16u * 1024u)), &got);
        if (R_FAILED(rc)) {
            error = "SSL read fallo";
            return -1;
        }
        return static_cast<ssize_t>(got);
    }
    for (;;) {
        if (!wait_socket(t.fd, false, deadline, error)) return -1;
        const ssize_t n = recv(t.fd, buf, max, 0);
        if (n < 0) {
            if (errno == EINTR) continue;
            error = std::string("recv fallo: ") + std::strerror(errno);
            return -1;
        }
        return n;
    }
}

bool decode_chunked(const std::string& raw, size_t& consumed, std::string& body, bool& done) {
    consumed = 0;
    body.clear();
    done = false;
    for (;;) {
        const size_t lineEnd = raw.find("\r\n", consumed);
        if (lineEnd == std::string::npos) return true; // need more data
        const std::string sizeStr = raw.substr(consumed, lineEnd - consumed);
        char* endp = nullptr;
        const unsigned long chunk = std::strtoul(sizeStr.c_str(), &endp, 16);
        if (endp == sizeStr.c_str()) return false;
        size_t pos = lineEnd + 2;
        if (chunk == 0) {
            done = true; // trailing headers ignored; body is complete
            consumed = pos;
            return true;
        }
        if (raw.size() < pos + chunk + 2) return true; // wait for full chunk + CRLF
        if (body.size() + chunk > kMaxBodyBytes) return false;
        body.append(raw, pos, chunk);
        pos += chunk;
        if (raw.compare(pos, 2, "\r\n") != 0) return false;
        consumed = pos + 2;
    }
}

HttpResult switch_http_request(const std::string& method, const ParsedUrl& url, const std::string& body,
                               const std::string& content_type, const std::string& user_agent, int timeout_ms) {
    HttpResult res;
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
    SwitchTransport t;
    t.fd = switch_tcp_connect(url, timeout_ms, res.error);
    if (t.fd < 0) return res;
    if (url.https && !switch_ssl_open(t, url, res.error)) return res;

    const std::string wire = build_request(method, url, body, content_type, user_agent);
    if (!switch_send_all(t, wire.data(), wire.size(), deadline, res.error)) return res;

    std::string buf;
    buf.reserve(8192);
    size_t hdrEnd = std::string::npos;
    char tmp[8192];
    while (hdrEnd == std::string::npos) {
        if (buf.size() >= kMaxHeaderBytes) {
            res.error = "cabeceras HTTP demasiado grandes";
            return res;
        }
        const ssize_t n = switch_recv_some(t, tmp, sizeof(tmp), deadline, res.error);
        if (n < 0) return res;
        if (n == 0) {
            res.error = "la conexion se cerro antes de las cabeceras";
            return res;
        }
        buf.append(tmp, static_cast<size_t>(n));
        hdrEnd = buf.find("\r\n\r\n");
    }
    const size_t bodyStart = hdrEnd + 4;
    const std::string headers = buf.substr(0, bodyStart);
    res.status = parse_status_line(headers);
    if (res.status <= 0) {
        res.error = "respuesta HTTP invalida";
        return res;
    }

    const std::string transfer = lower_copy(header_value(headers, "Transfer-Encoding"));
    const bool chunked = transfer.find("chunked") != std::string::npos;
    const std::string cl = header_value(headers, "Content-Length");
    const long long content_length = cl.empty() ? -1 : std::atoll(cl.c_str());

    std::string rawBody = buf.substr(bodyStart);
    buf.clear();
    buf.shrink_to_fit();

    if (chunked) {
        for (;;) {
            size_t consumed = 0;
            bool done = false;
            if (!decode_chunked(rawBody, consumed, res.body, done)) {
                res.error = "respuesta chunked invalida";
                return res;
            }
            if (done) break;
            if (consumed > 0) rawBody.erase(0, consumed);
            if (rawBody.size() > kMaxBodyBytes + 128) {
                res.error = "respuesta HTTP demasiado grande";
                return res;
            }
            const ssize_t n = switch_recv_some(t, tmp, sizeof(tmp), deadline, res.error);
            if (n <= 0) {
                res.error = "conexion cerrada durante respuesta chunked";
                return res;
            }
            rawBody.append(tmp, static_cast<size_t>(n));
        }
    } else if (content_length >= 0) {
        if (static_cast<size_t>(content_length) > kMaxBodyBytes) {
            res.error = "respuesta HTTP demasiado grande";
            return res;
        }
        while (rawBody.size() < static_cast<size_t>(content_length)) {
            const ssize_t n = switch_recv_some(t, tmp, sizeof(tmp), deadline, res.error);
            if (n <= 0) {
                res.error = "conexion cerrada antes de completar el cuerpo";
                return res;
            }
            rawBody.append(tmp, static_cast<size_t>(n));
        }
        rawBody.resize(static_cast<size_t>(content_length));
        res.body.swap(rawBody);
    } else {
        for (;;) {
            if (rawBody.size() > kMaxBodyBytes) {
                res.error = "respuesta HTTP demasiado grande";
                return res;
            }
            const ssize_t n = switch_recv_some(t, tmp, sizeof(tmp), deadline, res.error);
            if (n < 0) return res;
            if (n == 0) break;
            rawBody.append(tmp, static_cast<size_t>(n));
        }
        res.body.swap(rawBody);
    }
    res.ok = true;
    return res;
}

#endif

} // namespace

HttpResult http_request(const std::string& method_in, const std::string& url_in, const std::string& body,
                        const std::string& content_type, const std::string& user_agent, int timeout_ms) {
    HttpResult res;
    ParsedUrl url;
    if (!parse_url(url_in, url)) {
        res.error = "URL invalida";
        return res;
    }
    const std::string method = method_in.empty() ? (body.empty() ? "GET" : "POST") : method_in;
    if (timeout_ms <= 0) timeout_ms = 12000;

#if defined(_WIN32)
    return host_http_request(method, url, body, content_type, user_agent, timeout_ms);
#elif defined(__SWITCH__)
    return switch_http_request(method, url, body, content_type, user_agent, timeout_ms);
#else
    res.error = "HTTP no soportado en esta plataforma";
    return res;
#endif
}
