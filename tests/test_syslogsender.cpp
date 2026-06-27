//
//  test_syslogsender.cpp — loopback round-trip tests for the UDP / TCP sender.
//
//  Binds an ephemeral receiver on 127.0.0.1, sends through SyslogSender, and
//  checks the bytes arrive intact. Also checks that the bounded TCP connect does
//  not hang on an unreachable host. No FileMaker.
//
#include "../Source/SyslogSender.h"
#include "../Source/SyslogMessage.h"
#include "../Source/Options.h"

#include <atomic>
#include <chrono>
#include <iostream>
#include <string>
#include <thread>

#if defined(_WIN32)
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <winsock2.h>
  #include <ws2tcpip.h>
  typedef SOCKET sock_t;
  #define ZS_INVALID   INVALID_SOCKET
  #define ZS_CLOSE(s)  ::closesocket(s)
#else
  #include <sys/socket.h>
  #include <netinet/in.h>
  #include <arpa/inet.h>
  #include <unistd.h>
  #include <cstring>
  typedef int sock_t;
  #define ZS_INVALID   (-1)
  #define ZS_CLOSE(s)  ::close(s)
#endif

using zsys::SendError;

static int g_fail = 0;
static void okTrue ( bool cond, const char* label )
{
    if ( cond ) std::cout << "  ok   " << label << "\n";
    else { std::cout << "  FAIL " << label << "\n"; ++g_fail; }
}

// Bind a UDP socket to 127.0.0.1:0 and report the chosen port.
static sock_t makeUdpReceiver ( int& port )
{
    sock_t s = socket ( AF_INET, SOCK_DGRAM, 0 );
    if ( s == ZS_INVALID ) return ZS_INVALID;
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl ( INADDR_LOOPBACK );
    a.sin_port = 0;
    if ( bind ( s, (sockaddr*) &a, sizeof ( a ) ) != 0 ) { ZS_CLOSE ( s ); return ZS_INVALID; }
    sockaddr_in got{};
#if defined(_WIN32)
    int len = sizeof ( got );
#else
    socklen_t len = sizeof ( got );
#endif
    getsockname ( s, (sockaddr*) &got, &len );
    port = ntohs ( got.sin_port );

    // 2s receive timeout so a lost datagram fails the test rather than hanging.
#if defined(_WIN32)
    DWORD tv = 2000;
    setsockopt ( s, SOL_SOCKET, SO_RCVTIMEO, (const char*) &tv, sizeof ( tv ) );
#else
    timeval tv{ 2, 0 };
    setsockopt ( s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof ( tv ) );
#endif
    return s;
}

static sock_t makeTcpListener ( int& port )
{
    sock_t s = socket ( AF_INET, SOCK_STREAM, 0 );
    if ( s == ZS_INVALID ) return ZS_INVALID;
    int yes = 1;
    setsockopt ( s, SOL_SOCKET, SO_REUSEADDR, (const char*) &yes, sizeof ( yes ) );
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl ( INADDR_LOOPBACK );
    a.sin_port = 0;
    if ( bind ( s, (sockaddr*) &a, sizeof ( a ) ) != 0 ) { ZS_CLOSE ( s ); return ZS_INVALID; }
    if ( listen ( s, 1 ) != 0 ) { ZS_CLOSE ( s ); return ZS_INVALID; }
    sockaddr_in got{};
#if defined(_WIN32)
    int len = sizeof ( got );
#else
    socklen_t len = sizeof ( got );
#endif
    getsockname ( s, (sockaddr*) &got, &len );
    port = ntohs ( got.sin_port );
    return s;
}

// ---------------------------------------------------------------------------

static void test_udp ()
{
    std::cout << "[UDP round-trip]\n";
    int port = 0;
    sock_t r = makeUdpReceiver ( port );
    okTrue ( r != ZS_INVALID && port > 0, "udp receiver bound" );
    if ( r == ZS_INVALID ) return;

    zsys::Options o; o.hostname = "loopback";
    const std::string frame = zsys::BuildFrame ( "日本語 UDP テスト", 6, 16, o,
                                                 "2026-06-26T12:00:00.000+09:00" );
    std::string detail;
    SendError err = zsys::SendUDP ( "127.0.0.1", port, frame, detail );
    okTrue ( err == SendError::None, "SendUDP returns None" );

    char buf[4096];
#if defined(_WIN32)
    int n = recv ( r, buf, (int) sizeof ( buf ), 0 );
#else
    ssize_t n = recv ( r, buf, sizeof ( buf ), 0 );
#endif
    okTrue ( n > 0 && std::string ( buf, (size_t) ( n > 0 ? n : 0 ) ) == frame,
             "received datagram == frame (BOM + UTF-8 intact)" );
    ZS_CLOSE ( r );
}

