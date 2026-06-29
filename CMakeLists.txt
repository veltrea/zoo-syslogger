#
# CMakeLists.txt — Zoo-Syslogger
#
# Two layers (SPEC §9/§10):
#   * Core + tests  — FileMaker-free, builds & runs anywhere (default).
#                       cmake -B build && cmake --build build && ctest --test-dir build
#   * Plug-in       — links FMWrapper, produces the FileMaker binary.
#                       cmake -B build -DBUILD_PLUGIN=ON && cmake --build build
#
cmake_minimum_required(VERSION 3.16)
project(ZooSyslogger VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# MSVC reads source as the system code page (CP932 here) unless told otherwise;
# our C++ sources contain UTF-8 Japanese literals, so force UTF-8 for all C++
# targets (core, tests, plug-in). Scoped to CXX so the RC compiler is unaffected.
if(MSVC)
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
endif()

option(BUILD_PLUGIN "Build the FileMaker plug-in (links FMWrapper)" OFF)

# Product identity (must match Source/Variant.h, Info.plist.in, ZooSyslogger.rc).
set(ZOO_PRODUCT        "Zoo-Syslogger")
set(ZOO_PRODUCT_LOWER  "zoo-syslogger")
set(ZOO_VERSION        "1.0.0")
set(ZOO_PLUGIN_ID      "Zsys")

set(CORE_SOURCES
    Source/Options.cpp
    Source/SyslogMessage.cpp
    Source/SyslogSender.cpp)

# ---------------------------------------------------------------------------
# Core library (no FMWrapper) — the home of all logic, shared by tests + plugin.
# ---------------------------------------------------------------------------
add_library(zsyscore STATIC ${CORE_SOURCES})
target_include_directories(zsyscore PUBLIC Source)

find_package(Threads REQUIRED)
target_link_libraries(zsyscore PUBLIC Threads::Threads)
if(WIN32)
    target_link_libraries(zsyscore PUBLIC ws2_32)
endif()

if(MSVC)
    target_compile_options(zsyscore PRIVATE /utf-8 /EHsc /W3)
else()
    target_compile_options(zsyscore PRIVATE -Wall -Wextra)
endif()

# ---------------------------------------------------------------------------
# Tests (ctest)
# ---------------------------------------------------------------------------
enable_testing()

add_executable(test_syslogmessage tests/test_syslogmessage.cpp)
target_link_libraries(test_syslogmessage PRIVATE zsyscore)
add_test(NAME syslogmessage COMMAND test_syslogmessage)

add_executable(test_syslogsender tests/test_syslogsender.cpp)
target_link_libraries(test_syslogsender PRIVATE zsyscore)
add_test(NAME syslogsender COMMAND test_syslogsender)

# ---------------------------------------------------------------------------
# Plug-in (opt-in)
# ---------------------------------------------------------------------------
if(BUILD_PLUGIN)
    set(SDK_DIR "${CMAKE_SOURCE_DIR}/../PlugInSDK" CACHE PATH "FileMaker Plug-in SDK root")

    configure_file(${CMAKE_SOURCE_DIR}/Info.plist.in ${CMAKE_BINARY_DIR}/Info.plist @ONLY)

    set(PLUGIN_SOURCES Source/ZooSyslogger.cpp ${CORE_SOURCES})

    if(APPLE)
        add_library(ZooSyslogger MODULE ${PLUGIN_SOURCES})
        set_target_properties(ZooSyslogger PROPERTIES
            BUNDLE TRUE
            BUNDLE_EXTENSION "fmplugin"
            OUTPUT_NAME "${ZOO_PRODUCT}"
            OSX_ARCHITECTURES "arm64;x86_64"
            MACOSX_BUNDLE_INFO_PLIST ${CMAKE_BINARY_DIR}/Info.plist)
        target_include_directories(ZooSyslogger PRIVATE Headers Source)
        target_compile_options(ZooSyslogger PRIVATE -fexceptions)
        if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
            set_target_properties(ZooSyslogger PROPERTIES OSX_DEPLOYMENT_TARGET "11.0")
        endif()
        target_link_options(ZooSyslogger PRIVATE
            -F${SDK_DIR}/Libraries/Mac
            -framework FMWrapper
            -Wl,-exported_symbol,_FMExternCallProc)
        # Correct PkgInfo (FMXT + 4-char plug-in id) inside the bundle.
        file(WRITE ${CMAKE_BINARY_DIR}/PkgInfo "FMXT${ZOO_PLUGIN_ID}")
        add_custom_command(TARGET ZooSyslogger POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_BINARY_DIR}/PkgInfo
                    "$<TARGET_BUNDLE_CONTENT_DIR:ZooSyslogger>/PkgInfo"
            COMMENT "Writing PkgInfo")
        message(STATUS "Plug-in: ${ZOO_PRODUCT}.fmplugin (universal). Ad-hoc sign with build-mac.sh / package-dist.sh.")

    elseif(WIN32)
        enable_language(RC)
        add_library(ZooSyslogger MODULE ${PLUGIN_SOURCES} Source/ZooSyslogger.rc)
        set_target_properties(ZooSyslogger PROPERTIES
            PREFIX "" OUTPUT_NAME "${ZOO_PRODUCT}" SUFFIX ".fmx64")
        target_include_directories(ZooSyslogger PRIVATE Headers Source)
        target_link_libraries(ZooSyslogger PRIVATE
            ${CMAKE_SOURCE_DIR}/Libraries/win64/FMWrapper.lib ws2_32)
        if(MSVC)
            set_property(TARGET ZooSyslogger PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
            target_compile_options(ZooSyslogger PRIVATE /utf-8 /EHsc /O2 /W3)
        endif()

    else() # Linux (FileMaker Server)
        if(NOT DEFINED FM_LINUX_SDK_VER)
            set(FM_LINUX_SDK_VER "U22")  # U22=Ubuntu22/clang-14, U24=Ubuntu24/clang-16
        endif()
        if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
            set(FM_ARCH "arm64")
        else()
            set(FM_ARCH "x64")
        endif()
        set(FMW_DIR "${CMAKE_SOURCE_DIR}/Libraries/linux/${FM_LINUX_SDK_VER}/${FM_ARCH}")
        add_library(ZooSyslogger MODULE ${PLUGIN_SOURCES})
        set_target_properties(ZooSyslogger PROPERTIES
            PREFIX "" OUTPUT_NAME "${ZOO_PRODUCT}" SUFFIX ".fmx"
            INSTALL_RPATH "/opt/FileMaker/lib" BUILD_WITH_INSTALL_RPATH ON)
        target_include_directories(ZooSyslogger PRIVATE Headers Source)
        target_compile_options(ZooSyslogger PRIVATE -fexceptions -fPIC)
        target_link_libraries(ZooSyslogger PRIVATE "${FMW_DIR}/libFMWrapper.so")
    endif()
endif()
