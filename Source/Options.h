//
//  Options.h — the `options` JSON argument for zoo_syslog_Send / zoo_syslog_Build.
//
//  Pure logic, no FMWrapper and no sockets, so it is unit-testable without
//  FileMaker. The parser understands the small flat-object JSON that
//  JSONSetElement produces (see SPEC §7.1). Invalid JSON is reported so the glue
//  can return error code 7.
//
#ifndef ZOOSYSLOGGER_OPTIONS_H
#define ZOOSYSLOGGER_OPTIONS_H

#include <string>

namespace zsys {

struct Options {
    int          port           = 514;            // "port"
    bool         tcp            = false;          // "proto": "udp" (default) | "tcp"
    std::string  appName        = "FileMaker";    // "appName"  (ASCII HEADER field)
    std::string  hostname;                        // "hostname" (empty => OS host name)
    std::string  procId         = "-";            // "procId"   (NILVALUE "-")
    std::string  msgId          = "-";            // "msgId"    (NILVALUE "-")
    std::string  structuredData = "-";            // "structuredData" (raw, NILVALUE "-")
    bool         bom            = true;           // "bom": prefix UTF-8 BOM to MSG
    int          timeoutMs      = 500;            // "timeoutMs": TCP connect/send timeout

    // Parse an options JSON object into `out`. An empty/whitespace string keeps
    // all defaults and succeeds. On malformed JSON or an unexpected proto value
    // returns false and fills `err` with a human-readable reason.
    static bool Parse(const std::string& json, Options& out, std::string& err);
};

} // namespace zsys

#endif // ZOOSYSLOGGER_OPTIONS_H
