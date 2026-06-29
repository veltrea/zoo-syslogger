**他の言語で読む:** [English](CHANGELOG.md)

# 変更履歴

## [1.0.0] — 2026-06-26

初回リリース。

### 追加

- **`zoo_syslog_Send ( host ; message {; severity ; facility ; options} )`** — RFC 5424 の
  syslog メッセージを UDP / TCP で送信。送信バイト数を返し、失敗時は `0` を返す。
- **`zoo_syslog_Build ( message {; severity ; facility ; options} )`** — 送信せずに RFC 5424
  フレーム文字列を組み立てて返す（デバッグ・エンコーディング確認用）。
- **`zoo_syslog_Version`** — `Zoo-Syslogger 1.0.0` を返す。
- **`zoo_syslog_LastError`** / **`zoo_syslog_LastErrorDetail`** — 直近の `zoo_syslog_Send` /
  `zoo_syslog_Build` の状態を返すコンパニオン関数（BaseElements の `BE_LastError` 方式）。
  プラグイン関数は `Get(LastError)` でエラーを返せないため。
- **日本語が文字化けしない:** メッセージ本文を先頭 BOM 付き UTF-8 で送出（RFC 5424 §6.4）。
  RFC 5424 の HEADER フィールドは ASCII に正規化。
- **UDP**（RFC 5426, 撃ちっぱなし）と **TCP**（RFC 6587, オクテットカウント フレーミング）。
- **TCP の接続・送信に上限タイムアウト**（`timeoutMs`, 既定 500）— 非ブロッキング
  connect + `select()` により、FileMaker の UI が固まらない。
- **RFC 3339 タイムスタンプ**（ミリ秒精度・ローカルタイムゾーンオフセット付き）。
- **`options` JSON:** `port`, `proto`, `appName`, `hostname`, `procId`, `msgId`,
  `structuredData`, `bom`, `timeoutMs`。
- **対応環境:** FileMaker Pro 19 以降 — macOS（Universal: arm64 + x86_64, ad-hoc deep 署名）
  と Windows（x64, `/utf-8`, 静的 CRT）。

### 備考

- **スコープ:** RFC 5424 のみ（RFC 3164 非対応）、平文のみ（TLS / RFC 5425 非対応）、
  FileMaker Pro デスクトップのみ（Server / WebDirect / Data API 非対応）。コアは
  スレッドセーフに書かれており、後から再設計なしで Server 対応を追加できる。
- FileMaker Pro 19.6（macOS）と FileMaker Pro 19（Windows）で検証済み: プラグインの
  ロード、全 5 関数の登録、実 UDP/TCP データグラムの受信（日本語が無損失）。
- **帰属:** プラグインの土台部分は Mark Banks 氏の SimplePlugin
  （Copyright (c) 2009 Mark Banks）を基にし、BSD 3-Clause License のもとで利用。LICENSE 参照。

[1.0.0]: https://github.com/veltrea/zoo-syslogger/releases/tag/v1.0.0
