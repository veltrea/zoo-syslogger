//
//  ZooSyslogger.cpp — FileMaker glue for the Zoo-Syslogger syslog plug-in.
//
//  Deliberately thin: pull the arguments out as UTF-8, hand them to the pure
//  layers (Options / SyslogMessage / SyslogSender), and write the result back.
//  No business logic lives here — it is all in the FileMaker-free core so it can
//  be unit-tested with ctest (see tests/). UTF-8 goes straight from FileMaker's
//  text into the socket, so the Windows CP932 "dame-moji" round-trip problem
//  never arises (SPEC §4.1).
//
//  Functions (registered with the zoo_syslog_ prefix; SPEC §7):
//    zoo_syslog_Send            ( host ; message { ; severity ; facility ; options } ) -> number
//    zoo_syslog_Build           ( message { ; severity ; facility ; options } )        -> text
//    zoo_syslog_Version                                                                -> text
//    zoo_syslog_LastError                                                              -> number
//    zoo_syslog_LastErrorDetail                                                        -> text
//
//  Error model (SPEC §8) — verified empirically on FileMaker Pro 19.6: a plug-in
//  EXTERNAL FUNCTION cannot surface errors through Get(LastError) /
//  Get(LastExternalErrorDetail). Returning kPluginErrResult only makes the calc
//  evaluate to "?"; Get(LastError) stays 0 (that channel is for plug-in SCRIPT
//  STEPS, not functions). So we use the BaseElements convention: zoo_syslog_Send
//  returns the bytes sent on success (0 on failure), and the most recent status
//  is read back via the companion zoo_syslog_LastError / zoo_syslog_LastErrorDetail.
//
//  Attribution: the plug-in scaffolding (entry point FMExternCallProc, the
//  whichCall dispatch, function registration and GetString handling) is based on
//  Mark Banks' SimplePlugin template — http://banks.id.au/filemaker/plugins/simpleplugin/
//  Copyright (c) 2009 Mark Banks, licensed under the BSD 3-Clause License.
//  See LICENSE ("Third Party") for the full notice.
//

#define FMX_USE_UNIQUE_PTR 1

#include "FMWrapper/FMXTypes.h"
#include "FMWrapper/FMXText.h"
#include "FMWrapper/FMXFixPt.h"
#include "FMWrapper/FMXData.h"
#include "FMWrapper/FMXCalcEngine.h"
#include "FMWrapper/FMXExtern.h"

#include "Variant.h"
#include "Options.h"
#include "SyslogMessage.h"
#include "SyslogSender.h"

#include <mutex>
#include <string>
#include <vector>

// ============================================================================
//  Plug-in identity
// ============================================================================

static const char* const kPluginID   = ZOO_PLUGIN_ID;     // "Zsys"
static const char* const kPluginName = ZOO_PRODUCT;        // "Zoo-Syslogger"

// Options string tail (ID 4 chars + these 7 = 11). Per SPEC §9:
//   idx5='1' (fixed)
//   idx6='n' (no Configure button)
//   idx7='n' (fixed)
//   idx8='Y' (Init/Shutdown — needed so Winsock WSAStartup/WSACleanup run)
//   idx9='n' (Idle — no daemon, fire-and-forget)
//   idx10='n' (no Session/File/Schema callbacks)
//   idx11='n' (fixed)
static const char* const kOptionsTail = "1nnYnnn";

enum {
    kFnSend            = 100,
    kFnBuild           = 110,
    kFnVersion         = 120,
    kFnLastError       = 130,
    kFnLastErrorDetail = 140
};

// Internal C-function errcode: every function evaluates successfully (returns
// kErrNone) and conveys status through its return value / the companion
// last-error functions — never through kPluginErrResult, which the FileMaker
// calc engine does NOT surface for external functions (only for script steps).
enum {
    kErrNone  = 0,
    kErrParam = 960   // conventional "parameter error" for the rare hard failure
};

// ----------------------------------------------------------------------------
//  Last-error state (BaseElements-style companion: zoo_syslog_LastError / _Detail).
//  An external function's error cannot reach Get(LastError) for callers, so we
//  stash the most recent send's status here and expose it via two functions.
//  Mutex-guarded so a future FileMaker Server build stays correct (SPEC §9).
// ----------------------------------------------------------------------------
static std::mutex  gErrMutex;
static int         gLastCode = 0;     // 0 = ok, 1..8 = SPEC §8 category
static std::string gLastDetail;       // human-readable, begins with the code

