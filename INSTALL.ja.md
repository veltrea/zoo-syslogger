**他の言語で読む:** [English](INSTALL.md)

# ZooSyslogger のインストール

ZooSyslogger は FileMaker Pro プラグインです。インストールとは、ファイル 1 つを
FileMaker の `Extensions` フォルダーに置き、FileMaker Pro を再起動することです。
**FileMaker Pro 19 以降**（macOS / Windows, 64-bit）が必要です。

このプラグインは **ad-hoc 署名**（Apple Developer ID なし・Authenticode 証明書なし）です。
配布上はこれで問題ありません。ただし「インターネットからダウンロードした」/「開発元が不明」
というガードを **一度だけ** 解除する必要があります。手順は以下のとおりです。

---

## macOS

ファイルは `ZooSyslogger.fmplugin`（`ZooSyslogger-1.0.0-macOS.zip` または `.dmg` の中）。
Universal バイナリ（Apple Silicon + Intel）です。

1. FileMaker Pro が起動していれば **終了** します。

2. ユーザーごとの Extensions フォルダーに **プラグインをコピー** します:

   ```
   ~/Library/Application Support/FileMaker/Extensions/
   ```

   Finder で **移動 → フォルダへ移動…**（`⇧⌘G`）を開き、上のパスを貼り付けて、
   `ZooSyslogger.fmplugin` をそこに入れます。`Extensions` フォルダーが無ければ作成します。

3. **quarantine フラグを解除** します（macOS がダウンロード物に付けるもの）。ターミナルで:

   ```bash
   xattr -dr com.apple.quarantine "~/Library/Application Support/FileMaker/Extensions/ZooSyslogger.fmplugin"
   ```

   または、Finder で `.fmplugin` を右クリック → **開く** を一度実行し、セキュリティ
   ダイアログで「開く」を確認してから、`Extensions/` に移動してもかまいません。

4. **FileMaker Pro を起動** します。プラグインは自動的にロードされます。

5. **確認:** データビューア（または任意の計算式）で次を評価します:

   ```
   syslog_Version
   ```

   `ZooSyslogger 1.0.0` が返れば成功です。5 つの `syslog_*` 関数が **外部関数** の
   「ZooSyslogger」配下に表示されます。

> `syslog_Version` が未定義になる場合、プラグインがロードされていません。フォルダーの
> パスと quarantine 解除を再確認し、FileMaker Pro を完全に終了して再起動してください。
> **FileMaker Pro → 設定 → プラグイン** で有効になっているかも確認できます。

---

## Windows

ファイルは `ZooSyslogger.fmx64`（`ZooSyslogger-1.0.0-Windows-x64.zip` の中）。
FileMaker Pro 19 以降向けの 64-bit プラグインです。

1. FileMaker Pro が起動していれば **終了** します。

2. FileMaker の Extensions フォルダーに **プラグインをコピー** します。例:

   ```
   C:\Program Files\FileMaker\FileMaker Pro 19\Extensions\
   ```

   （`Program Files` へのコピーには管理者の確認が必要です。**続行** をクリック。）

3. **FileMaker Pro を起動** します。初回ロード時、プラグインが Authenticode 署名
   されていないため **「開発元が不明」** の確認が表示されます。**ロード** を選んで許可
   してください。（ad-hoc 配布のプラグインでは想定どおりの挙動です。）

4. **確認:** データビューア（または任意の計算式）で次を評価します:

   ```
   syslog_Version
   ```

   `ZooSyslogger 1.0.0` が返れば成功です。

> **FileMaker Server / WebDirect / Data API は v1.0.0 の対象外** です — Server は
> 未署名プラグインを拒否します。ZooSyslogger 1.0.0 は **FileMaker Pro（デスクトップ）専用** です。

---

## アンインストール

FileMaker Pro を終了し、`Extensions` フォルダーから `ZooSyslogger.fmplugin`（macOS）
または `ZooSyslogger.fmx64`（Windows）を削除して、再起動します。

## テストメッセージを送る

syslog 受信側を待ち受けさせた状態で（簡易 UDP テストなら `nc -u -l 514`、または
rsyslog/syslog-ng）、データビューアで評価します:

```
syslog_Send ( "127.0.0.1" ; "ZooSyslogger テスト メッセージ" )
```

0 以外の戻り値は送信バイト数です。`0` は失敗で、理由は `syslog_LastErrorDetail` で
取得できます。エラーコードは [SPEC.ja.md](SPEC.ja.md) §8 を参照してください。
