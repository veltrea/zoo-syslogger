//
//  SyslogSender.cpp — UDP / TCP transmission with a bounded TCP timeout.
//
#include "SyslogSender.h"

#include <cstring>
#include <string>

#if defined(_WIN32)
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <winsock2.h>
  #include <ws2tcpip.h>
  typedef SOCKET sock_t;
  #define ZS_INVALID_SOCK   INVALID_SOCKET
  #define ZS_CLOSE(s)       ::closesocket(s)
  #define ZS_SOCKERR        SOCKET_ERROR
#else
  #include <sys/types.h>
  #include <sys/socket.h>
  #include <sys/select.h>
  #include <netinet/in.h>
  #include <arpa/inet.h>
  #include <netdb.h>
  #include <unistd.h>
  #include <fcntl.h>
  #include <errno.h>
  typedef int sock_t;
  #define ZS_INVALID_SOCK   (-1)
  #define ZS_CLOSE(s)       ::close(s)
  #define ZS_SOCKERR        (-1)
#endif

namespace zsys {
namespace {

std::string LastErrText() {
#if defined(_WIN32)
    int e = WSAGetLastError();
    return "winsock error " + std::to_string(e);
#else
    return std::string(std::strerror(errno));
#endif
}

bool SetNonBlocking(sock_t s, bool on) {
#if defined(_WIN32)
    u_long mode = on ? 1 : 0;
    return ioctlsocket(s, FIONBIO, &mode) == 0;
#else
    int flags = fcntl(s, F_GETFL, 0);
    if (flags < 0) return false;
    if (on) flags |= O_NONBLOCK; else flags &= ~O_NONBLOCK;
    return fcntl(s, F_SETFL, flags) == 0;
#endif
}

#if defined(_WIN32)
bool WouldBlockConnect() { return WSAGetLastError() == WSAEWOULDBLOCK; }
bool WouldBlockSend()    { int e = WSAGetLastError(); return e == WSAEWOULDBLOCK; }
#else
bool WouldBlockConnect() { return errno == EINPROGRESS || errno == EWOULDBLOCK; }
bool WouldBlockSend()    { return errno == EWOULDBLOCK || errno == EAGAIN; }
#endif

// Wait until `s` is writable (connect complete / send room), or timeout.
// Returns 1 ready, 0 timeout, -1 error.
int WaitWritable(sock_t s, int timeoutMs) {
    fd_set wfds;
    FD_ZERO(&wfds);
    FD_SET(s, &wfds);
    struct timeval tv;
    tv.tv_sec  = timeoutMs / 1000;
    tv.tv_usec = (timeoutMs % 1000) * 1000;
#if defined(_WIN32)
    int n = select(0, nullptr, &wfds, nullptr, &tv);
    if (n == ZS_SOCKERR) return -1;
#else
    int n = select((int)s + 1, nullptr, &wfds, nullptr, &tv);
    if (n < 0) return -1;
#endif
    return n == 0 ? 0 : 1;
}

int SocketSoError(sock_t s) {
    int err = 0;
#if defined(_WIN32)
    int len = sizeof(err);
    if (getsockopt(s, SOL_SOCKET, SO_ERROR, (char*)&err, &len) != 0) return -1;
#else
    socklen_t len = sizeof(err);
    if (getsockopt(s, SOL_SOCKET, SO_ERROR, &err, &len) != 0) return -1;
#endif
    return err;
}

} // namespace

bool NetInit() {
#if defined(_WIN32)
    WSADATA wsa;
    return WSAStartup(MAKEWORD(2, 2), &wsa) == 0;
#else
    return true;
#endif
}

void NetCleanup() {
#if defined(_WIN32)
    WSACleanup();
#endif
}

SendError SendUDP(const std::string& host, int port, const std::string& payload,
                  std::string& detail) {
    struct addrinfo hints;
    std::memset(&hints, 0, sizeof(hints));
    hints.ai_family   = AF_UNSPEC;
    hints.ai_socktype = SOCK_DGRAM;
    hints.ai_protocol = IPPROTO_UDP;

    struct addrinfo* res = nullptr;
    const std::string portStr = std::to_string(port);
    int gai = getaddrinfo(host.c_str(), portStr.c_str(), &hints, &res);
    if (gai != 0 || !res) {
        detail = "getaddrinfo: " + std::string(gai_strerror(gai));
        return SendError::Resolve;
    }

    SendError rc = SendError::Socket;
    for (struct addrinfo* ai = res; ai; ai = ai->ai_next) {
        sock_t s = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (s == ZS_INVALID_SOCK) { rc = SendError::Socket; detail = LastErrText(); continue; }

#if defined(_WIN32)
        int sent = sendto(s, payload.data(), (int)payload.size(), 0,
                          ai->ai_addr, (int)ai->ai_addrlen);
#else
        ssize_t sent = sendto(s, payload.data(), payload.size(), 0,
                              ai->ai_addr, ai->ai_addrlen);
#endif
        if (sent == ZS_SOCKERR) { rc = SendError::Send; detail = LastErrText(); ZS_CLOSE(s); continue; }

        ZS_CLOSE(s);
        freeaddrinfo(res);
        detail.clear();
        return SendError::None;
    }

    freeaddrinfo(res);
    return rc;
}

SendError SendTCP(const std::string& host, int port, const std::string& payload,
                  int timeoutMs, std::string& detail) {
    if (timeoutMs <= 0) timeoutMs = 500;

    struct addrinfo hints;
    std::memset(&hints, 0, sizeof(hints));
    hints.ai_family   = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;

    struct addrinfo* res = nullptr;
    const std::string portStr = std::to_string(port);
    int gai = getaddrinfo(host.c_str(), portStr.c_str(), &hints, &res);
    if (gai != 0 || !res) {
        detail = "getaddrinfo: " + std::string(gai_strerror(gai));
        return SendError::Resolve;
    }

    SendError rc = SendError::Socket;
    for (struct addrinfo* ai = res; ai; ai = ai->ai_next) {
        sock_t s = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (s == ZS_INVALID_SOCK) { rc = SendError::Socket; detail = LastErrText(); continue; }

        if (!SetNonBlocking(s, true)) {
            rc = SendError::Socket; detail = "set non-blocking failed"; ZS_CLOSE(s); continue;
        }

        int cr = connect(s, ai->ai_addr,
#if defined(_WIN32)
                         (int)ai->ai_addrlen
#else
                         ai->ai_addrlen
#endif
        );
        if (cr == ZS_SOCKERR) {
            if (!WouldBlockConnect()) {
                rc = SendError::Connect; detail = "connect: " + LastErrText(); ZS_CLOSE(s); continue;
            }
            int w = WaitWritable(s, timeoutMs);
            if (w == 0)  { rc = SendError::Timeout; detail = "connect timed out"; ZS_CLOSE(s); continue; }
            if (w < 0)   { rc = SendError::Connect; detail = "select: " + LastErrText(); ZS_CLOSE(s); continue; }
            int soerr = SocketSoError(s);
            if (soerr != 0) { rc = SendError::Connect; detail = "connect failed (SO_ERROR)"; ZS_CLOSE(s); continue; }
        }

        // Send all bytes, honoring the timeout on each blocked write.
        size_t off = 0;
        bool ok = true;
        while (off < payload.size()) {
#if defined(_WIN32)
            int n = send(s, payload.data() + off, (int)(payload.size() - off), 0);
#else
            ssize_t n = send(s, payload.data() + off, payload.size() - off, 0);
#endif
            if (n == ZS_SOCKERR) {
                if (WouldBlockSend()) {
                    int w = WaitWritable(s, timeoutMs);
                    if (w == 0)  { rc = SendError::Timeout; detail = "send timed out"; ok = false; break; }
                    if (w < 0)   { rc = SendError::Send; detail = "select: " + LastErrText(); ok = false; break; }
                    continue;
                }
                rc = SendError::Send; detail = "send: " + LastErrText(); ok = false; break;
            }
            off += (size_t)n;
        }

        if (!ok) { ZS_CLOSE(s); continue; }

        ZS_CLOSE(s);
        freeaddrinfo(res);
        detail.clear();
        return SendError::None;
    }

    freeaddrinfo(res);
    return rc;
}

} // namespace zsys
