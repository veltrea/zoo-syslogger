//
//  Variant.h — product identity for Zoo-Syslogger.
//
//  Single source of truth for the product name, function prefix, 4-char plug-in
//  ID and version. Shared by the FileMaker glue (ZooSyslogger.cpp) and the core
//  (SyslogMessage.cpp uses ZOO_VERSION_STRING for zoo_syslog_Version and the default
//  APP-NAME). Keep the macro values in sync with Info.plist.in / ZooSyslogger.rc.
//
#ifndef ZOOSYSLOGGER_VARIANT_H
#define ZOOSYSLOGGER_VARIANT_H

#define ZOO_PRODUCT        "Zoo-Syslogger"
#define ZOO_PRODUCT_LOWER  "zoo-syslogger"
#define ZOO_PREFIX         "zoo_syslog_"
#define ZOO_PLUGIN_ID      "Zsys"           // 4 chars, globally unique; == CFBundleSignature

#define ZOO_VERSION_MAJOR  1
#define ZOO_VERSION_MINOR  0
#define ZOO_VERSION_PATCH  0
#define ZOO_VERSION        "1.0.0"

// Human-readable version returned by zoo_syslog_Version, e.g. "Zoo-Syslogger 1.0.0".
#define ZOO_VERSION_STRING ZOO_PRODUCT " " ZOO_VERSION

// Default APP-NAME when the caller does not supply one (RFC 5424 HEADER field).
#define ZOO_DEFAULT_APPNAME "FileMaker"

#endif // ZOOSYSLOGGER_VARIANT_H
