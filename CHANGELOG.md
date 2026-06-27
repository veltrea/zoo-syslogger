**Read this in other languages:** [日本語](CHANGELOG.ja.md)

# Changelog

All notable changes to ZooSyslogger are documented here. The format is based on
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and this project adheres
to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [1.0.0] — 2026-06-26

First release.

### Added

- **`syslog_Send ( host ; message {; severity ; facility ; options} )`** — sends an
  RFC 5424 syslog message over UDP or TCP. Returns the number of bytes sent, or `0` on failure.
- **`syslog_Build ( message {; severity ; facility ; options} )`** — builds and returns
  the exact RFC 5424 frame as text without sending (for debugging / encoding checks).
- **`syslog_Version`** — returns `ZooSyslogger 1.0.0`.
- **`syslog_LastError`** / **`syslog_LastErrorDetail`** — companion functions that report
  the status of the last `syslog_Send` / `syslog_Build` (BaseElements `BE_LastError`
  convention), since a plug-in function cannot report through `Get(LastError)`.
- **No mojibake for Japanese:** the message body is emitted as UTF-8 with a leading BOM
  (RFC 5424 §6.4). RFC 5424 HEADER fields are ASCII-normalized.
- **UDP** (RFC 5426, fire-and-forget) and **TCP** (RFC 6587, octet-counting framing) transports.
- **Bounded TCP connect/send timeout** (`timeoutMs`, default 500) via non-blocking
  connect + `select()`, so the FileMaker UI never hangs.
- **RFC 3339 timestamps** with millisecond precision and local timezone offset.
- **`options` JSON:** `port`, `proto`, `appName`, `hostname`, `procId`, `msgId`,
  `structuredData`, `bom`, `timeoutMs`.
- **Platforms:** FileMaker Pro 19+ on macOS (Universal: arm64 + x86_64, ad-hoc deep-signed)
  and Windows (x64, `/utf-8`, static CRT).

### Notes

- **Scope:** RFC 5424 only (no RFC 3164), plaintext only (no TLS / RFC 5425), and
  FileMaker Pro desktop only (no Server / WebDirect / Data API). The core is written
  thread-safe so Server support can be added later without redesign.
- Verified on FileMaker Pro 19.6 (macOS) and FileMaker Pro 19 (Windows): plug-in load,
  all five functions registered, and real UDP/TCP datagrams received with Japanese intact.
- **Attribution:** the plug-in scaffolding is based on SimplePlugin by Mark Banks
  (Copyright (c) 2009 Mark Banks), used under the BSD 3-Clause License. See LICENSE.

[1.0.0]: https://github.com/veltrea/zoo-syslogger/releases/tag/v1.0.0
