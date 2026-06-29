#!/usr/bin/env bash
#
# build-linux.sh — build Zoo-Syslogger.fmx (FileMaker Server on Linux) via CMake.
#
#   ./build-linux.sh                 build for the host arch, SDK U22
#   FM_LINUX_SDK_VER=U24 ./build-linux.sh   use the Ubuntu24/clang16 libFMWrapper.so
#
# The matching Libraries/linux/<U22|U24>/<x64|arm64>/libFMWrapper.so must exist.
# At runtime FileMaker Server resolves libFMWrapper.so from /opt/FileMaker/lib
# (rpath baked in). Only OS sockets are used — no other runtime dependency.
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
BUILD="$HERE/build-linux"
SDK_VER="${FM_LINUX_SDK_VER:-U22}"
CXX="${CXX:-clang++}"

echo "==> configure (SDK $SDK_VER, $CXX)"
cmake -B "$BUILD" -DBUILD_PLUGIN=ON -DFM_LINUX_SDK_VER="$SDK_VER" \
      -DCMAKE_CXX_COMPILER="$CXX" -DCMAKE_BUILD_TYPE=Release >/dev/null

echo "==> build"
cmake --build "$BUILD" --target ZooSyslogger >/dev/null

OUT="$BUILD/Zoo-Syslogger.fmx"
echo "==> built: $OUT"
file "$OUT"
if   command -v readelf >/dev/null; then readelf --dyn-syms "$OUT" | grep FMExternCallProc || echo "WARN: entry point not found";
elif command -v nm      >/dev/null; then nm -D "$OUT" | grep FMExternCallProc || echo "WARN: entry point not found";
else echo "    (install readelf/nm to verify the exported entry point)"; fi
