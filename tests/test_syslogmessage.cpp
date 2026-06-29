//
//  test_syslogmessage.cpp — unit tests for the FileMaker-free core.
//
//  Covers: severity/facility parsing, PRI, RFC 3339 timestamp formatting,
//  PRINTUSASCII header normalization, BOM-prefixed MSG, the full RFC 5424 frame,
//  RFC 6587 octet-counting, and the options JSON parser. No sockets, no FileMaker.
//
#include "../Source/SyslogMessage.h"
#include "../Source/Options.h"
#include "../Source/Variant.h"

#include <ctime>
#include <iostream>
#include <string>

using zsys::Options;

// Portable timegm (POSIX has timegm; MSVC has _mkgmtime).
static std::time_t TimegmUtc ( std::tm* tmv )
{
#if defined(_WIN32)
    return _mkgmtime ( tmv );
#else
    return timegm ( tmv );
#endif
}

static int g_fail = 0;

static void okStr ( const std::string& got, const std::string& want, const char* label )
{
    if ( got == want ) {
        std::cout << "  ok   " << label << "\n";
    } else {
        std::cout << "  FAIL " << label << "\n        got : \"" << got
                  << "\"\n        want: \"" << want << "\"\n";
        ++g_fail;
    }
}
static void okBool ( bool got, bool want, const char* label )
{
    okStr ( got ? "true" : "false", want ? "true" : "false", label );
}
static void okInt ( long got, long want, const char* label )
{
    okStr ( std::to_string ( got ), std::to_string ( want ), label );
}
static void okTrue ( bool cond, const char* label )
{
    okStr ( cond ? "true" : "false", "true", label );
}

static bool contains ( const std::string& h, const std::string& n )
{
    return h.find ( n ) != std::string::npos;
}

// ---------------------------------------------------------------------------

static void test_severity_facility ()
{
    std::cout << "[severity / facility]\n";
    int v = -1;
    okTrue ( zsys::ParseSeverity ( "info", v ) && v == 6,   "severity name info=6" );
    okTrue ( zsys::ParseSeverity ( "err", v )  && v == 3,   "severity name err=3" );
    okTrue ( zsys::ParseSeverity ( "0", v )    && v == 0,   "severity number 0" );
    okTrue ( zsys::ParseSeverity ( "7", v )    && v == 7,   "severity number 7" );
    okTrue ( zsys::ParseSeverity ( "", v )     && v == 6,   "severity empty=>info" );
    okBool ( zsys::ParseSeverity ( "8", v ),   false,       "severity 8 out of range" );
    okBool ( zsys::ParseSeverity ( "nope", v ), false,      "severity unknown name" );

    okTrue ( zsys::ParseFacility ( "local0", v ) && v == 16, "facility local0=16" );
    okTrue ( zsys::ParseFacility ( "local7", v ) && v == 23, "facility local7=23" );
    okTrue ( zsys::ParseFacility ( "daemon", v ) && v == 3,  "facility daemon=3" );
    okTrue ( zsys::ParseFacility ( "16", v )     && v == 16, "facility number 16" );
    okTrue ( zsys::ParseFacility ( "", v )       && v == 16, "facility empty=>local0" );
    okBool ( zsys::ParseFacility ( "24", v ),    false,      "facility 24 out of range" );
    okBool ( zsys::ParseFacility ( "local8", v ), false,     "facility local8 invalid" );

    okInt ( zsys::Prival ( 6, 16 ), 134, "PRIVAL local0.info = 134" );
    okInt ( zsys::Prival ( 0, 0 ),  0,   "PRIVAL kern.emerg = 0" );
    okInt ( zsys::Prival ( 7, 23 ), 191, "PRIVAL local7.debug = 191" );
}

