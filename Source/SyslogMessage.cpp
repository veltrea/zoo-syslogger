//
//  SyslogMessage.cpp — RFC 5424 frame assembly.
//
#include "SyslogMessage.h"
#include "Variant.h"

#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>

#if defined(_WIN32)
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <winsock2.h>   // gethostname
#else
  #include <unistd.h>     // gethostname
#endif

namespace zsys {
namespace {

std::string Lower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

bool IsAllDigits(const std::string& s) {
    if (s.empty()) return false;
    size_t i = 0;
    if (s[0] == '+' ) i = 1;
    if (i >= s.size()) return false;
    for (; i < s.size(); ++i)
        if (!std::isdigit((unsigned char)s[i])) return false;
    return true;
}

// timegm() is non-standard on Windows; provide a portable equivalent.
std::time_t MkTimeUtc(std::tm* tmv) {
#if defined(_WIN32)
    return _mkgmtime(tmv);
#else
    return timegm(tmv);
#endif
}

} // namespace

bool ParseSeverity(const std::string& s, int& value) {
    std::string t = s;
    // trim
    while (!t.empty() && std::isspace((unsigned char)t.front())) t.erase(t.begin());
    while (!t.empty() && std::isspace((unsigned char)t.back()))  t.pop_back();
    if (t.empty()) { value = 6; return true; }  // default info

    if (IsAllDigits(t)) {
        long v = std::strtol(t.c_str(), nullptr, 10);
        if (v < 0 || v > 7) return false;
        value = (int)v;
        return true;
    }
    std::string n = Lower(t);
    if (n == "emerg"   || n == "emergency")     { value = 0; return true; }
    if (n == "alert")                           { value = 1; return true; }
    if (n == "crit"    || n == "critical")      { value = 2; return true; }
    if (n == "err"     || n == "error")         { value = 3; return true; }
    if (n == "warning" || n == "warn")          { value = 4; return true; }
    if (n == "notice")                          { value = 5; return true; }
    if (n == "info"    || n == "informational") { value = 6; return true; }
    if (n == "debug")                           { value = 7; return true; }
    return false;
}

bool ParseFacility(const std::string& s, int& value) {
    std::string t = s;
    while (!t.empty() && std::isspace((unsigned char)t.front())) t.erase(t.begin());
    while (!t.empty() && std::isspace((unsigned char)t.back()))  t.pop_back();
    if (t.empty()) { value = 16; return true; }  // default local0

    if (IsAllDigits(t)) {
        long v = std::strtol(t.c_str(), nullptr, 10);
        if (v < 0 || v > 23) return false;
        value = (int)v;
        return true;
    }
    std::string n = Lower(t);
    if (n == "kern"   || n == "kernel")   { value = 0;  return true; }
    if (n == "user")                      { value = 1;  return true; }
    if (n == "mail")                      { value = 2;  return true; }
    if (n == "daemon")                    { value = 3;  return true; }
    if (n == "auth")                      { value = 4;  return true; }
    if (n == "syslog")                    { value = 5;  return true; }
    if (n == "lpr")                       { value = 6;  return true; }
    if (n == "news")                      { value = 7;  return true; }
    if (n == "uucp")                      { value = 8;  return true; }
    if (n == "cron")                      { value = 9;  return true; }
    if (n == "authpriv")                  { value = 10; return true; }
    if (n == "ftp")                       { value = 11; return true; }
    if (n == "ntp")                       { value = 12; return true; }
    if (n == "security" || n == "audit")  { value = 13; return true; }
    if (n == "console")                   { value = 14; return true; }
    if (n == "solaris-cron")              { value = 15; return true; }
    // local0..local7 => 16..23
    if (n.size() == 6 && n.compare(0, 5, "local") == 0 &&
        n[5] >= '0' && n[5] <= '7') {
        value = 16 + (n[5] - '0');
        return true;
    }
    return false;
}

int Prival(int severity, int facility) {
    return facility * 8 + severity;
}

std::string AsciiHeaderField(const std::string& in, size_t maxLen) {
    if (in.empty()) return "-";
    std::string out;
    out.reserve(in.size());
    for (unsigned char b : in) {
        if (b >= 33 && b <= 126) out += (char)b;
        else                     out += '-';
        if (out.size() >= maxLen) break;
    }
    if (out.empty()) return "-";
    return out;
}

std::string DefaultHostname() {
    char buf[256];
    buf[0] = '\0';
    if (gethostname(buf, (int)sizeof(buf)) != 0) return "-";
    buf[sizeof(buf) - 1] = '\0';
    std::string h(buf);
    // Some platforms return an FQDN; RFC 5424 allows FQDN as HOSTNAME, so keep it
    // but ASCII-normalize and clamp.
    return AsciiHeaderField(h, 255);
}

std::string Rfc3339FromParts(std::time_t localBrokenDownUtcSecs, int ms, long tzOffsetSec) {
    std::tm tmv{};
#if defined(_WIN32)
    gmtime_s(&tmv, &localBrokenDownUtcSecs);
#else
    gmtime_r(&localBrokenDownUtcSecs, &tmv);
#endif
    char date[32];
    std::snprintf(date, sizeof(date), "%04d-%02d-%02dT%02d:%02d:%02d",
                  tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday,
                  tmv.tm_hour, tmv.tm_min, tmv.tm_sec);

    char frac[8];
    std::snprintf(frac, sizeof(frac), ".%03d", ms < 0 ? 0 : (ms % 1000));

    char tz[8];
    long off = tzOffsetSec;
    char sign = off < 0 ? '-' : '+';
    long a = off < 0 ? -off : off;
    int oh = (int)(a / 3600);
    int om = (int)((a % 3600) / 60);
    std::snprintf(tz, sizeof(tz), "%c%02d:%02d", sign, oh, om);

    return std::string(date) + frac + tz;
}

std::string Rfc3339LocalTimestamp() {
    using namespace std::chrono;
    auto now = system_clock::now();
    std::time_t secs = system_clock::to_time_t(now);
    auto since = now.time_since_epoch();
    int ms = (int)(duration_cast<milliseconds>(since).count() % 1000);

    std::tm lt{}, gt{};
#if defined(_WIN32)
    localtime_s(&lt, &secs);
    gmtime_s(&gt, &secs);
#else
    localtime_r(&secs, &lt);
    gmtime_r(&secs, &gt);
#endif
    // Interpret both broken-down times as if they were UTC, then subtract: the
    // difference is the local UTC offset (DST included, since lt carries it).
    std::tm ltCopy = lt, gtCopy = gt;
    std::time_t lsec = MkTimeUtc(&ltCopy);
    std::time_t gsec = MkTimeUtc(&gtCopy);
    long offset = (long)(lsec - gsec);

    // Feed the *local* wall clock into the formatter (it re-derives Y/M/D...).
    std::tm fmtCopy = lt;
    std::time_t localAsUtc = MkTimeUtc(&fmtCopy);
    return Rfc3339FromParts(localAsUtc, ms, offset);
}

std::string BuildFrame(const std::string& message, int severity, int facility,
                       const Options& o, const std::string& timestamp) {
    const int prival = Prival(severity, facility);

    const std::string host =
        o.hostname.empty() ? DefaultHostname() : AsciiHeaderField(o.hostname, 255);
    const std::string app =
        AsciiHeaderField(o.appName.empty() ? std::string(ZOO_DEFAULT_APPNAME) : o.appName, 48);
    const std::string proc  = AsciiHeaderField(o.procId, 128);
    const std::string msgid = AsciiHeaderField(o.msgId, 32);
    const std::string sd    = o.structuredData.empty() ? std::string("-") : o.structuredData;

    std::string frame;
    frame.reserve(64 + message.size() + sd.size());
    frame += "<";
    frame += std::to_string(prival);
    frame += ">1 ";                 // PRI VERSION SP
    frame += timestamp;
    frame += ' '; frame += host;
    frame += ' '; frame += app;
    frame += ' '; frame += proc;
    frame += ' '; frame += msgid;
    frame += ' '; frame += sd;
    frame += ' ';                   // SP before MSG
    if (o.bom) frame += "\xEF\xBB\xBF";
    frame += message;
    return frame;
}

std::string BuildFrame(const std::string& message, int severity, int facility,
                       const Options& o) {
    return BuildFrame(message, severity, facility, o, Rfc3339LocalTimestamp());
}

std::string OctetCountFrame(const std::string& frame) {
    return std::to_string(frame.size()) + " " + frame;
}

} // namespace zsys