static void SetLastError ( int code, const std::string& detail )
{
    std::lock_guard<std::mutex> lock ( gErrMutex );
    gLastCode   = code;
    gLastDetail = detail;
}

// ============================================================================
//  fmx <-> std::string (UTF-8)
// ============================================================================

static std::string TextToUTF8 ( const fmx::Text& t )
{
    const fmx::uint32 units = t.GetSize ();          // UTF-16 code units
    if ( units == 0 ) return std::string ();
    // Worst case 3 UTF-8 bytes per BMP unit (surrogate pairs are 2 bytes/unit).
    std::vector<char> buf ( static_cast<size_t> ( units ) * 3 + 4, '\0' );
    const fmx::uint32 n = t.GetBytesEx ( buf.data (), static_cast<fmx::uint32> ( buf.size () ),
                                         0, fmx::Text::kSize_End, fmx::Text::kEncoding_UTF8 );
    // GetBytesEx returns bytes written including the trailing NUL; trim it.
    size_t len = ( n > 0 ) ? static_cast<size_t> ( n ) : 0;
    while ( len > 0 && buf[len - 1] == '\0' ) --len;
    return std::string ( buf.data (), len );
}

static std::string ArgUTF8 ( const fmx::DataVect& parms, fmx::uint32 idx )
{
    if ( idx >= parms.Size () ) return std::string ();
    const fmx::Data& a ( parms.At ( idx ) );
    if ( a.IsEmpty () ) return std::string ();
    return TextToUTF8 ( a.GetAsText () );
}

static void SetResultInt ( fmx::int32 v, fmx::Data& result )
{
    fmx::FixPtUniquePtr n;
    n->AssignInt ( v );
    result.SetAsNumber ( *n );
}

// Assign raw UTF-8 bytes (may include the EF BB BF BOM = U+FEFF) as the result.
static void SetResultUTF8 ( const std::string& utf8, const fmx::Locale& locale,
                            fmx::Data& result )
{
    fmx::TextUniquePtr text;
    if ( !utf8.empty () ) {
        text->AssignWithLength ( utf8.data (), static_cast<fmx::uint32> ( utf8.size () ),
                                 fmx::Text::kEncoding_UTF8 );
    } else {
        text->Assign ( "", fmx::Text::kEncoding_UTF8 );
    }
    result.SetAsText ( *text, locale );
}

// ============================================================================
//  External functions
// ============================================================================

// Human-readable message for a SendError (matches the SPEC §8 categories).
static const char* SendErrorMsg ( zsys::SendError e )
{
    switch ( e ) {
        case zsys::SendError::Resolve: return "host resolution failed";
        case zsys::SendError::Socket:  return "socket creation failed";
        case zsys::SendError::Connect: return "TCP connect failed";
        case zsys::SendError::Send:    return "send failed";
        case zsys::SendError::Timeout: return "timeout";
        default:                       return "ok";
    }
}

// Record a failure (code 1..8 + "code message[: detail]") and return 0 as the
// function value. zoo_syslog_Send returns 0 bytes on failure; callers inspect
// zoo_syslog_LastError / zoo_syslog_LastErrorDetail.
static fmx::errcode Fail ( int code, const std::string& msg, fmx::Data& result )
{
    SetLastError ( code, std::to_string ( code ) + " " + msg );
    SetResultInt ( 0, result );
    return kErrNone;
}

static FMX_PROC(fmx::errcode) Do_Send ( short, const fmx::ExprEnv&,
                                        const fmx::DataVect& parms, fmx::Data& result )
{
    try {
        const std::string host    = ArgUTF8 ( parms, 0 );
        const std::string message = ArgUTF8 ( parms, 1 );
        if ( host.empty () || message.empty () )
            return Fail ( 1, "missing argument: host or message is empty", result );

        int severity = 6, facility = 16;
        if ( !zsys::ParseSeverity ( ArgUTF8 ( parms, 2 ), severity ) )
            return Fail ( 8, "severity out of range or unknown name", result );
        if ( !zsys::ParseFacility ( ArgUTF8 ( parms, 3 ), facility ) )
            return Fail ( 8, "facility out of range or unknown name", result );

        zsys::Options o; std::string perr;
        if ( !zsys::Options::Parse ( ArgUTF8 ( parms, 4 ), o, perr ) )
            return Fail ( 7, "invalid options JSON: " + perr, result );

        const std::string frame   = zsys::BuildFrame ( message, severity, facility, o );
        const std::string payload = o.tcp ? zsys::OctetCountFrame ( frame ) : frame;

        std::string detail;
        zsys::SendError err = o.tcp
            ? zsys::SendTCP ( host, o.port, payload, o.timeoutMs, detail )
            : zsys::SendUDP ( host, o.port, payload, detail );

        if ( err == zsys::SendError::None ) {
            SetLastError ( 0, "" );
            SetResultInt ( static_cast<fmx::int32> ( payload.size () ), result );  // bytes sent
            return kErrNone;
        }
        std::string msg = SendErrorMsg ( err );
        if ( !detail.empty () ) msg += ": " + detail;
        return Fail ( static_cast<int> ( err ), msg, result );
    } catch ( ... ) {
        return Fail ( 5, "send failed: unexpected exception", result );
    }
}

