**他の言語で読む:** [English](README.md)

# Zoo-Syslogger

[syslog](https://en.wikipedia.org/wiki/Syslog) メッセージ（**RFC 5424**）を UDP / TCP で
送信する FileMaker Pro プラグイン。受信側の syslog サーバーで **日本語（および非 ASCII の
文字）が文字化けしない** ことを核心目標として作られています。

- **バージョン:** 1.0.0
- **対応環境:** FileMaker Pro 19 以降 — macOS（Universal: Apple Silicon + Intel）と Windows（64-bit）
- **ライセンス:** [BSD 3-Clause](LICENSE)
- **関数プレフィックス:** `zoo_syslog_` ・ **プラグイン ID:** `Zsys`

---

## なぜ作ったか

日本語を syslog サーバーに記録すると、たいてい *文字化け（mojibake）* が起きます。レガシーな
BSD syslog 形式（RFC 3164）には文字エンコーディングの規定がないためです。Zoo-Syslogger は
**RFC 5424 のみ** を話し、メッセージ本文を **先頭に BOM を付けた UTF-8** として送出します。
rsyslog・syslog-ng・SIEM などの受信側は、この BOM でエンコーディングを確実に判定できます。
テキストは FileMaker からソケットへ UTF-8 のまま直接渡る（コンソール・ファイル・シェルを
経由しない）ため、Windows の CP932「ダメ文字」（0x5C）問題も起きません。

## 特長

- FileMaker の計算式・スクリプトから **1 回の関数呼び出しで送信**。
- 日本語が **文字化けしない**: UTF-8 + BOM の本文（RFC 5424 §6.4）。
- **UDP**（撃ちっぱなし）と **TCP**（オクテットカウントによるフレーミング, RFC 6587）。
- **UI を固めない:** UDP は即座に返り、TCP は接続・送信に上限タイムアウトを掛ける。
- **RFC 3339 タイムスタンプ**（ミリ秒精度・ローカルタイムゾーンオフセット付き）。
- **ad-hoc 署名** — Apple Developer アカウント不要。

## 関数

| 関数 | 戻り値 |
|---|---|
| `zoo_syslog_Send ( host ; message {; severity ; facility ; options} )` | 成功=送信バイト数、失敗=**`0`** |
| `zoo_syslog_Build ( message {; severity ; facility ; options} )` | RFC 5424 フレーム文字列（エラー時=空） |
| `zoo_syslog_Version` | 例: `Zoo-Syslogger 1.0.0` |
| `zoo_syslog_LastError` | 直近呼び出しの数値コード（`0`=成功 / `1`〜`8`=エラー） |
| `zoo_syslog_LastErrorDetail` | 詳細文字列、例: `2 host resolution failed: ...` |

> プラグインの **関数** は `Get(LastError)` でエラーを返せません（あの仕組みはプラグインの
> *スクリプトステップ* 専用です）。Zoo-Syslogger は BaseElements の `BE_LastError` 方式に
> ならい、状態を戻り値で返し、上記のコンパニオン関数で読み戻します。

**`options` の JSON キー**（すべて任意）: `port`（514）, `proto`（`"udp"`|`"tcp"`）,
`appName`, `hostname`, `procId`, `msgId`, `structuredData`, `bom`（true）,
`timeoutMs`（500）。完全なリファレンスは [SPEC.ja.md](SPEC.ja.md) §7 を参照。

## クイックスタート

最小の送信 — UDP、`local0.info`、BOM 付き UTF-8:

```
zoo_syslog_Send ( "192.168.1.10" ; "ログイン成功: ユーザー" )
```

送信してエラーを確認する:

```
Set Variable [ $bytes ; Value: zoo_syslog_Send ( "logs.example.com" ; "テスト" ) ]
If [ $bytes = 0 ]
    Show Custom Dialog [ "syslog failed" ; zoo_syslog_LastErrorDetail ]
End If
```

TCP で error 重要度・アプリ名を指定して送信する:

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

送信前に実際のフレームを確認する（エンコーディング確認・`host` 不要）:

```
zoo_syslog_Build ( "テスト 日本語 メッセージ" ; "info" ; "local0" )
```

## インストール

macOS / Windows の手順は **[INSTALL.ja.md](INSTALL.ja.md)** を参照してください。要点:

- **macOS:** `Zoo-Syslogger.fmplugin` を
  `~/Library/Application Support/FileMaker/Extensions/` にコピーし、
  `xattr -dr com.apple.quarantine` で quarantine を解除してから FileMaker Pro を再起動。
- **Windows:** `Zoo-Syslogger.fmx64` を FileMaker Pro の `Extensions\` フォルダーにコピーし、
  初回ロード時の「開発元が不明」ダイアログで許可する。

## ドキュメント

- **[SPEC.ja.md](SPEC.ja.md)** — 完全仕様: メッセージ形式、エンコーディング規則、
  トランスポート、関数 API、エラーコード、アーキテクチャ。
- **[CHANGELOG.ja.md](CHANGELOG.ja.md)** — リリース履歴。

## 謝辞

プラグインの土台部分（エントリポイント・`whichCall` ディスパッチ・関数登録）は、
Mark Banks 氏の **[SimplePlugin](http://banks.id.au/filemaker/plugins/simpleplugin/)**
を基にしています — Copyright (c) 2009 Mark Banks、BSD 3-Clause License のもとで利用。
全文は [LICENSE](LICENSE)（"Third Party"）を参照してください。

## ライセンス

Zoo-Syslogger は [BSD 3-Clause License](LICENSE) © 2026 veltrea です。Mark Banks 氏の
SimplePlugin を基にしており、これも BSD 3-Clause License のもとで含んでいます —
[LICENSE](LICENSE) を参照してください。
