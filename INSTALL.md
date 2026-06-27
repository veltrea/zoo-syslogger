**Read this in other languages:** [日本語](INSTALL.ja.md)

# Installing ZooSyslogger

ZooSyslogger is a FileMaker Pro plug-in. Installing it means putting one file in
FileMaker's `Extensions` folder and restarting FileMaker Pro. Requires **FileMaker
Pro 19 or later** (macOS or Windows, 64-bit).

The plug-in is **ad-hoc signed** (no Apple Developer ID, no Authenticode certificate).
That is fine for distribution — you just have to clear the "downloaded from the
internet" / "unknown developer" guard once. The steps below show how.

---

## macOS

The file is `ZooSyslogger.fmplugin` (inside `ZooSyslogger-1.0.0-macOS.zip` or the
`.dmg`). It is a Universal binary (Apple Silicon + Intel).

1. **Quit FileMaker Pro** if it is running.

2. **Copy the plug-in** into your per-user Extensions folder:

   ```
   ~/Library/Application Support/FileMaker/Extensions/
   ```

   In Finder: **Go → Go to Folder…** (`⇧⌘G`), paste the path above, and drop
   `ZooSyslogger.fmplugin` there. Create the `Extensions` folder if it does not exist.

3. **Clear the quarantine flag** (macOS sets this on anything downloaded). In Terminal:

   ```bash
   xattr -dr com.apple.quarantine "~/Library/Application Support/FileMaker/Extensions/ZooSyslogger.fmplugin"
   ```

   Alternatively, right-click the `.fmplugin` in Finder → **Open** once and confirm
   ("Open" in the security dialog), then move it into `Extensions/`.

4. **Launch FileMaker Pro.** The plug-in loads automatically.

5. **Verify:** open the Data Viewer (or any calculation) and evaluate:

   ```
   syslog_Version
   ```

   It should return `ZooSyslogger 1.0.0`. The five `syslog_*` functions now appear
   under **External Functions** as "ZooSyslogger".

> If `syslog_Version` is undefined, the plug-in did not load. Re-check the folder
> path and that quarantine was cleared, then fully quit and relaunch FileMaker Pro.
> You can also confirm it is enabled in **FileMaker Pro → Settings → Plug-Ins**.

---

## Windows

The file is `ZooSyslogger.fmx64` (inside `ZooSyslogger-1.0.0-Windows-x64.zip`).
It is a 64-bit plug-in for FileMaker Pro 19+.

1. **Quit FileMaker Pro** if it is running.

2. **Copy the plug-in** into FileMaker's Extensions folder, e.g.:

   ```
   C:\Program Files\FileMaker\FileMaker Pro 19\Extensions\
   ```

   (Copying into `Program Files` needs administrator confirmation — click **Continue**.)

3. **Launch FileMaker Pro.** On the first load it shows an **"unknown developer"**
   confirmation because the plug-in is not Authenticode-signed. Choose **Load** /
   allow it. (This is expected for an ad-hoc-distributed plug-in.)

4. **Verify:** open the Data Viewer (or any calculation) and evaluate:

   ```
   syslog_Version
   ```

   It should return `ZooSyslogger 1.0.0`.

> **FileMaker Server / WebDirect / Data API are not targeted in v1.0.0** — Server
> rejects unsigned plug-ins. ZooSyslogger 1.0.0 is for **FileMaker Pro (desktop)** only.

---

## Uninstall

Quit FileMaker Pro, delete `ZooSyslogger.fmplugin` (macOS) or `ZooSyslogger.fmx64`
(Windows) from the `Extensions` folder, and relaunch.

## Send a test message

With a syslog receiver listening (e.g. `nc -u -l 514` for a quick UDP test, or
rsyslog/syslog-ng), evaluate in the Data Viewer:

```
syslog_Send ( "127.0.0.1" ; "ZooSyslogger テスト メッセージ" )
```

A non-zero return value is the number of bytes sent. `0` means failure — call
`syslog_LastErrorDetail` for the reason. See [SPEC.md](SPEC.md) §8 for error codes.