static void test_ascii_header ()
{
    std::cout << "[ASCII header normalization]\n";
    okStr ( zsys::AsciiHeaderField ( "mymac", 255 ), "mymac",  "ascii passthrough" );
    okStr ( zsys::AsciiHeaderField ( "", 255 ),      "-",      "empty => NILVALUE" );
    okStr ( zsys::AsciiHeaderField ( "a b", 255 ),   "a-b",    "space replaced (PRINTUSASCII)" );
    // 日本 is 6 UTF-8 bytes, each becomes '-'
    okStr ( zsys::AsciiHeaderField ( "日本", 255 ),   "------", "japanese => dashes per byte" );
    okStr ( zsys::AsciiHeaderField ( "abcdef", 3 ),  "abc",    "clamp to maxLen" );
}

static void test_timestamp ()
{
    std::cout << "[RFC 3339 timestamp]\n";
    // 2026-06-26T12:34:56 UTC wall clock, .789 ms, +09:00 offset.
    std::tm tmv{};
    tmv.tm_year = 2026 - 1900; tmv.tm_mon = 5; tmv.tm_mday = 26;
    tmv.tm_hour = 12; tmv.tm_min = 34; tmv.tm_sec = 56;
    std::time_t secs = TimegmUtc ( &tmv );
    std::string ts = zsys::Rfc3339FromParts ( secs, 789, 9 * 3600 );
    okStr ( ts, "2026-06-26T12:34:56.789+09:00", "formatted +09:00 with ms" );

    std::string utc = zsys::Rfc3339FromParts ( secs, 0, 0 );
    okStr ( utc, "2026-06-26T12:34:56.000+00:00", "zero offset => +00:00" );

    std::string neg = zsys::Rfc3339FromParts ( secs, 5, -5 * 3600 - 30 * 60 );
    okStr ( neg, "2026-06-26T12:34:56.005-05:30", "negative half-hour offset" );

    // Live timestamp should at least be well-formed.
    std::string live = zsys::Rfc3339LocalTimestamp ();
    okTrue ( live.size () >= 25 && live[4] == '-' && live[10] == 'T' &&
             ( live[19] == '.' ), "live timestamp shape" );
}

static void test_build_frame ()
{
    std::cout << "[build frame]\n";
    Options o;
    o.hostname = "mymac";          // pin host so the test is deterministic
    o.appName  = "FileMaker";
    const std::string ts = "2026-06-26T12:34:56.789+09:00";
    const std::string msg = "ログイン成功: ユーザー";

    std::string frame = zsys::BuildFrame ( msg, 6, 16, o, ts );

    okTrue ( frame.rfind ( "<134>1 ", 0 ) == 0,            "starts with <134>1 SP" );
    okTrue ( contains ( frame, " mymac FileMaker - - - " ), "header host/app/nilvalues" );
    okTrue ( contains ( frame, ts ),                        "contains timestamp" );
    okTrue ( contains ( frame, "\xEF\xBB\xBF" ),            "MSG carries UTF-8 BOM" );
    okTrue ( contains ( frame, msg ),                       "MSG carries japanese body" );
    // BOM must immediately precede the message body.
    okTrue ( contains ( frame, std::string ( "\xEF\xBB\xBF" ) + msg ), "BOM directly before MSG" );

    // bom:false drops the BOM.
    Options nob = o; nob.bom = false;
    std::string frame2 = zsys::BuildFrame ( msg, 6, 16, nob, ts );
    okBool ( contains ( frame2, "\xEF\xBB\xBF" ), false, "bom:false omits BOM" );
    okTrue ( contains ( frame2, std::string ( "- " ) + msg ), "MSG right after SD SP" );

    // structuredData passthrough.
    Options sd = o; sd.structuredData = "[exampleSDID@32473 iut=\"3\"]";
    std::string frame3 = zsys::BuildFrame ( msg, 3, 19, sd, ts );
    okTrue ( frame3.rfind ( "<155>1 ", 0 ) == 0,          "PRI local3.err = <155>" );
    okTrue ( contains ( frame3, "[exampleSDID@32473 iut=\"3\"]" ), "structuredData passthrough" );
}