static FMX_PROC(fmx::errcode) Do_Build ( short, const fmx::ExprEnv&,
                                         const fmx::DataVect& parms, fmx::Data& result )
{
    // minArgs = 1, so parms always carries the message; inherit its locale.
    // zoo_syslog_Build returns text, so on error it returns empty text and records
    // the reason in the companion last-error state.
    const fmx::Locale& loc = parms.At ( 0 ).GetLocale ();
    auto buildFail = [&] ( int code, const std::string& msg ) -> fmx::errcode {
        SetLastError ( code, std::to_string ( code ) + " " + msg );
        SetResultUTF8 ( "", loc, result );
        return kErrNone;
    };
    try {
        const std::string message = ArgUTF8 ( parms, 0 );

        int severity = 6, facility = 16;
        if ( !zsys::ParseSeverity ( ArgUTF8 ( parms, 1 ), severity ) )
            return buildFail ( 8, "severity out of range or unknown name" );
        if ( !zsys::ParseFacility ( ArgUTF8 ( parms, 2 ), facility ) )
            return buildFail ( 8, "facility out of range or unknown name" );
        zsys::Options o; std::string perr;
        if ( !zsys::Options::Parse ( ArgUTF8 ( parms, 3 ), o, perr ) )
            return buildFail ( 7, "invalid options JSON: " + perr );

        std::string frame = zsys::BuildFrame ( message, severity, facility, o );
        if ( o.tcp ) frame = zsys::OctetCountFrame ( frame );

        SetLastError ( 0, "" );
        SetResultUTF8 ( frame, loc, result );
        return kErrNone;
    } catch ( ... ) {
        return buildFail ( 5, "build failed: unexpected exception" );
    }
}

static FMX_PROC(fmx::errcode) Do_LastError ( short, const fmx::ExprEnv&,
                                             const fmx::DataVect&, fmx::Data& result )
{
    std::lock_guard<std::mutex> lock ( gErrMutex );
    SetResultInt ( gLastCode, result );
    return kErrNone;
}

static FMX_PROC(fmx::errcode) Do_LastErrorDetail ( short, const fmx::ExprEnv&,
                                                   const fmx::DataVect&, fmx::Data& result )
{
    fmx::LocaleUniquePtr loc;
    std::lock_guard<std::mutex> lock ( gErrMutex );
    SetResultUTF8 ( gLastDetail, *loc, result );
    return kErrNone;
}

static FMX_PROC(fmx::errcode) Do_Version ( short, const fmx::ExprEnv&,
                                           const fmx::DataVect&, fmx::Data& result )
{
    try {
        fmx::LocaleUniquePtr loc;
        SetResultUTF8 ( ZOO_VERSION_STRING, *loc, result );
        return kErrNone;
    } catch ( ... ) {
        return kErrParam;
    }
}

// ============================================================================
//  Registration
// ============================================================================

static const fmx::uint32 kFlags =
    fmx::ExprEnv::kDisplayInAllDialogs | fmx::ExprEnv::kFutureCompatible;

struct FnDef {
    short              id;
    const char*        name;
    const char*        proto;
    const char*        desc;
    short              minArgs;
    short              maxArgs;
    fmx::ExtPluginType fn;
};

