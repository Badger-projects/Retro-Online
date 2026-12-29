// Small cross-platform FTP server (Switch POSIX sockets / Windows Winsock).
// Supported: USER/PASS (any user, anonymous friendly), SYST, FEAT, OPTS,
// TYPE, PWD, CWD, CDUP, MKD, RMD, DELE, RNFR/RNTO, SIZE, MDTM, PASV, EPSV,
// LIST, NLST, RETR, STOR, REST (RETR), NOOP, QUIT. Passive mode only.
#include "ftp_server.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <direct.h>
#include <sys/stat.h>
#define FTP_CLOSE_SOCKET closesocket
#else
#include <arpa/inet.h>
#include <dirent.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#define FTP_CLOSE_SOCKET ::close
#endif

#include "fs_utils.h"

#ifndef S_ISDIR
#define S_ISDIR(m) (((m) & S_IFMT) == S_IFDIR)
#endif

namespace {

constexpr uint16_t kFtpDefaultPort = 5000;
constexpr size_t kTransferBuf = 32 * 1024;

int makeDir(const std::string& path) {
#ifdef _WIN32
    return _mkdir(path.c_str());
#else
    return mkdir(path.c_str(), 0777);
#endif
}

int removeDir(const std::string& path) {
#ifdef _WIN32
    return _rmdir(path.c_str());
#else
    return rmdir(path.c_str());
#endif
}

bool waitReadable(int fd, int timeoutMs) {
    if (fd < 0) return false;
    fd_set set;
    FD_ZERO(&set);
    FD_SET(fd, &set);
    timeval tv;
    tv.tv_sec = timeoutMs / 1000;
    tv.tv_usec = (timeoutMs % 1000) * 1000;
#ifdef _WIN32
    int rc = select(0, &set, nullptr, nullptr, &tv);
#else
    int rc = select(fd + 1, &set, nullptr, nullptr, &tv);
#endif
    return rc > 0 && FD_ISSET(fd, &set);
}

bool sendAll(int fd, const char* data, size_t len) {
    size_t off = 0;
    while (off < len) {
        int n = ::send(fd, data + off, static_cast<int>(len - off), 0);
        if (n <= 0) return false;
        off += static_cast<size_t>(n);
    }
    return true;
}

bool sendAll(int fd, const std::string& s) { return sendAll(fd, s.data(), s.size()); }

std::string upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

// Resolves an FTP path against the current directory, clamping ".." at "/".
std::string resolveFtpPath(const std::string& cwd, const std::string& arg) {
    std::string clean = arg;
    for (char& c : clean) {
        if (c == '\\') c = '/';
    }
    std::string raw;
    if (clean.empty()) raw = cwd;
    else if (clean[0] == '/') raw = clean;
    else raw = (cwd == "/" ? "/" : cwd + "/") + clean;
    std::vector<std::string> parts;
    size_t i = 0;
    while (i < raw.size()) {
        size_t j = raw.find('/', i);
        if (j == std::string::npos) j = raw.size();
        std::string seg = raw.substr(i, j - i);
        if (seg == "..") {
            if (!parts.empty()) parts.pop_back();
        } else if (!seg.empty() && seg != ".") {
            parts.push_back(seg);
        }
        i = j + 1;
    }
    std::string out;
    for (const std::string& p : parts) out += "/" + p;
    return out.empty() ? "/" : out;
}

std::string parentFtpPath(const std::string& p) {
    if (p == "/" || p.empty()) return "/";
    size_t slash = p.rfind('/');
    if (slash == std::string::npos || slash == 0) return "/";
    return p.substr(0, slash);
}

std::string baseName(const std::string& p) {
    if (p == "/") return "/";
    size_t slash = p.rfind('/');
    return slash == std::string::npos ? p : p.substr(slash + 1);
}

std::string formatMdtm(time_t t) {
    struct tm tmv;
#ifdef _WIN32
    gmtime_s(&tmv, &t);
#else
    gmtime_r(&t, &tmv);
#endif
    char buf[32];
    snprintf(buf, sizeof(buf), "%04d%02d%02d%02d%02d%02d", tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday,
             tmv.tm_hour, tmv.tm_min, tmv.tm_sec);
    return buf;
}

}  // namespace

struct FtpServer::Impl {
    std::atomic<bool> stop{false};
    std::atomic<bool> running{false};
    std::thread thread;
    int listenFd = -1;
    uint16_t port = kFtpDefaultPort;
    std::string rootPrefix; // always ends with '/'
    mutable std::mutex errMutex;
    std::string lastError;

