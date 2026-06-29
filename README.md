**Read this in other languages:** [日本語](README.ja.md)

# Zoo-Syslogger

A FileMaker Pro plug-in that sends [syslog](https://en.wikipedia.org/wiki/Syslog)
messages (**RFC 5424**) over UDP and TCP — built so that **Japanese (and any
non-ASCII) text never gets garbled** on the receiving syslog server.

- **Version:** 1.0.0
- **Platforms:** FileMaker Pro 19+ on macOS (Universal: Apple Silicon + Intel) and Windows (64-bit)
- **License:** [BSD 3-Clause](LICENSE)
- **Function prefix:** `zoo_syslog_` · **Plug-in ID:** `Zsys`

---

## Why

Logging Japanese to a syslog server usually produces *mojibake* (文字化け), because
the legacy BSD syslog format (RFC 3164) has no defined character encoding.
Zoo-Syslogger speaks **RFC 5424 only** and emits the message body as **UTF-8 with a
leading BOM**, which receivers like rsyslog, syslog-ng and SIEMs use to positively
detect the encoding. The text goes straight from FileMaker into the socket as UTF-8 —
no console, file, or shell round-trip — so the Windows CP932 "dame-moji" (0x5C)
problem never arises.

## Features

- **One-call send** from any FileMaker calculation or script.
- **No mojibake** for Japanese: UTF-8 + BOM body (RFC 5424 §6.4).
- **UDP** (fire-and-forget) and **TCP** (octet-counted framing, RFC 6587).
- **Never freezes the UI:** UDP returns immediately; TCP uses a bounded connect/send timeout.
- **RFC 3339 timestamps** with millisecond precision and local timezone offset.
- **Ad-hoc signed** — no Apple Developer account needed.

## Functions

| Function | Returns |
|---|---|
| `zoo_syslog_Send ( host ; message {; severity ; facility ; options} )` | bytes sent on success, **`0`** on failure |
| `zoo_syslog_Build ( message {; severity ; facility ; options} )` | the exact RFC 5424 frame as text (empty on error) |
| `zoo_syslog_Version` | e.g. `Zoo-Syslogger 1.0.0` |
| `zoo_syslog_LastError` | numeric code of the last call (`0` = success, `1`–`8` = error) |
| `zoo_syslog_LastErrorDetail` | human-readable detail, e.g. `2 host resolution failed: ...` |

> A plug-in **function** cannot report errors through `Get(LastError)` (that channel
> works only for plug-in *script steps*). Zoo-Syslogger follows the BaseElements
> `BE_LastError` convention: status is the return value, read back via the companion
> functions above.

**`options` JSON keys** (all optional): `port` (514), `proto` (`"udp"`|`"tcp"`),
`appName`, `hostname`, `procId`, `msgId`, `structuredData`, `bom` (true),
`timeoutMs` (500). See [SPEC.md](SPEC.md) §7 for the full reference.

## Quick start

Simplest send — UDP, `local0.info`, BOM-prefixed UTF-8:

```
zoo_syslog_Send ( "192.168.1.10" ; "ログイン成功: ユーザー" )
```

Send and check for an error:

```
Set Variable [ $bytes ; Value: zoo_syslog_Send ( "logs.example.com" ; "テスト" ) ]
If [ $bytes = 0 ]
    Show Custom Dialog [ "syslog failed" ; zoo_syslog_LastErrorDetail ]
End If
```

Error severity over TCP, with a custom app name:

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

Inspect the exact frame before sending (encoding check, no `host` needed):

```
zoo_syslog_Build ( "テスト 日本語 メッセージ" ; "info" ; "local0" )
```

## Install

See **[INSTALL.md](INSTALL.md)** for step-by-step macOS and Windows instructions.
In short:

- **macOS:** copy `Zoo-Syslogger.fmplugin` into
  `~/Library/Application Support/FileMaker/Extensions/`, clear quarantine with
  `xattr -dr com.apple.quarantine`, then restart FileMaker Pro.
- **Windows:** copy `Zoo-Syslogger.fmx64` into the FileMaker Pro `Extensions\`
  folder and allow it at the "unknown developer" prompt on first load.

## Documentation

- **[SPEC.md](SPEC.md)** — full specification: message format, encoding rules,
  transports, function API, error codes, architecture.
- **[CHANGELOG.md](CHANGELOG.md)** — release history.

## Acknowledgements

The plug-in scaffolding (entry point, `whichCall` dispatch, function registration)
is based on **[SimplePlugin](http://banks.id.au/filemaker/plugins/simpleplugin/)**
by Mark Banks — Copyright (c) 2009 Mark Banks, used under the BSD 3-Clause License.
See [LICENSE](LICENSE) ("Third Party") for the full notice.

## License

Zoo-Syslogger is licensed under the [BSD 3-Clause License](LICENSE) © 2026 veltrea.
It is based on, and includes, SimplePlugin by Mark Banks, also under the BSD
3-Clause License — see [LICENSE](LICENSE).
