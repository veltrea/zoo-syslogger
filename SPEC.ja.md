**他の言語で読む:** [English](SPEC.md)

# Zoo-Syslogger — FileMaker syslog プラグイン仕様

[syslog](https://en.wikipedia.org/wiki/Syslog) メッセージ（RFC 5424）を UDP / TCP で送信する
FileMaker Pro プラグイン。受信側の syslog サーバーで **日本語（および非 ASCII 文字）が決して
文字化けしない** ことを目的に設計する。

- **状態:** ドラフト / 設計仕様（実装前）
- **バージョン:** 1.0.0
- **プラグイン ID:** `Zsys`（FileMaker プラグインの 4 文字識別子。全プラグインで一意）
- **関数プレフィックス:** `zoo_syslog_`
- **対象:** macOS / Windows（64bit）の FileMaker Pro

---

## 1. ゴール

1. FileMaker の計算式 / スクリプトから **1 回の関数呼び出し** でログ行を syslog サーバーへ送る。
2. **日本語を文字化けさせない。** メッセージ本文を UTF-8 でエンコードし、先頭に Unicode BOM を
   付けて受信側がエンコーディングを確実に判別できるようにする（RFC 5424 の要件）。
3. **UDP**（投げっぱなし・最速）と **TCP**（信頼性・オクテットカウントフレーミング）の両方に対応。
4. FileMaker の UI を絶対に固めない: UDP は即返す。TCP は接続 / 送信に上限タイムアウトを設ける。
5. ad-hoc 署名のプラグイン（Apple Developer アカウント不要）として配布し、macOS / Windows の
   FileMaker Pro にインストールできるようにする。

## 2. 非ゴール（v1.0.0 のスコープ）

- **RFC 3164（旧 BSD syslog）は非対応。** RFC 5424 のみ。RFC 3164 はエンコーディング規定が無く
  日本語文字化けの主因なので、対応すれば避けたいバグそのものを呼び込むことになる。
- **TLS（RFC 5425 / ポート 6514）は非対応。** 平文 UDP / TCP のみ。将来追加の可能性あり。
- **FileMaker Server / WebDirect / Data API は v1.0.0 では対象外。** FileMaker Pro（デスクトップ）
  のみ。（ただしコードはスレッドセーフに書き、後から再設計なしで Server 対応できるようにする。）
- **非同期完了コールバック / ヘルパーデーモンは無し。** syslog 送信は投げっぱなしなので、
  デーモン構成（FMX_StartScript プッシュ、kFMXT_Idle ディスパッチ）は意図的に使わない。

## 3. 背景: 2 つの syslog 標準

| | RFC 3164（旧 BSD） | RFC 5424（現行・本プラグイン採用） |
|---|---|---|
| 状態 | Historical（標準ではない） | **Standards-track**、3164 を廃止 |
| 形式 | `<PRI>TIMESTAMP HOSTNAME TAG: MSG` | `<PRI>VERSION SP TIMESTAMP SP HOSTNAME SP APP-NAME SP PROCID SP MSGID SP STRUCTURED-DATA [SP MSG]` |
| エンコーディング | **未規定**（実質 ASCII）→ 非 ASCII は化ける | MSG / PARAM-VALUE は **UTF-8** |
| タイムスタンプ | `Mmm dd hh:mm:ss`（年・TZ 無し） | RFC 3339（ISO 8601、ミリ秒 + TZ） |
| 日本語 | ✗ 不安定 | ✓ BOM 付き UTF-8 で対応 |

本プラグインは **RFC 5424 のみ** を実装する。

## 4. 文字エンコーディング — 本プラグインの核心

### 4.1 FileMaker 内部テキスト → UTF-8

FileMaker はテキストを内部的に UTF-16 で保持する。プラグインは SDK を使って UTF-8 で取り出す:

```cpp
// fmx::Text -> UTF-8 std::string
fmx::uint32 n = text.GetBytes(buf, bufSize, 0, text.GetSize(), fmx::Text::kEncoding_UTF8);
```

データは FileMaker から UTF-8 のまま直接ソケットへ渡るため、Windows CP932 の
「ダメ文字」（0x5C）問題は **発生しない** — コンソール / シェル / ファイルの往復が無いからである。

### 4.2 BOM の付与（RFC 5424 §6.4）

> syslog アプリケーションが MSG を UTF-8 でエンコードする場合、文字列は Unicode バイトオーダー
> マーク（BOM、UTF-8 では `%xEF.BB.BF`）で始まらなければならない（MUST）。

したがって MSG フィールドは次のように出力する:

```
EF BB BF  <メッセージの UTF-8 バイト列>
```

BOM により受信側（rsyslog、syslog-ng、SIEM）は本文を UTF-8 だと確実に判別できる。
`syslog-ng` は `validate-utf8` 指定時に BOM が無ければ自動付与までするが、**送信側で付与する** ことで
決定的にする。BOM を誤って扱う稀な受信側のために、`bom` オプション（既定 `true`）で付与を制御できる。

### 4.3 ASCII 専用のヘッダーフィールド（よくある落とし穴）

RFC 5424 では HEADER フィールド **HOSTNAME, APP-NAME, PROCID, MSGID は `PRINTUSASCII` のみ**
（印字可能 ASCII、33–126）。**日本語が許されるのは MSG と STRUCTURED-DATA の PARAM-VALUE だけ。**
したがって:

- メッセージ本文（`message` 引数）がすべての日本語テキストを担う。
- ヘッダーフィールドはプラグインが ASCII に正規化する: 非 ASCII / 非印字バイトは `-` に置換し、
  長さは RFC の上限でクランプする。

| フィールド | 最大長 | 文字集合 | 省略時の既定値 |
|---|---|---|---|
| HOSTNAME | 255 | PRINTUSASCII | ローカルホスト名（ASCII 正規化）または `-` |
| APP-NAME | 48 | PRINTUSASCII | `FileMaker` |
| PROCID | 128 | PRINTUSASCII | `-`（NILVALUE） |
| MSGID | 32 | PRINTUSASCII | `-`（NILVALUE） |
| STRUCTURED-DATA | — | UTF-8（PARAM-VALUE） | `-`（NILVALUE） |

## 5. メッセージ形式

### 5.1 PRI の計算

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
| Informational | 6（既定） | | local7 | 23 |
| Debug | 7 | | （既定）local0 | 16 |

例: facility `local0`（16）、severity `info`（6）→ `PRIVAL = 16*8+6 = 134` → `<134>`。

### 5.2 完全なフレーム

```
<134>1 2026-06-26T12:34:56.789+09:00 mymac FileMaker - - - \xEF\xBB\xBFログイン成功: ユーザー
└PRI┘V └──────── TIMESTAMP ────────┘ HOST  APP-NAME P M SD └BOM┘└── UTF-8 MSG ──┘
```

- `VERSION` = `1`
- `TIMESTAMP` = ミリ秒精度のタイムゾーンオフセット付き RFC 3339 ローカル時刻。
- フィールドは単一の SP（0x20）で区切る。NILVALUE は `-`。

### 5.3 タイムスタンプ

送信マシンのローカル時刻を RFC 3339 で整形する。例: `2026-06-26T12:34:56.789+09:00`。
UTC オフセットは OS から取得する。ミリ秒の小数部を含める。

## 6. トランスポート

### 6.1 UDP（RFC 5426）— 既定

- 既定ポート **514**。
- 1 データグラム = 1 メッセージ（フレーミング無し）。`sendto()` を 1 回呼んで返す投げっぱなし。
- UI をブロックしない。
- **MTU 注意:** 大きいメッセージは IP フラグメント / 欠落のリスクがある。RFC 5426 が保証するのは
  480 / 2048 バイトのみ。日本語は UTF-8 で約 3 バイト/文字に膨らむ。長いメッセージは TCP を推奨。
  プラグインは黙って切り詰めない。安全な閾値を超えた UDP データグラムも送信はするが、その制限は
  ドキュメント化する。

### 6.2 TCP（RFC 6587）— `proto:"tcp"` で明示的に有効化

- 既定ポート **514**。
- **オクテットカウントフレーミング**（RFC 6587 推奨、堅牢）:

  ```
  MSG-LEN SP SYSLOG-MSG
  ```

  ここで `MSG-LEN` は `SYSLOG-MSG` の **バイト長** を ASCII 十進で表したもの — 3 バイトの BOM を
  含む UTF-8 バイト数を数える（文字数ではない）。

  ```
  47 <134>1 2026-06-26T12:34:56.789+09:00 mymac FileMaker - - - \xEF\xBB\xBF...
  ```

- 接続と送信は上限タイムアウト（`timeoutMs`、既定 500）を使う。`select()` を使う非ブロッキング
  接続でこれを強制し、FileMaker の UI が固まらないようにする。送信後にソケットを閉じる。
- メッセージ本文に `\n` が含まれうるため、非透過（LF 区切り）フレーミングは **使わない**。

## 7. 関数 API

すべての関数は `zoo_syslog_` プレフィックスで登録する。入出力テキストは UTF-8。

### 7.1 `zoo_syslog_Send`

```
zoo_syslog_Send ( host ; message { ; severity ; facility ; options } )
```

| 引数 | 必須 | 型 | 説明 |
|---|---|---|---|
| `host` | はい | text | 送信先のホスト名または IP（ASCII）。 |
| `message` | はい | text | 本文、UTF-8。日本語可。BOM 付きで MSG に入る。 |
| `severity` | いいえ | text/number | `0`–`7` または名前（`emerg`,`alert`,`crit`,`err`,`warning`,`notice`,`info`,`debug`）。既定 `info`（6）。 |
| `facility` | いいえ | text/number | `0`–`23` または名前（`kern`,`user`,`daemon`,`local0`…`local7`）。既定 `local0`（16）。 |
| `options` | いいえ | text（JSON） | 下記参照。 |

**`options` の JSON キー**（すべて任意）:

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

**戻り値:** 成功時は送信したバイト数（正の数。TCP の場合はオクテットカウントの接頭辞を含む）、
失敗時は **`0`**。失敗後は `zoo_syslog_LastError`（§7.4）で数値カテゴリを、`zoo_syslog_LastErrorDetail`
（§7.5）で人間可読のメッセージを取得する。プラグインの*関数*は `Get(LastError)` 経由で報告できない
（§8 参照）ため、Zoo-Syslogger は BaseElements の `BE_LastError` と同じくコンパニオン関数を使う。

### 7.2 `zoo_syslog_Build`

```
zoo_syslog_Build ( message { ; severity ; facility ; options } )
```

送信せずに **RFC 5424 フレームをテキストとしてそのまま返す**（`host` 不要）。
デバッグと、日本語が正しくエンコードされるかの確認用。返るテキストは `bom` が true のとき
BOM バイトを含み（先頭のマーカーとして見える）、`proto:"tcp"` のときオクテットカウントの接頭辞を
含む。`severity` / `facility` / `options` が不正な場合は空文字を返し、理由を
`zoo_syslog_LastError` / `zoo_syslog_LastErrorDetail` に記録する。

### 7.3 `zoo_syslog_Version`

```
zoo_syslog_Version
```

プラグインのバージョン文字列を返す。例: `Zoo-Syslogger 1.0.0`。

### 7.4 `zoo_syslog_LastError`

```
zoo_syslog_LastError
```

直近の `zoo_syslog_Send` / `zoo_syslog_Build` の数値エラーコードを返す。成功は `0`、失敗は `1`〜`8`（§8 参照）。

### 7.5 `zoo_syslog_LastErrorDetail`

```
zoo_syslog_LastErrorDetail
```

直近の `zoo_syslog_Send` / `zoo_syslog_Build` のエラー詳細文字列を返す。数値カテゴリで始まる
（例: `2 host resolution failed: ...`）。直近が成功なら空。

## 8. エラー

プラグインの**外部関数は `Get(LastError)` / `Get(LastExternalErrorDetail)` 経由でエラーを報告できない**
— このチャネルはプラグインの*スクリプトステップ*専用で、計算式で呼ぶ関数には効かない。（SDK の
`kPluginErrResult` を返しても計算結果が `?` になるだけで `Get(LastError)` は `0` のまま。FileMaker Pro 19.6
で実機検証済み。）そこで Zoo-Syslogger は **BaseElements の慣習**
（[`BE_LastError`](https://docs.baseelementsplugin.com/article/493-begetlasterror)）に倣い、
状態を戻り値で返し、コンパニオン関数で読み戻す。

- `zoo_syslog_Send` は成功時に送信バイト数、失敗時に **`0`** を返す。
- `zoo_syslog_Build` は成功時にフレーム文字列、失敗時に **空文字** を返す。
- `zoo_syslog_LastError`（§7.4）は数値カテゴリ（`0` = 成功、`1`〜`8` = エラー）を返す。
- `zoo_syslog_LastErrorDetail`（§7.5）は **カテゴリで始まる** 詳細文字列
  （例: `2 host resolution failed: <理由>`、成功時は空）を返す。

last-error の状態は直近の `zoo_syslog_Send` / `zoo_syslog_Build` の呼び出しを反映する。

| コード | 意味 |
|---|---|
| 0 | 成功 |
| 1 | 引数欠落（`host` または `message` が空） |
| 2 | ホスト名解決に失敗（`getaddrinfo`） |
| 3 | ソケット生成に失敗 |
| 4 | TCP 接続に失敗 |
| 5 | 送信に失敗 |
| 6 | タイムアウト（TCP 接続 / 送信） |
| 7 | `options` JSON が不正 |
| 8 | `severity` / `facility` が範囲外または未知の名前 |

詳細の例: `6 timeout: connect timed out`。

## 9. アーキテクチャ

ロジックを FileMaker SDK から分離し、コアを **FileMaker 抜きで** ビルド・単体テストできるようにする
（`ctest`、ローカルの `nc -u -l 514` 受信、または Node / Python のリスナーで実行）。

```
Source/
  Variant.h          識別情報: 製品名、プレフィックス、プラグイン ID、バージョン。
  SyslogMessage.*     純粋ロジック: PRI、severity/facility の名前→番号、RFC 3339 タイムスタンプ、
                      ヘッダーフィールドの ASCII 正規化、BOM 付与、オクテットカウントフレーミング。
                      FMWrapper もソケットも使わない。完全に単体テスト可能。
  SyslogSender.*      UDP/TCP 送信。POSIX ソケット（macOS）/ Winsock2（Windows）。FMWrapper 不使用。
  Options.*           最小の JSON オプションパーサ（外部依存なし）。
  Zoo-Syslogger.cpp    FileMaker グルー: エントリポイント、関数登録、引数取り出し、結果整形。
                      薄く、上位レイヤーへ委譲する。
tests/
  test_syslogmessage.cpp   フレーム組み立て、PRI、BOM、ASCII 正規化、フレーミング。
  test_syslogsender.cpp    ローカルループバックの UDP/TCP 往復（一時ポートの受信側を bind）。
```

**スレッド:** 送信関数は同期だが上限付き。プラグインのグローバル状態はすべて mutex で保護し、
将来の FileMaker Server ビルド（セッションごとの並行呼び出し）でも正しく動くようにする。

**プラグインオプション文字列**（11 文字）: `Zsys` + `1nnYnnn` — Init/Shutdown 有効（Windows では
Winsock の `WSAStartup` / `WSACleanup`）、Idle / Session コールバックは無効（デーモン無し）。

## 10. ビルド・署名・配布

- **ビルドシステム:** CMake。テスト層（FMWrapper 不使用）はどこでもビルドでき、プラグイン層
  （`-DBUILD_PLUGIN=ON`）は `FMWrapper`（`Libraries/` に同梱）をリンクする。
- **macOS:** `.fmplugin` バンドル、`arm64;x86_64`。全バイナリ同梱後に ad-hoc deep 署名:

  ```bash
  codesign --sign - --deep --force --timestamp=none "Zoo-Syslogger.fmplugin"
  codesign --verify --verbose "Zoo-Syslogger.fmplugin"
  ```

- **Windows:** `.fmx64`、`/utf-8` と静的 CRT（`/MT`）でコンパイル。
- **配布:** ad-hoc 署名済みバンドルを GitHub Releases へ。macOS の統合バンドルは
  `Contents/Resources/Windows/` に Windows の `.fmx64` を同梱してもよい。
- **インストール（macOS）:** `~/Library/Application Support/FileMaker/Extensions/`。quarantine は
  `xattr -dr com.apple.quarantine "Zoo-Syslogger.fmplugin"` で解除する。

## 11. FileMaker 利用例

最もシンプルな送信（UDP、local0.info、BOM 付き UTF-8）:

```
zoo_syslog_Send ( "192.168.1.10" ; "ログイン成功: ユーザー" )
```

送信してエラーを確認する（コンパニオン関数の慣習）:

```
Set Variable [ $bytes ; Value: zoo_syslog_Send ( "logs.example.com" ; "テスト" ) ]
If [ $bytes = 0 ]
    # zoo_syslog_LastErrorDetail e.g. "2 host resolution failed: ..."
    Show Custom Dialog [ "syslog failed" ; zoo_syslog_LastErrorDetail ]
End If
```

TCP で error severity:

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

送信前に正確なフレームを確認する（エンコード確認）:

```
zoo_syslog_Build ( "テスト 日本語 メッセージ" ; "info" ; "local0" )
```

## 12. 参考資料

- [RFC 5424 — The Syslog Protocol](https://datatracker.ietf.org/doc/html/rfc5424)
- [RFC 5426 — Transmission of Syslog Messages over UDP](https://datatracker.ietf.org/doc/html/rfc5426)
- [RFC 6587 — Transmission of Syslog Messages over TCP](https://datatracker.ietf.org/doc/html/rfc6587)
- [rsyslog — Adding the BOM to a message](https://www.rsyslog.com/adding-the-bom-to-a-message/)
- [syslog-ng — syslog source options (validate-utf8)](https://syslog-ng.github.io/admin-guide/060_Sources/170_Syslog/000_zoo_syslog_source_options.html)
- FileMaker Plug-in SDK 26.0.1（`PlugInSDK/`）、`FMWrapper/FMXText.h`（`kEncoding_UTF8`）