    void setError(const std::string& e) {
        std::lock_guard<std::mutex> lk(errMutex);
        lastError = e;
    }

    std::string fsPath(const std::string& ftpPath) const {
        if (ftpPath == "/" || ftpPath.empty()) return rootPrefix;
        return rootPrefix + ftpPath.substr(1);
    }

    bool readLine(int fd, std::string& buffer, std::string& line) {
        for (;;) {
            size_t nl = buffer.find('\n');
            if (nl != std::string::npos) {
                line = buffer.substr(0, nl);
                buffer.erase(0, nl + 1);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                return true;
            }
            if (stop.load()) return false;
            if (!waitReadable(fd, 250)) continue;
            char tmp[1024];
            int n = ::recv(fd, tmp, sizeof(tmp), 0);
            if (n <= 0) return false;
            buffer.append(tmp, static_cast<size_t>(n));
            if (buffer.size() > 8192) buffer.clear();
        }
    }

    int openDataListener() {
        int fd = static_cast<int>(::socket(AF_INET, SOCK_STREAM, 0));
        if (fd < 0) return -1;
        int one = 1;
        ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&one), sizeof(one));
        sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
        addr.sin_port = 0;
        if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 || ::listen(fd, 1) != 0) {
            FTP_CLOSE_SOCKET(fd);
            return -1;
        }
        return fd;
    }

    int acceptData(int dataFd) {
        if (dataFd < 0) return -1;
        for (int waited = 0; waited < 10000 && !stop.load(); waited += 200) {
            if (waitReadable(dataFd, 200)) {
                int c = static_cast<int>(::accept(dataFd, nullptr, nullptr));
                return c;
            }
        }
        return -1;
    }

    void sendReply(int fd, const std::string& s) { sendAll(fd, s + "\r\n"); }

    bool sendFile(int dataFd, FILE* f) {
        std::vector<char> buf(kTransferBuf);
        for (;;) {
            if (stop.load()) return false;
            size_t n = fread(buf.data(), 1, buf.size(), f);
            if (n > 0 && !sendAll(dataFd, buf.data(), n)) return false;
            if (n < buf.size()) return ferror(f) == 0;
        }
    }

    bool receiveFile(int dataFd, FILE* f) {
        std::vector<char> buf(kTransferBuf);
        for (;;) {
            if (stop.load()) return false;
            if (!waitReadable(dataFd, 500)) continue;
            int n = ::recv(dataFd, buf.data(), static_cast<int>(buf.size()), 0);
            if (n <= 0) return n == 0;
            if (fwrite(buf.data(), 1, static_cast<size_t>(n), f) != static_cast<size_t>(n)) return false;
        }
    }

    std::string listDirectory(const std::string& ftpPath, bool namesOnly) {
        std::string out;
        struct stat st;
        std::string fs = fsPath(ftpPath);
        if (::stat(fs.c_str(), &st) != 0) return out;
        auto appendEntry = [&](const std::string& name, const struct stat& s) {
            if (namesOnly) {
                out += name + "\r\n";
            } else {
                char line[1200];
                bool dir = S_ISDIR(s.st_mode);
                snprintf(line, sizeof(line), "%s 1 owner group %12lld Jan 01 00:00 %s\r\n",
                         dir ? "drwxr-xr-x" : "-rw-r--r--", static_cast<long long>(s.st_size), name.c_str());
                out += line;
            }
        };
        if (!S_ISDIR(st.st_mode)) {
            appendEntry(baseName(ftpPath), st);
            return out;
        }
#ifdef _WIN32
        // MinGW's UCRT runtime has no dirent.h; use the Win32 find API instead.
        std::string pattern = fs;
        if (pattern.empty() || (pattern.back() != '/' && pattern.back() != '\\')) pattern += '/';
        pattern += '*';
        WIN32_FIND_DATAA fd;
        HANDLE h = FindFirstFileA(pattern.c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) return out;
        do {
            std::string name = fd.cFileName;
            if (name == "." || name == "..") continue;
            std::string child = fs;
            if (child.empty() || (child.back() != '/' && child.back() != '\\')) child += '/';
            child += name;
            struct stat cst;
            if (::stat(child.c_str(), &cst) != 0) continue;
            appendEntry(name, cst);
        } while (FindNextFileA(h, &fd));
        FindClose(h);
#else
        DIR* d = opendir(fs.c_str());
        if (!d) return out;
        struct dirent* de;
        while ((de = readdir(d)) != nullptr) {
            std::string name = de->d_name;
            if (name == "." || name == "..") continue;
            std::string child = fs;
            if (child.empty() || child.back() != '/') child += '/';
            child += name;
            struct stat cst;
            if (::stat(child.c_str(), &cst) != 0) continue;
            appendEntry(name, cst);
        }
        closedir(d);
#endif
        return out;
    }

    void handleClient(int cfd) {
        std::string cwd = "/";
        std::string inBuf;
        std::string renameFrom;
        int pasvFd = -1;
        long long restOffset = 0;
        sendReply(cfd, "220 Retro Online FTP listo");
        auto closePasv = [&]() {
            if (pasvFd >= 0) {
                FTP_CLOSE_SOCKET(pasvFd);
                pasvFd = -1;
            }
        };
        std::string line;
        while (!stop.load() && readLine(cfd, inBuf, line)) {
            // Split command and argument.
            size_t sp = line.find(' ');
            std::string cmd = upper(sp == std::string::npos ? line : line.substr(0, sp));
            std::string arg = sp == std::string::npos ? "" : trim(line.substr(sp + 1));
            if (cmd.empty()) continue;
            if (cmd == "QUIT") {
                sendReply(cfd, "221 Hasta luego");
                break;
            }
            if (cmd == "USER") {
                sendReply(cfd, "331 Contrasena no requerida, envia PASS");
            } else if (cmd == "PASS" || cmd == "ACCT") {
                sendReply(cfd, "230 Sesion iniciada");
            } else if (cmd == "SYST") {
                sendReply(cfd, "215 UNIX Type: L8");
            } else if (cmd == "FEAT") {
                sendReply(cfd, "211-Features:\r\n UTF8\r\n PASV\r\n EPSV\r\n SIZE\r\n MDTM\r\n REST STREAM\r\n211 End");
            } else if (cmd == "OPTS") {
                sendReply(cfd, "200 OK");
            } else if (cmd == "TYPE" || cmd == "MODE" || cmd == "STRU") {
                sendReply(cfd, "200 OK");
            } else if (cmd == "NOOP") {
                sendReply(cfd, "200 OK");
            } else if (cmd == "CLNT") {
                sendReply(cfd, "200 OK");
            } else if (cmd == "PWD" || cmd == "XPWD") {
                sendReply(cfd, "257 \"" + cwd + "\" es el directorio actual");
            } else if (cmd == "CWD" || cmd == "XCWD") {
                std::string target = resolveFtpPath(cwd, arg);
                struct stat st;
                if (::stat(fsPath(target).c_str(), &st) == 0 && S_ISDIR(st.st_mode)) {
                    cwd = target;
                    sendReply(cfd, "250 Directorio cambiado");
                } else {
                    sendReply(cfd, "550 No existe el directorio");
                }
            } else if (cmd == "CDUP" || cmd == "XCUP") {
                cwd = parentFtpPath(cwd);
                sendReply(cfd, "250 Directorio cambiado");
            } else if (cmd == "MKD" || cmd == "XMKD") {
                std::string target = resolveFtpPath(cwd, arg);
                if (arg.empty() || target == "/") {
                    sendReply(cfd, "550 Nombre invalido");
                } else if (makeDir(fsPath(target)) == 0) {
                    sendReply(cfd, "257 \"" + target + "\" creado");
                } else {
                    sendReply(cfd, "550 No se pudo crear el directorio");
                }
            } else if (cmd == "RMD" || cmd == "XRMD") {
                std::string target = resolveFtpPath(cwd, arg);
                if (target == "/") sendReply(cfd, "550 No permitido");
                else if (removeDir(fsPath(target)) == 0) sendReply(cfd, "250 Directorio eliminado");
                else sendReply(cfd, "550 No se pudo eliminar");
            } else if (cmd == "DELE") {
                std::string target = resolveFtpPath(cwd, arg);
                if (target != "/" && ::remove(fsPath(target).c_str()) == 0) sendReply(cfd, "250 Archivo eliminado");
                else sendReply(cfd, "550 No se pudo eliminar");
            } else if (cmd == "RNFR") {
                std::string target = resolveFtpPath(cwd, arg);
                struct stat st;
                if (::stat(fsPath(target).c_str(), &st) == 0) {
                    renameFrom = target;
                    sendReply(cfd, "350 Listo para RNTO");
                } else {
                    sendReply(cfd, "550 No existe el origen");
                }
            } else if (cmd == "RNTO") {
                if (renameFrom.empty()) {
                    sendReply(cfd, "503 Falta RNFR");
                } else {
                    std::string target = resolveFtpPath(cwd, arg);
                    if (::rename(fsPath(renameFrom).c_str(), fsPath(target).c_str()) == 0) sendReply(cfd, "250 Renombrado");
                    else sendReply(cfd, "550 No se pudo renombrar");
                    renameFrom.clear();
                }
            } else if (cmd == "SIZE") {
                std::string target = resolveFtpPath(cwd, arg);
                struct stat st;
                if (::stat(fsPath(target).c_str(), &st) == 0 && !S_ISDIR(st.st_mode))
                    sendReply(cfd, "213 " + std::to_string(static_cast<long long>(st.st_size)));
                else
                    sendReply(cfd, "550 No disponible");
            } else if (cmd == "MDTM") {
                std::string target = resolveFtpPath(cwd, arg);
                struct stat st;
                if (::stat(fsPath(target).c_str(), &st) == 0) sendReply(cfd, "213 " + formatMdtm(st.st_mtime));
                else sendReply(cfd, "550 No disponible");
            } else if (cmd == "REST") {
                restOffset = atoll(arg.c_str());
                sendReply(cfd, "350 Reiniciando en " + std::to_string(restOffset));
            } else if (cmd == "PASV" || cmd == "EPSV") {
                closePasv();
                pasvFd = openDataListener();
                if (pasvFd < 0) {
                    sendReply(cfd, "425 No se pudo abrir el canal de datos");
                    continue;
                }
                sockaddr_in local;
                socklen_t llen = sizeof(local);
                memset(&local, 0, sizeof(local));
                getsockname(cfd, reinterpret_cast<sockaddr*>(&local), &llen);
                sockaddr_in daddr;
                socklen_t dlen = sizeof(daddr);
                memset(&daddr, 0, sizeof(daddr));
                getsockname(pasvFd, reinterpret_cast<sockaddr*>(&daddr), &dlen);
                unsigned port = ntohs(daddr.sin_port);
                if (cmd == "EPSV") {
                    sendReply(cfd, "229 Entering Extended Passive Mode (|||" + std::to_string(port) + "|)");
                } else {
                    unsigned char* ip = reinterpret_cast<unsigned char*>(&local.sin_addr.s_addr);
                    if (local.sin_addr.s_addr == 0) ip[0] = 127, ip[1] = 0, ip[2] = 0, ip[3] = 1;
                    char buf[128];
                    snprintf(buf, sizeof(buf), "227 Entering Passive Mode (%u,%u,%u,%u,%u,%u)", ip[0], ip[1], ip[2],
                             ip[3], port / 256, port % 256);
                    sendReply(cfd, buf);
                }
            } else if (cmd == "PORT" || cmd == "EPRT") {
                sendReply(cfd, "502 Usa modo pasivo (PASV)");
            } else if (cmd == "LIST" || cmd == "NLST" || cmd == "MLSD") {
                if (cmd == "MLSD") {
                    sendReply(cfd, "502 Comando no soportado");
                    continue;
                }
                if (pasvFd < 0) {
                    sendReply(cfd, "425 Usa PASV primero");
                    continue;
                }
                std::string p = arg;
                // Ignore common "ls" flags such as -la / -l.
                while (!p.empty() && p[0] == '-') {
                    size_t sp2 = p.find(' ');
                    p = sp2 == std::string::npos ? "" : trim(p.substr(sp2 + 1));
                }
                std::string target = resolveFtpPath(cwd, p);
                std::string data = listDirectory(target, cmd == "NLST");
                sendReply(cfd, "150 Abriendo conexion de datos");
                int dataFd = acceptData(pasvFd);
                closePasv();
                if (dataFd < 0) {
                    sendReply(cfd, "425 No se pudo abrir la conexion de datos");
                    continue;
                }
                bool ok = sendAll(dataFd, data);
                FTP_CLOSE_SOCKET(dataFd);
                sendReply(cfd, ok ? "226 Listado enviado" : "426 Transferencia fallida");
            } else if (cmd == "RETR") {
                if (pasvFd < 0) {
                    sendReply(cfd, "425 Usa PASV primero");
                    continue;
                }
                std::string target = resolveFtpPath(cwd, arg);
                std::string fs = fsPath(target);
                struct stat st;
                if (::stat(fs.c_str(), &st) != 0 || S_ISDIR(st.st_mode)) {
                    closePasv();
                    sendReply(cfd, "550 Archivo no encontrado");
                    continue;
                }
                FILE* f = fopen(fs.c_str(), "rb");
                if (!f) {
                    closePasv();
                    sendReply(cfd, "550 No se pudo abrir el archivo");
                    continue;
                }
                if (restOffset > 0) fseek(f, static_cast<long>(restOffset), SEEK_SET);
                restOffset = 0;
                sendReply(cfd, "150 Abriendo conexion de datos");
                int dataFd = acceptData(pasvFd);
                closePasv();
                bool ok = false;
                if (dataFd >= 0) {
                    ok = sendFile(dataFd, f);
                    FTP_CLOSE_SOCKET(dataFd);
                }
                fclose(f);
                if (ok) fsx::log_msg("ftp: RETR %s (%lld bytes)", target.c_str(), static_cast<long long>(st.st_size));
                sendReply(cfd, ok ? "226 Transferencia completa" : "426 Transferencia fallida");
            } else if (cmd == "STOR" || cmd == "APPE") {
                if (pasvFd < 0) {
                    sendReply(cfd, "425 Usa PASV primero");
                    continue;
                }
                std::string target = resolveFtpPath(cwd, arg);
                if (target == "/") {
                    closePasv();
                    sendReply(cfd, "550 Nombre invalido");
                    continue;
                }
                FILE* f = fopen(fsPath(target).c_str(), cmd == "APPE" ? "ab" : "wb");
                if (!f) {
                    closePasv();
                    sendReply(cfd, "550 No se pudo crear el archivo");
                    continue;
                }
                sendReply(cfd, "150 Abriendo conexion de datos");
                int dataFd = acceptData(pasvFd);
                closePasv();
                bool ok = false;
                if (dataFd >= 0) {
                    ok = receiveFile(dataFd, f);
                    FTP_CLOSE_SOCKET(dataFd);
                }
                if (fclose(f) != 0) ok = false;
                struct stat doneSt;
                long long doneSize = (::stat(fsPath(target).c_str(), &doneSt) == 0) ? static_cast<long long>(doneSt.st_size) : -1;
                if (ok) fsx::log_msg("ftp: %s %s (%lld bytes)", cmd.c_str(), target.c_str(), doneSize);
                sendReply(cfd, ok ? "226 Transferencia completa" : "426 Transferencia fallida");
            } else {
                sendReply(cfd, "502 Comando no implementado");
            }
        }
        closePasv();
    }

    void worker() {
        while (!stop.load()) {
            if (!waitReadable(listenFd, 200)) continue;
            sockaddr_in peer;
            socklen_t plen = sizeof(peer);
            int cfd = static_cast<int>(::accept(listenFd, reinterpret_cast<sockaddr*>(&peer), &plen));
            if (cfd < 0) continue;
            if (stop.load()) {
                FTP_CLOSE_SOCKET(cfd);
                break;
            }
            char ip[32] = "?";
            inet_ntop(AF_INET, &peer.sin_addr, ip, sizeof(ip));
            fsx::log_msg("ftp: cliente conectado desde %s", ip);
            handleClient(cfd);
            FTP_CLOSE_SOCKET(cfd);
            fsx::log_msg("ftp: cliente desconectado");
        }
        if (listenFd >= 0) {
            FTP_CLOSE_SOCKET(listenFd);
            listenFd = -1;
        }
        running.store(false);
    }
};

