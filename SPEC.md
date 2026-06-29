**Read this in other languages:** [日本語](SPEC.ja.md)

# Zoo-Syslogger — FileMaker syslog Plug-in Specification

A FileMaker Pro plug-in that sends [syslog](https://en.wikipedia.org/wiki/Syslog) messages
(RFC 5424) over UDP and TCP, designed so that **Japanese (and any non-ASCII) text never gets
garbled** on the receiving syslog server.

- **Status:** Draft / design spec (pre-implementation)
- **Version:** 1.0.0
- **Plug-in ID:** `Zsys` (4-char FileMaker plug-in identifier, globally unique)
- **Function prefix:** `zoo_syslog_`
- **Targets:** FileMaker Pro on macOS and Windows (64-bit)

---

## 1. Goals

1. Send a log line from a FileMaker calculation/script to a syslog server with **one function call**.
2. **No mojibake for Japanese text.** Encode the message body as UTF-8 and prefix it with a
   Unicode BOM so the receiver can reliably detect the encoding (RFC 5424 requirement).
3. Support both **UDP** (fire-and-forget, fastest) and **TCP** (reliable, octet-counted framing).
4. Never freeze the FileMaker UI: UDP returns immediately; TCP uses a bounded connect/send timeout.
5. Ship as an ad-hoc-signed plug-in (no Apple Developer account required) installable on
   FileMaker Pro for macOS and Windows.

## 2. Non-goals (scope for v1.0.0)

- **No RFC 3164** (legacy BSD syslog). RFC 5424 only. RFC 3164 has no encoding rules and is the
  main cause of Japanese garbling; supporting it would invite the very bug we are avoiding.
- **No TLS** (RFC 5425 / port 6514). Plaintext UDP/TCP only. May be added later.
- **No FileMaker Server / WebDirect / Data API** targeting in v1.0.0. FileMaker Pro (desktop) only.
  (The code is written to be thread-safe so Server support can be added later without redesign.)
- **No async completion callback / helper daemon.** syslog send is fire-and-forget, so the
  daemon architecture (FMX_StartScript push, kFMXT_Idle dispatch) is intentionally not used.

## 3. Background: the two syslog standards

| | RFC 3164 (legacy BSD) | RFC 5424 (current, used here) |
|---|---|---|
| Status | Historical (not a standard) | **Standards-track**, obsoletes 3164 |
| Format | `<PRI>TIMESTAMP HOSTNAME TAG: MSG` | `<PRI>VERSION SP TIMESTAMP SP HOSTNAME SP APP-NAME SP PROCID SP MSGID SP STRUCTURED-DATA [SP MSG]` |
| Encoding | **Unspecified** (effectively ASCII) → non-ASCII garbles | **UTF-8** for MSG / PARAM-VALUE |
| Timestamp | `Mmm dd hh:mm:ss` (no year, no TZ) | RFC 3339 (ISO 8601, ms + TZ) |
| Japanese | ✗ unreliable | ✓ via BOM-prefixed UTF-8 |

This plug-in implements **RFC 5424 only**.

## 4. Character encoding — the core of this plug-in

### 4.1 FileMaker internal text → UTF-8

FileMaker stores text internally as UTF-16. The plug-in extracts it as UTF-8 using the SDK:

```cpp
// fmx::Text -> UTF-8 std::string
fmx::uint32 n = text.GetBytes(buf, bufSize, 0, text.GetSize(), fmx::Text::kEncoding_UTF8);
```

Because the data goes straight from FileMaker into a socket as UTF-8, the Windows CP932
"dame-moji" (0x5C) problem does **not** occur — there is no console / shell / file round-trip.

### 4.2 BOM prefix (RFC 5424 §6.4)

> If a syslog application encodes MSG in UTF-8, the string MUST start with the Unicode byte
> order mask (BOM), which for UTF-8 is `%xEF.BB.BF`.

So the MSG field is emitted as:

```
EF BB BF  <UTF-8 bytes of the message>
```

The BOM lets receivers (rsyslog, syslog-ng, SIEMs) positively identify the body as UTF-8.
`syslog-ng` with `validate-utf8` even auto-adds a BOM if missing, but **we add it at the
sender** to be deterministic. BOM emission is controllable via the `bom` option (default `true`)
for the rare receiver that mishandles it.

### 4.3 ASCII-only header fields (a common pitfall)

In RFC 5424 the HEADER fields **HOSTNAME, APP-NAME, PROCID, MSGID are `PRINTUSASCII` only**
(printable ASCII, 33–126). **Japanese is allowed only in MSG and in STRUCTURED-DATA
PARAM-VALUE.** Therefore:

- The message body (`message` argument) carries all Japanese text.
- Header fields are normalized to ASCII by the plug-in: any non-ASCII or non-printable byte is
  replaced with `-`, and length is clamped to the RFC maximum.

| Field | Max length | Charset | Default when omitted |
|---|---|---|---|
| HOSTNAME | 255 | PRINTUSASCII | local host name (ASCII-normalized) or `-` |
| APP-NAME | 48 | PRINTUSASCII | `FileMaker` |
| PROCID | 128 | PRINTUSASCII | `-` (NILVALUE) |
| MSGID | 32 | PRINTUSASCII | `-` (NILVALUE) |
| STRUCTURED-DATA | — | UTF-8 (PARAM-VALUE) | `-` (NILVALUE) |

## 5. Message format

### 5.1 PRI computation

```
PRIVAL = Facility * 8 + Severity      (0 .. 191)
PRI    = "<" PRIVAL ">"
```

| Severity | # | | Facility | # |
|---|---|---|---|---|
| Emergency | 0 | | kernel | 0 |
| Alert | 1 | | user | 1 |
| Critical | 2 | | daemon | 3 |
| Error | 3 | | local0 | 16 |
| Warning | 4 | | local1 | 17 |
| Notice | 5 | | … | … |
| Informational | 6 (default) | | local7 | 23 |
| Debug | 7 | | (default) local0 | 16 |

Example: facility `local0` (16), severity `info` (6) → `PRIVAL = 16*8+6 = 134` → `<134>`.

### 5.2 Full frame

```
<134>1 2026-06-26T12:34:56.789+09:00 mymac FileMaker - - - \xEF\xBB\xBFログイン成功: ユーザー
└PRI┘V └──────── TIMESTAMP ────────┘ HOST  APP-NAME P M SD └BOM┘└── UTF-8 MSG ──┘
```

- `VERSION` = `1`
- `TIMESTAMP` = RFC 3339 local time with timezone offset and millisecond precision.
- Fields are separated by a single SP (0x20). NILVALUE is `-`.

### 5.3 Timestamp

Local time of the sending machine, formatted as RFC 3339, e.g. `2026-06-26T12:34:56.789+09:00`.
UTC offset is taken from the OS. Millisecond fraction is included.

## 6. Transports

### 6.1 UDP (RFC 5426) — default

- Default port **514**.
- One datagram = one message (no framing). `sendto()` once and return; fire-and-forget.
- Does not block the UI.
- **MTU caution:** large messages risk IP fragmentation / loss. RFC 5426 only guarantees
  480/2048 bytes. Japanese expands to ~3 bytes/char in UTF-8. For long messages prefer TCP.
  The plug-in does not silently truncate; if a UDP datagram exceeds a safe threshold it still
  sends but the limitation is documented.

### 6.2 TCP (RFC 6587) — opt-in via `proto:"tcp"`

- Default port **514**.
- **Octet-counting framing** (recommended by RFC 6587, robust):

  ```
  MSG-LEN SP SYSLOG-MSG
  ```

  where `MSG-LEN` is the **byte length** of `SYSLOG-MSG` in ASCII decimal — counting the UTF-8
  bytes including the 3 BOM bytes (NOT character count).

  ```
  47 <134>1 2026-06-26T12:34:56.789+09:00 mymac FileMaker - - - \xEF\xBB\xBF...
  ```

- Connect and send use a bounded timeout (`timeoutMs`, default 500). A non-blocking connect with
  `select()` enforces it so the FileMaker UI cannot hang. The socket is closed after sending.
- Non-transparent (LF-delimited) framing is **not** used, since message bodies may contain `\n`.

## 7. Function API

All functions are registered with the `zoo_syslog_` prefix. Text in/out is UTF-8.

### 7.1 `zoo_syslog_Send`

```
zoo_syslog_Send ( host ; message { ; severity ; facility ; options } )
```

| Arg | Req | Type | Description |
|---|---|---|---|
| `host` | yes | text | Destination host name or IP (ASCII). |
| `message` | yes | text | Body, UTF-8. Japanese allowed. Goes into MSG with BOM. |
| `severity` | no | text/number | `0`–`7` or a name (`emerg`,`alert`,`crit`,`err`,`warning`,`notice`,`info`,`debug`). Default `info` (6). |
| `facility` | no | text/number | `0`–`23` or a name (`kern`,`user`,`daemon`,`local0`…`local7`). Default `local0` (16). |
| `options` | no | text (JSON) | See below. |

**`options` JSON keys** (all optional):

```json
{
  "port": 514,
  "proto": "udp",            // "udp" (default) | "tcp"
  "appName": "FileMaker",    // APP-NAME (ASCII)
  "hostname": "mymac",       // HOSTNAME (ASCII); default = OS host name
  "procId": "-",             // PROCID
  "msgId": "-",              // MSGID
  "structuredData": "-",     // raw STRUCTURED-DATA
  "bom": true,               // prefix UTF-8 BOM to MSG (default true)
  "timeoutMs": 500           // TCP connect/send timeout
}
```

**Returns:** the number of bytes sent on success (a positive number; for TCP this
includes the octet-counting prefix), or **`0` on failure**. After a failure, call
`zoo_syslog_LastError` (§7.4) for the numeric category and `zoo_syslog_LastErrorDetail`
(§7.5) for a human-readable message. A plug-in *function* cannot report through
`Get(LastError)` (see §8), so Zoo-Syslogger uses companion functions — the same
approach as BaseElements' `BE_LastError`.

### 7.2 `zoo_syslog_Build`

```
zoo_syslog_Build ( message { ; severity ; facility ; options } )
```

Builds and **returns the exact RFC 5424 frame as text** without sending it (no `host` needed).
For debugging and for verifying that Japanese encodes correctly. The returned text includes the
BOM bytes when `bom` is true (visible as a leading marker), and includes the octet-counting
prefix when `proto:"tcp"`. On a bad `severity` / `facility` / `options` it returns an empty
string and records the reason in `zoo_syslog_LastError` / `zoo_syslog_LastErrorDetail`.

### 7.3 `zoo_syslog_Version`

```
zoo_syslog_Version
```

Returns the plug-in version string, e.g. `Zoo-Syslogger 1.0.0`.

### 7.4 `zoo_syslog_LastError`

```
zoo_syslog_LastError
```

Returns the numeric error code of the most recent `zoo_syslog_Send` / `zoo_syslog_Build`:
`0` on success, `1`–`8` on failure (see §8).

### 7.5 `zoo_syslog_LastErrorDetail`

```
zoo_syslog_LastErrorDetail
```

Returns the human-readable detail of the most recent `zoo_syslog_Send` / `zoo_syslog_Build`,
beginning with the numeric category, e.g. `2 host resolution failed: ...`. Empty when
the last call succeeded.

## 8. Errors

A plug-in **external function cannot report errors through `Get(LastError)` /
`Get(LastExternalErrorDetail)`** — that channel works only for plug-in *script
steps*, not for functions called in a calculation. (Returning the SDK's
`kPluginErrResult` merely makes the calculation evaluate to `?`; `Get(LastError)`
stays `0`. Verified on FileMaker Pro 19.6.) Zoo-Syslogger therefore follows the
**BaseElements convention** ([`BE_LastError`](https://docs.baseelementsplugin.com/article/493-begetlasterror)):
status is returned as values and read back through companion functions.

- `zoo_syslog_Send` returns the bytes sent on success, or **`0`** on failure.
- `zoo_syslog_Build` returns the frame text on success, or an **empty string** on failure.
- `zoo_syslog_LastError` (§7.4) returns the numeric category (`0` = success, `1`–`8` = error).
- `zoo_syslog_LastErrorDetail` (§7.5) returns a detail string that **begins with the
  category**, e.g. `2 host resolution failed: <reason>` (empty on success).

The last-error state reflects the most recent `zoo_syslog_Send` / `zoo_syslog_Build` call.

| Code | Meaning |
|---|---|
| 0 | Success |
| 1 | Missing argument (`host` or `message` empty) |
| 2 | Host name resolution failed (`getaddrinfo`) |
| 3 | Socket creation failed |
| 4 | TCP connect failed |
| 5 | Send failed |
| 6 | Timeout (TCP connect/send) |
| 7 | Invalid `options` JSON |
| 8 | `severity` / `facility` out of range or unknown name |

Example detail: `6 timeout: connect timed out`.

## 9. Architecture

Logic is split from the FileMaker SDK so the core can be built and unit-tested **without
FileMaker** (run with `ctest`, a local `nc -u -l 514` receiver, or a Node/Python listener).

```
Source/
  Variant.h          Identity: product name, prefix, plugin ID, version.
  SyslogMessage.*     Pure logic: PRI, severity/facility name→number, RFC 3339 timestamp,
                      ASCII normalization of header fields, BOM prefix, octet-counting framing.
                      No FMWrapper, no sockets. Fully unit-testable.
  SyslogSender.*      UDP/TCP send. POSIX sockets (macOS) / Winsock2 (Windows). No FMWrapper.
  Options.*           Minimal JSON option parser (no external dependency).
  Zoo-Syslogger.cpp    FileMaker glue: entry point, function registration, arg extraction,
                      result formatting. Thin — delegates to the layers above.
tests/
  test_syslogmessage.cpp   Frame assembly, PRI, BOM, ASCII normalization, framing.
  test_syslogsender.cpp    Local loopback UDP/TCP round-trip (binds an ephemeral receiver).
```

**Threading:** the send functions are synchronous but bounded. Any plug-in global state is
mutex-guarded so a future FileMaker Server build (concurrent per-session calls) stays correct.

**Plug-in options string** (11 chars): `Zsys` + `1nnYnnn` — Init/Shutdown enabled (Winsock
`WSAStartup`/`WSACleanup` on Windows), Idle / Session callbacks off (no daemon).

## 10. Build, sign, distribute

- **Build system:** CMake. A test layer (no FMWrapper) builds anywhere; the plug-in layer
  (`-DBUILD_PLUGIN=ON`) links `FMWrapper` (bundled under `Libraries/`).
- **macOS:** `.fmplugin` bundle, `arm64;x86_64`. Ad-hoc deep sign **after** all binaries are in:

  ```bash
  codesign --sign - --deep --force --timestamp=none "Zoo-Syslogger.fmplugin"
  codesign --verify --verbose "Zoo-Syslogger.fmplugin"
  ```

- **Windows:** `.fmx64`, compiled with `/utf-8` and static CRT (`/MT`).
- **Distribution:** ad-hoc-signed bundle on GitHub Releases. A macOS unified bundle may embed the
  Windows `.fmx64` under `Contents/Resources/Windows/`.
- **Install (macOS):** `~/Library/Application Support/FileMaker/Extensions/`. Clear quarantine
  with `xattr -dr com.apple.quarantine "Zoo-Syslogger.fmplugin"`.

## 11. FileMaker usage examples

Simplest send (UDP, local0.info, BOM-prefixed UTF-8):

```
zoo_syslog_Send ( "192.168.1.10" ; "ログイン成功: ユーザー" )
```

Send and check for an error (companion-function convention):

```
Set Variable [ $bytes ; Value: zoo_syslog_Send ( "logs.example.com" ; "テスト" ) ]
If [ $bytes = 0 ]
    # zoo_syslog_LastErrorDetail e.g. "2 host resolution failed: ..."
    Show Custom Dialog [ "syslog failed" ; zoo_syslog_LastErrorDetail ]
End If
```

Error severity over TCP:

```
zoo_syslog_Send (
  "logs.example.com" ;
  "注文処理に失敗しました（注文番号 12345）" ;
  "err" ; "local3" ;
  JSONSetElement ( "{}" ;
    [ "proto" ; "tcp" ; JSONString ] ;
    [ "port" ; 514 ; JSONNumber ] ;
    [ "appName" ; "OrderSystem" ; JSONString ]
  )
)
```

Inspect the exact frame before sending (encoding check):

```
zoo_syslog_Build ( "テスト 日本語 メッセージ" ; "info" ; "local0" )
```

## 12. References

- [RFC 5424 — The Syslog Protocol](https://datatracker.ietf.org/doc/html/rfc5424)
- [RFC 5426 — Transmission of Syslog Messages over UDP](https://datatracker.ietf.org/doc/html/rfc5426)
- [RFC 6587 — Transmission of Syslog Messages over TCP](https://datatracker.ietf.org/doc/html/rfc6587)
- [rsyslog — Adding the BOM to a message](https://www.rsyslog.com/adding-the-bom-to-a-message/)
- [syslog-ng — syslog source options (validate-utf8)](https://syslog-ng.github.io/admin-guide/060_Sources/170_Syslog/000_zoo_syslog_source_options.html)
- FileMaker Plug-in SDK 26.0.1 (`PlugInSDK/`), `FMWrapper/FMXText.h` (`kEncoding_UTF8`)
