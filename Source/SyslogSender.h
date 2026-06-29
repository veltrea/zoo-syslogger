//
//  SyslogSender.h — UDP / TCP transmission (POSIX sockets / Winsock2).
//
//  No FMWrapper. The TCP path uses a bounded, non-blocking connect+send so a
//  dead host can never freeze the FileMaker UI. UDP is fire-and-forget. The
//  payload handed to SendTCP must already carry the RFC 6587 octet-count prefix
//  (the caller builds it with SyslogMessage::OctetCountFrame); SendUDP takes the
//  raw RFC 5424 frame.
//
#ifndef ZOOSYSLOGGER_SYSLOGSENDER_H
#define ZOOSYSLOGGER_SYSLOGSENDER_H

#include <string>

namespace zsys {

// Maps 1:1 onto the SPEC §8 error codes returned by zoo_syslog_Send.
enum class SendError {
    None          = 0,
    Resolve       = 2,   // getaddrinfo failed
    Socket        = 3,   // socket() failed
    Connect       = 4,   // TCP connect failed
    Send          = 5,   // send/sendto failed
    Timeout       = 6,   // TCP connect/send timed out
};

// Process-wide network init/cleanup. No-op on POSIX; WSAStartup/WSACleanup on
// Windows. Call NetInit() from kFMXT_Init and NetCleanup() from kFMXT_Shutdown.
bool NetInit();
void NetCleanup();

// One UDP datagram to host:port. `detail` receives a human-readable reason on
// failure (-> Get(LastExternalErrorDetail)).
SendError SendUDP(const std::string& host, int port, const std::string& payload,
                  std::string& detail);

// TCP send of an already-octet-counted payload, with a bounded connect/send
// timeout in milliseconds. The socket is closed after sending.
SendError SendTCP(const std::string& host, int port, const std::string& payload,
                  int timeoutMs, std::string& detail);

} // namespace zsys

#endif // ZOOSYSLOGGER_SYSLOGSENDER_H