FtpServer::FtpServer() = default;
FtpServer::~FtpServer() { stop(); }

bool FtpServer::start(uint16_t port, const std::string& rootDir) {
    stop();
    lastError_.clear();
    Impl* imp = new Impl();
    imp->port = port;
    std::string root = rootDir;
    for (char& c : root) {
        if (c == '\\') c = '/';
    }
    if (root.empty()) root = "/";
    if (root.back() != '/') root += '/';
    imp->rootPrefix = root;

    int fd = static_cast<int>(::socket(AF_INET, SOCK_STREAM, 0));
    if (fd < 0) {
        lastError_ = "socket() fallo";
        delete imp;
        return false;
    }
    int one = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&one), sizeof(one));
    sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port);
    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 || ::listen(fd, 4) != 0) {
        lastError_ = "No se pudo abrir el puerto " + std::to_string(port) + " (ocupado o sin red)";
        FTP_CLOSE_SOCKET(fd);
        delete imp;
        return false;
    }
    imp->listenFd = fd;
    imp->running.store(true);
    impl_ = imp;
    imp->thread = std::thread([imp]() { imp->worker(); });
    return true;
}

void FtpServer::stop() {
    if (!impl_) return;
    impl_->stop.store(true);
    if (impl_->thread.joinable()) impl_->thread.join();
    delete impl_;
    impl_ = nullptr;
}

bool FtpServer::running() const { return impl_ && impl_->running.load(); }
uint16_t FtpServer::port() const { return impl_ ? impl_->port : kFtpDefaultPort; }

std::string FtpServer::lastError() const { return lastError_; }
