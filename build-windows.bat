@echo off
REM build-windows.bat - build Zoo-Syslogger.fmx64 (64-bit, FileMaker 19+) via CMake + MSVC.
REM
REM   build-windows.bat            -> build\Zoo-Syslogger.fmx64 (Release, static CRT /MT, /utf-8)
REM
REM This file is ASCII-only with CRLF endings on purpose: cmd.exe requires CRLF and
REM mis-parses non-ASCII (CP932) bytes in batch files. Keep it ASCII.
REM
REM Requires: Visual Studio 2019+ (with C++ + CMake), or a standalone CMake on PATH.
REM Only OS sockets (ws2_32) and FMWrapper are linked - no external dependencies.
setlocal enabledelayedexpansion
cd /d "%~dp0"

set "BUILD=build-win"

echo ==^> configure (x64, Release)
cmake -B "%BUILD%" -A x64 -DBUILD_PLUGIN=ON
if errorlevel 1 exit /b 1

echo ==^> build
cmake --build "%BUILD%" --config Release --target ZooSyslogger
if errorlevel 1 exit /b 1

REM CMake places multi-config output under build-win\Release\
set "OUT=%BUILD%\Release\Zoo-Syslogger.fmx64"
if not exist "%OUT%" set "OUT=%BUILD%\Zoo-Syslogger.fmx64"

echo.
echo === Exported entry point ===
dumpbin /nologo /exports "%OUT%" | findstr /i FMExternCallProc
echo === DLL dependencies (expect only system DLLs) ===
dumpbin /nologo /dependents "%OUT%" | findstr /i ".dll"
echo Built: %OUT%