static void test_tcp ()
{
    std::cout << "[TCP round-trip (octet counting)]\n";
    int port = 0;
    sock_t l = makeTcpListener ( port );
    okTrue ( l != ZS_INVALID && port > 0, "tcp listener bound" );
    if ( l == ZS_INVALID ) return;

    std::string received;
    std::atomic<bool> accepted { false };
    std::thread server ( [&] () {
        sock_t c = accept ( l, nullptr, nullptr );
        if ( c == ZS_INVALID ) return;
        accepted = true;
        char buf[1024];
        for ( ;; ) {
#if defined(_WIN32)
            int n = recv ( c, buf, (int) sizeof ( buf ), 0 );
#else
            ssize_t n = recv ( c, buf, sizeof ( buf ), 0 );
#endif
            if ( n <= 0 ) break;            // sender closes after the frame -> EOF
            received.append ( buf, (size_t) n );
        }
        ZS_CLOSE ( c );
    } );

    zsys::Options o; o.hostname = "loopback"; o.tcp = true;
    const std::string frame = zsys::BuildFrame ( "注文処理に失敗 #12345", 3, 19, o,
                                                 "2026-06-26T12:00:00.000+09:00" );
    const std::string payload = zsys::OctetCountFrame ( frame );

    std::string detail;
    SendError err = zsys::SendTCP ( "127.0.0.1", port, payload, 1000, detail );
    okTrue ( err == SendError::None, "SendTCP returns None" );

    server.join ();
    okTrue ( accepted.load (), "server accepted connection" );
    okTrue ( received == payload, "received == octet-counted payload" );
    ZS_CLOSE ( l );
}

static void test_tcp_refused ()
{
    std::cout << "[TCP connection refused]\n";
    // Bind+close to obtain a very-likely-closed port, then connect to it.
    int port = 0;
    sock_t tmp = makeTcpListener ( port );
    if ( tmp != ZS_INVALID ) ZS_CLOSE ( tmp );   // port now closed

    std::string detail;
    auto t0 = std::chrono::steady_clock::now ();
    SendError err = zsys::SendTCP ( "127.0.0.1", port, "11 hello world", 1000, detail );
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds> (
                  std::chrono::steady_clock::now () - t0 ).count ();
    okTrue ( err == SendError::Connect || err == SendError::Timeout,
             "closed port => Connect/Timeout error" );
    okTrue ( ms < 1500, "refused connect returns promptly" );
}

static void test_tcp_timeout ()
{
    std::cout << "[TCP bounded connect (unreachable host)]\n";
    // 192.0.2.1 is TEST-NET-1 (RFC 5737): reserved, typically unroutable.
    std::string detail;
    auto t0 = std::chrono::steady_clock::now ();
    SendError err = zsys::SendTCP ( "192.0.2.1", 514, "11 hello world", 300, detail );
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds> (
                  std::chrono::steady_clock::now () - t0 ).count ();
    // Either it times out (dropped) or the network rejects it (Connect/Resolve);
    // the contract under test is that it never blocks the caller for long.
    okTrue ( err != SendError::None, "unreachable host => error" );
    okTrue ( ms < 3000, "bounded connect did not hang (<3s)" );
    std::cout << "       (elapsed " << ms << " ms, err=" << (int) err << ")\n";
}

int main ()
{
    if ( !zsys::NetInit () ) { std::cerr << "NetInit failed\n"; return 2; }

    test_udp ();
    test_tcp ();
    test_tcp_refused ();
    test_tcp_timeout ();

    zsys::NetCleanup ();

    std::cout << "\n";
    if ( g_fail == 0 ) { std::cout << "ALL PASSED\n"; return 0; }
    std::cout << g_fail << " FAILED\n";
    return 1;
}
