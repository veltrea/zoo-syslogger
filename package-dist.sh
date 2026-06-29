#!/usr/bin/env bash
#
# package-dist.sh — assemble per-platform artifacts into one release folder,
#   ad-hoc deep-sign the macOS bundle, and produce DMG/ZIP archives.
#
#   Expected inputs (collect the outputs of build-*.sh into dist/):
#     dist/macos-universal/Zoo-Syslogger.fmplugin   (universal, signed here)
#     dist/windows-x64/Zoo-Syslogger.fmx64          (64-bit, FM19+)
#   Optional:
#     dist/linux-x64/Zoo-Syslogger.fmx              (FileMaker Server on Linux)
#
#   Output: dist/release/Zoo-Syslogger-<VER>/ and dist/release/*.zip / *.dmg
#
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
cd "$HERE"

VER="$(grep -E '^#define[[:space:]]+ZOO_VERSION[[:space:]]+"' Source/Variant.h \
        | sed -E 's/.*"([^"]+)".*/\1/' | head -1)"
VER="${VER:-1.0.0}"
NAME="Zoo-Syslogger"
REL="dist/release/$NAME-$VER"
ARCH_DIR="dist/release"

echo "==> $NAME $VER packaging"
rm -rf "$REL"
mkdir -p "$REL/macOS" "$REL/Windows" "$REL/Linux"

have () { [[ -e "$1" ]]; }
warn_missing () { echo "   (skip, not found): $1"; }

# --- macOS (universal, signed) ---------------------------------------------
if have "dist/macos-universal/$NAME.fmplugin"; then
    cp -R "dist/macos-universal/$NAME.fmplugin" "$REL/macOS/"
    echo "==> macOS: ad-hoc deep sign (after staging)"
    codesign --remove-signature "$REL/macOS/$NAME.fmplugin" 2>/dev/null || true
    codesign --sign - --deep --force --timestamp=none "$REL/macOS/$NAME.fmplugin"
    codesign --verify --verbose "$REL/macOS/$NAME.fmplugin"
    echo "   arch: $(lipo -archs "$REL/macOS/$NAME.fmplugin/Contents/MacOS/$NAME")"
else
    warn_missing "dist/macos-universal/$NAME.fmplugin"; rmdir "$REL/macOS" 2>/dev/null || true
fi

# --- Windows x64 ------------------------------------------------------------
if have "dist/windows-x64/$NAME.fmx64"; then
    cp "dist/windows-x64/$NAME.fmx64" "$REL/Windows/$NAME.fmx64"
    echo "==> Windows x64: $(du -h "$REL/Windows/$NAME.fmx64" | cut -f1)"
else
    warn_missing "dist/windows-x64/$NAME.fmx64"; rmdir "$REL/Windows" 2>/dev/null || true
fi

# --- Linux x64 (optional, FileMaker Server) --------------------------------
if have "dist/linux-x64/$NAME.fmx"; then
    cp "dist/linux-x64/$NAME.fmx" "$REL/Linux/$NAME.fmx"
    echo "==> Linux x64: $(du -h "$REL/Linux/$NAME.fmx" | cut -f1)"
else
    warn_missing "dist/linux-x64/$NAME.fmx"; rmdir "$REL/Linux" 2>/dev/null || true
fi

# --- docs -------------------------------------------------------------------
for d in README.md README.ja.md SPEC.md SPEC.ja.md INSTALL.md INSTALL.ja.md \
         CHANGELOG.md CHANGELOG.ja.md LICENSE; do
    [[ -f "$d" ]] && cp "$d" "$REL/"
done

# --- archives ---------------------------------------------------------------
echo "==> archiving"
( cd "$ARCH_DIR" && rm -f "$NAME-$VER"*.zip "$NAME-$VER"*.dmg )

# zip a folder without AppleDouble metadata. Plain `ditto -c -k` serialises
# resource forks and extended attributes (notably the com.apple.provenance
# xattr macOS Sequoia stamps on every file) into ._* / .__* sidecar entries.
# When such a zip is expanded with command-line unzip, those sidecars land
# *inside* the signed .fmplugin bundle as unsealed resources, so
# `codesign --verify` fails with "a sealed resource is missing or invalid".
# --norsrc --noextattr drops that metadata; the embedded/CodeResources seal is
# unaffected, so the extracted bundle still verifies. (The DMG path is fine as
# is: hdiutil stores xattrs natively in HFS+, producing no ._* files.)
zip_clean () { ditto -c -k --keepParent --norsrc --noextattr "$1" "$2"; }

if have "$REL/macOS/$NAME.fmplugin"; then
    hdiutil create -quiet -volname "$NAME $VER" -srcfolder "$REL/macOS" \
        -ov -format UDZO "$ARCH_DIR/$NAME-$VER-macOS.dmg"
    ( cd "$REL" && zip_clean macOS "../$NAME-$VER-macOS.zip" )
    echo "   macOS: $NAME-$VER-macOS.dmg / .zip"
fi
[[ -e "$REL/Windows/$NAME.fmx64" ]] && ( cd "$REL" && zip_clean Windows "../$NAME-$VER-Windows-x64.zip" ) && echo "   Windows x64 zip"
[[ -e "$REL/Linux/$NAME.fmx" ]]    && ( cd "$REL" && zip_clean Linux "../$NAME-$VER-Linux-x64.zip" )   && echo "   Linux zip"

( cd "$ARCH_DIR" && zip_clean "$NAME-$VER" "$NAME-$VER-all.zip" )
echo "   all: $NAME-$VER-all.zip"

echo
echo "==> done: $REL"
find "$REL" -type f | sort | sed 's/^/   /'