static void test_octet_count ()
{
    std::cout << "[octet counting (RFC 6587)]\n";
    Options o; o.hostname = "h";
    const std::string ts = "2026-06-26T12:34:56.789+09:00";
    std::string frame = zsys::BuildFrame ( "abc", 6, 16, o, ts );
    std::string octet = zsys::OctetCountFrame ( frame );

    // Prefix number must equal the byte length of the frame.
    size_t sp = octet.find ( ' ' );
    okTrue ( sp != std::string::npos, "octet frame has a space" );
    std::string lenStr = octet.substr ( 0, sp );
    okInt ( std::stol ( lenStr ), (long) frame.size (), "prefix == byte length of frame" );
    okStr ( octet.substr ( sp + 1 ), frame, "frame follows the count" );

    // With BOM + multibyte the byte length must exceed the character count.
    std::string jframe = zsys::BuildFrame ( "あ", 6, 16, o, ts );   // 'あ' = 3 UTF-8 bytes
    std::string jocteted = zsys::OctetCountFrame ( jframe );
    size_t jsp = jocteted.find ( ' ' );
    okInt ( std::stol ( jocteted.substr ( 0, jsp ) ), (long) jframe.size (),
            "byte length counts UTF-8 + BOM, not chars" );
}

static void test_options ()
{
    std::cout << "[options JSON]\n";
    Options o; std::string err;

    okTrue ( Options::Parse ( "", o, err ) && o.port == 514 && !o.tcp && o.bom &&
             o.timeoutMs == 500 && o.appName == "FileMaker" && o.procId == "-" &&
             o.msgId == "-" && o.structuredData == "-", "empty => defaults" );

    okTrue ( Options::Parse ( "{}", o, err ) && o.port == 514, "empty object => defaults" );

    okTrue ( Options::Parse ( "{\"port\":1514,\"proto\":\"tcp\",\"timeoutMs\":250}", o, err ) &&
             o.port == 1514 && o.tcp && o.timeoutMs == 250, "port/proto/timeout" );

    okTrue ( Options::Parse ( "{\"proto\":\"UDP\"}", o, err ) && !o.tcp, "proto case-insensitive" );

    okTrue ( Options::Parse ( "{\"bom\":false}", o, err ) && !o.bom, "bom:false" );

    okTrue ( Options::Parse (
        "{\"appName\":\"OrderSystem\",\"hostname\":\"web01\",\"procId\":\"123\",\"msgId\":\"ID47\"}",
        o, err ) && o.appName == "OrderSystem" && o.hostname == "web01" &&
        o.procId == "123" && o.msgId == "ID47", "string header fields" );

    okTrue ( Options::Parse ( "{\"structuredData\":\"[a@1 b=\\\"c\\\"]\"}", o, err ) &&
             o.structuredData == "[a@1 b=\"c\"]", "structuredData with escaped quotes" );

    // unknown keys are ignored, not fatal
    okTrue ( Options::Parse ( "{\"unknown\":42,\"nested\":{\"x\":[1,2,3]},\"port\":99}", o, err ) &&
             o.port == 99, "unknown/nested keys skipped" );

    // \u escape decodes to UTF-8
    okTrue ( Options::Parse ( "{\"appName\":\"\\u0041\\u0042\"}", o, err ) && o.appName == "AB",
             "\\u escape" );

    // failures
    okBool ( Options::Parse ( "{bad json", o, err ),            false, "malformed => error" );
    okBool ( Options::Parse ( "{\"proto\":\"sctp\"}", o, err ), false, "unknown proto => error" );
    okBool ( Options::Parse ( "{\"bom\":\"yes\"}", o, err ),    false, "non-bool bom => error" );
}

static void test_version_string ()
{
    std::cout << "[version]\n";
    okStr ( ZOO_VERSION_STRING, "Zoo-Syslogger 1.0.0", "version string" );
}

int main ()
{
    test_severity_facility ();
    test_ascii_header ();
    test_timestamp ();
    test_build_frame ();
    test_octet_count ();
    test_options ();
    test_version_string ();

    std::cout << "\n";
    if ( g_fail == 0 ) { std::cout << "ALL PASSED\n"; return 0; }
    std::cout << g_fail << " FAILED\n";
    return 1;
}
