#!/usr/bin/env bash
#
# build-mac.sh — build Zoo-Syslogger.fmplugin (macOS, universal) via CMake and
#                ad-hoc deep-sign it.
#
#   ./build-mac.sh            build + sign
#   INSTALL=1 ./build-mac.sh  also copy into ~/.../FileMaker/Extensions/
#
# No external dependencies: the plug-in only uses OS sockets and FMWrapper.
# The framework is taken from the SDK (override with SDK=/path/to/PlugInSDK).
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
SDK="${SDK:-$HERE/../PlugInSDK}"
BUILD="$HERE/build-mac"
PLUGIN_NAME="Zoo-Syslogger"
APP="$BUILD/$PLUGIN_NAME.fmplugin"

[[ -d "$SDK/Libraries/Mac/FMWrapper.framework" ]] || {
    echo "ERROR: FMWrapper.framework not found under: $SDK/Libraries/Mac" >&2; exit 1; }

echo "==> configure (universal arm64 + x86_64)"
cmake -B "$BUILD" -DBUILD_PLUGIN=ON -DSDK_DIR="$SDK" -DCMAKE_BUILD_TYPE=Release >/dev/null

echo "==> build"
cmake --build "$BUILD" --target ZooSyslogger >/dev/null

echo "==> ad-hoc deep sign (after the bundle is fully assembled)"
codesign --remove-signature "$APP" 2>/dev/null || true
codesign --sign - --deep --force --timestamp=none "$APP"

echo "==> verify"
codesign --verify --verbose "$APP"
echo "    arch: $(lipo -archs "$APP/Contents/MacOS/$PLUGIN_NAME")"
echo "    size: $(du -h "$APP/Contents/MacOS/$PLUGIN_NAME" | cut -f1)"
nm -gU "$APP/Contents/MacOS/$PLUGIN_NAME" | grep -i FMExternCallProc || {
    echo "ERROR: FMExternCallProc not exported" >&2; exit 1; }
echo "==> built: $APP"

if [[ "${INSTALL:-0}" == "1" ]]; then
    DEST="$HOME/Library/Application Support/FileMaker/Extensions"
    mkdir -p "$DEST"; rm -rf "$DEST/$PLUGIN_NAME.fmplugin"; cp -R "$APP" "$DEST/"
    echo "==> installed: $DEST/$PLUGIN_NAME.fmplugin  (restart FileMaker Pro)"
fi