static const FnDef kFns[] = {
    { kFnSend,    "zoo_syslog_Send",
      "zoo_syslog_Send ( host ; message ; severity ; facility ; options )",
      "RFC 5424 syslog メッセージを UDP/TCP で送信。成功=送信バイト数、失敗=0。詳細は zoo_syslog_LastError / zoo_syslog_LastErrorDetail", 2, 5, Do_Send },
    { kFnBuild,   "zoo_syslog_Build",
      "zoo_syslog_Build ( message ; severity ; facility ; options )",
      "送信せずに RFC 5424 フレーム文字列を組み立てて返す(エンコード確認用)。エラー時は空文字", 1, 4, Do_Build },
    { kFnVersion, "zoo_syslog_Version",
      "zoo_syslog_Version",
      "プラグインのバージョン文字列を返す(例: Zoo-Syslogger 1.0.0)", 0, 0, Do_Version },
    { kFnLastError, "zoo_syslog_LastError",
      "zoo_syslog_LastError",
      "直近の zoo_syslog_Send / zoo_syslog_Build の数値エラーコードを返す(0=成功、1-8=エラー)", 0, 0, Do_LastError },
    { kFnLastErrorDetail, "zoo_syslog_LastErrorDetail",
      "zoo_syslog_LastErrorDetail",
      "直近の zoo_syslog_Send / zoo_syslog_Build のエラー詳細文字列を返す(成功時は空)", 0, 0, Do_LastErrorDetail },
};

static fmx::errcode RegisterOne ( fmx::int16 version, const fmx::QuadChar& id, const FnDef& f )
{
    fmx::TextUniquePtr tName;  tName->Assign ( f.name,  fmx::Text::kEncoding_UTF8 );
    fmx::TextUniquePtr tProto; tProto->Assign ( f.proto, fmx::Text::kEncoding_UTF8 );

    if ( version >= k150ExtnVersion ) {
        fmx::TextUniquePtr tDesc; tDesc->Assign ( f.desc, fmx::Text::kEncoding_UTF8 );
        return fmx::ExprEnv::RegisterExternalFunctionEx (
            id, f.id, *tName, *tProto, *tDesc, f.minArgs, f.maxArgs, kFlags, f.fn );
    }
    return fmx::ExprEnv::RegisterExternalFunction (
        id, f.id, *tName, *tProto, f.minArgs, f.maxArgs, kFlags, f.fn );
}

static fmx::ptrtype Do_PluginInit ( fmx::int16 version )
{
    if ( version < k140ExtnVersion ) return kDoNotEnable;

    const fmx::QuadCharUniquePtr id ( kPluginID[0], kPluginID[1], kPluginID[2], kPluginID[3] );

    fmx::errcode err = kErrNone;
    for ( const FnDef& f : kFns )
        err |= RegisterOne ( version, *id, f );

    if ( err != kErrNone ) return kDoNotEnable;

    zsys::NetInit ();   // WSAStartup on Windows; no-op elsewhere
    return kCurrentExtnVersion;
}

static void Do_PluginShutdown ( void )
{
    const fmx::QuadCharUniquePtr id ( kPluginID[0], kPluginID[1], kPluginID[2], kPluginID[3] );
    for ( const FnDef& f : kFns )
        static_cast<void> ( fmx::ExprEnv::UnRegisterExternalFunction ( *id, f.id ) );
    zsys::NetCleanup ();
}

// ============================================================================
//  GetString
// ============================================================================

static void WriteString ( const char* src, fmx::uint16* buf )
{
    fmx::TextUniquePtr t;
    t->Assign ( src, fmx::Text::kEncoding_UTF8 );
    const fmx::uint32 n ( t->GetSize () );
    t->GetUnicode ( buf, 0, n );
    buf[n] = 0;
}

static void Do_GetString ( fmx::uint32 which, fmx::uint16* buf )
{
    switch ( which ) {
        case kFMXT_NameStr:
        case kFMXT_AppConfigStr:
            WriteString ( kPluginName, buf );
            break;
        case kFMXT_OptionsStr: {
            std::string opts ( kPluginID );
            opts += kOptionsTail;
            WriteString ( opts.c_str (), buf );
            break;
        }
        default:
            buf[0] = 0;
            break;
    }
}

// ============================================================================
//  Entry point
// ============================================================================

FMX_ExternCallPtr gFMX_ExternCallPtr ( nullptr );

void FMX_ENTRYPT FMExternCallProc ( FMX_ExternCallPtr pb )
{
    gFMX_ExternCallPtr = pb;

    switch ( pb->whichCall ) {
        case kFMXT_Init:
            pb->result = Do_PluginInit ( pb->extnVersion );
            break;
        case kFMXT_Shutdown:
            Do_PluginShutdown ();
            break;
        case kFMXT_GetString:
            Do_GetString ( static_cast<fmx::uint32> ( pb->parm1 ),
                           reinterpret_cast<fmx::uint16*> ( pb->result ) );
            break;
        default:
            break;
    }
}
