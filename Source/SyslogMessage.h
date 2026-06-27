//
//  SyslogMessage.h — RFC 5424 frame assembly (FileMaker-free, unit-testable).
//
//  All the message logic lives here: severity/facility name->number, PRI, the
//  RFC 3339 local timestamp, ASCII normalization of HEADER fields, the UTF-8 BOM
//  prefix on MSG, and the RFC 6587 octet-counting frame for TCP. No FMWrapper and
//  no sockets, so tests/test_syslogmessage.cpp builds it directly.
//
#ifndef ZOOSYSLOGGER_SYSLOGMESSAGE_H
#define ZOOSYSLOGGER_SYSLOGMESSAGE_H

#include <ctime>
#include <string>

#include "Options.h"

namespace zsys {

// Severity (0..7) / Facility (0..23). Accept either a decimal number or a name.
// Returns true and sets `value` on success; false on out-of-range / unknown name.
bool ParseSeverity(const std::string& s, int& value);
bool ParseFacility(const std::string& s, int& value);

// PRIVAL = facility*8 + severity (0..191).
int Prival(int severity, int facility);

// ASCII-normalize an RFC 5424 HEADER field to PRINTUSASCII (33..126): every
// non-printable / non-ASCII byte (including SP) becomes '-', then clamp to
// maxLen. Empty input returns the NILVALUE "-".
std::string AsciiHeaderField(const std::string& in, size_t maxLen);

// OS host name, ASCII-normalized and clamped to 255, or "-" if unavailable.
std::string DefaultHostname();

// RFC 3339 timestamp from explicit parts (test hook): local wall-clock seconds,
// millisecond fraction, and the UTC offset in seconds.
//   e.g. (…, 789, 9*3600) -> "....T..:..:...789+09:00"
std::string Rfc3339FromParts(std::time_t localBrokenDownUtcSecs, int ms, long tzOffsetSec);

// RFC 3339 local timestamp for "now" with millisecond precision and TZ offset,
// e.g. "2026-06-26T12:34:56.789+09:00".
std::string Rfc3339LocalTimestamp();

// Build the RFC 5424 SYSLOG-MSG (no TCP octet-count prefix) using `timestamp`.
// `message` is UTF-8; when o.bom is true the MSG is prefixed with EF BB BF.
std::string BuildFrame(const std::string& message, int severity, int facility,
                       const Options& o, const std::string& timestamp);

// Same, using the current local time for the timestamp.
std::string BuildFrame(const std::string& message, int severity, int facility,
                       const Options& o);

// RFC 6587 octet-counting frame: "<byte-length> <frame>".
std::string OctetCountFrame(const std::string& frame);

} // namespace zsys

#endif // ZOOSYSLOGGER_SYSLOGMESSAGE_H
