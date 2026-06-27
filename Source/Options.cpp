//
//  Options.cpp — a minimal, dependency-free JSON parser for the options object.
//
//  We only need to read a flat JSON object whose values are strings, numbers and
//  booleans (the shape FileMaker's JSONSetElement emits). The parser is a small
//  recursive-descent reader that also skips nested arrays/objects so an unknown
//  value type never derails parsing. UTF-8 passes through untouched (the message
//  body carries the Japanese text; option values like structuredData may be
//  UTF-8 too).
//
#include "Options.h"

#include <cctype>
#include <cstdlib>
#include <string>

namespace zsys {
namespace {

// ---------------------------------------------------------------------------
//  A tiny JSON reader. Throws std::string (an error message) on malformed input.
// ---------------------------------------------------------------------------
class JsonReader {
public:
    explicit JsonReader(const std::string& s) : s_(s), i_(0) {}

    void SkipWs() {
        while (i_ < s_.size()) {
            char c = s_[i_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') { ++i_; continue; }
            break;
        }
    }

    bool AtEnd() { SkipWs(); return i_ >= s_.size(); }
    char Peek() { SkipWs(); return i_ < s_.size() ? s_[i_] : '\0'; }

    void Expect(char c) {
        SkipWs();
        if (i_ >= s_.size() || s_[i_] != c)
            throw std::string("expected '") + c + "'";
        ++i_;
    }

    // Reads a JSON string literal (the opening quote must be next).
    std::string ParseString() {
        SkipWs();
        if (i_ >= s_.size() || s_[i_] != '"') throw std::string("expected string");
        ++i_;
        std::string out;
        while (i_ < s_.size()) {
            char c = s_[i_++];
            if (c == '"') return out;
            if (c == '\\') {
                if (i_ >= s_.size()) break;
                char e = s_[i_++];
                switch (e) {
                    case '"':  out += '"';  break;
                    case '\\': out += '\\'; break;
                    case '/':  out += '/';  break;
                    case 'b':  out += '\b'; break;
                    case 'f':  out += '\f'; break;
                    case 'n':  out += '\n'; break;
                    case 'r':  out += '\r'; break;
                    case 't':  out += '\t'; break;
                    case 'u':  AppendUnicodeEscape(out); break;
                    default:   out += e;    break;  // tolerate unknown escape
                }
            } else {
                out += c;
            }
        }
        throw std::string("unterminated string");
    }

    // Reads a JSON number and returns its text (caller converts as needed).
    std::string ParseNumberText() {
        SkipWs();
        size_t start = i_;
        if (i_ < s_.size() && (s_[i_] == '-' || s_[i_] == '+')) ++i_;
        bool any = false;
        while (i_ < s_.size()) {
            char c = s_[i_];
            if (std::isdigit((unsigned char)c) || c == '.' || c == 'e' || c == 'E' ||
                c == '+' || c == '-') { ++i_; any = true; }
            else break;
        }
        if (!any) throw std::string("invalid number");
        return s_.substr(start, i_ - start);
    }

    bool ParseBoolOrNull(bool& isBool, bool& boolVal) {
        SkipWs();
        if (Match("true"))  { isBool = true;  boolVal = true;  return true; }
        if (Match("false")) { isBool = true;  boolVal = false; return true; }
        if (Match("null"))  { isBool = false;                  return true; }
        return false;
    }

    // Consumes and discards any JSON value (used to skip unknown keys safely).
    void SkipValue() {
        char c = Peek();
        if (c == '"') { ParseString(); return; }
        if (c == '{') { SkipContainer('{', '}'); return; }
        if (c == '[') { SkipContainer('[', ']'); return; }
        bool isBool, b;
        if (ParseBoolOrNull(isBool, b)) return;
        ParseNumberText();
    }

private:
    void AppendUnicodeEscape(std::string& out) {
        if (i_ + 4 > s_.size()) throw std::string("bad \\u escape");
        unsigned cp = 0;
        for (int k = 0; k < 4; ++k) {
            char h = s_[i_++];
            cp <<= 4;
            if (h >= '0' && h <= '9') cp |= (unsigned)(h - '0');
            else if (h >= 'a' && h <= 'f') cp |= (unsigned)(h - 'a' + 10);
            else if (h >= 'A' && h <= 'F') cp |= (unsigned)(h - 'A' + 10);
            else throw std::string("bad \\u hex");
        }
        // Surrogate pair?
        if (cp >= 0xD800 && cp <= 0xDBFF && i_ + 6 <= s_.size() &&
            s_[i_] == '\\' && s_[i_ + 1] == 'u') {
            i_ += 2;
            unsigned lo = 0;
            for (int k = 0; k < 4; ++k) {
                char h = s_[i_++];
                lo <<= 4;
                if (h >= '0' && h <= '9') lo |= (unsigned)(h - '0');
                else if (h >= 'a' && h <= 'f') lo |= (unsigned)(h - 'a' + 10);
                else if (h >= 'A' && h <= 'F') lo |= (unsigned)(h - 'A' + 10);
                else throw std::string("bad \\u hex");
            }
            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
        }
        AppendUtf8(out, cp);
    }

    static void AppendUtf8(std::string& out, unsigned cp) {
        if (cp <= 0x7F) {
            out += (char)cp;
        } else if (cp <= 0x7FF) {
            out += (char)(0xC0 | (cp >> 6));
            out += (char)(0x80 | (cp & 0x3F));
        } else if (cp <= 0xFFFF) {
            out += (char)(0xE0 | (cp >> 12));
            out += (char)(0x80 | ((cp >> 6) & 0x3F));
            out += (char)(0x80 | (cp & 0x3F));
        } else {
            out += (char)(0xF0 | (cp >> 18));
            out += (char)(0x80 | ((cp >> 12) & 0x3F));
            out += (char)(0x80 | ((cp >> 6) & 0x3F));
            out += (char)(0x80 | (cp & 0x3F));
        }
    }

    bool Match(const char* lit) {
        SkipWs();
        size_t n = 0;
        while (lit[n]) ++n;
        if (i_ + n > s_.size()) return false;
        for (size_t k = 0; k < n; ++k)
            if (s_[i_ + k] != lit[k]) return false;
        i_ += n;
        return true;
    }

    void SkipContainer(char open, char close) {
        Expect(open);
        if (Peek() == close) { ++i_; return; }
        for (;;) {
            if (open == '{') { ParseString(); Expect(':'); }
            SkipValue();
            char c = Peek();
            if (c == ',') { ++i_; continue; }
            if (c == close) { ++i_; return; }
            throw std::string("expected ',' or closing bracket");
        }
    }

    const std::string& s_;
    size_t i_;
};

// Lowercase ASCII copy (proto comparison is case-insensitive).
std::string Lower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

} // namespace

bool Options::Parse(const std::string& json, Options& out, std::string& err) {
    out = Options();  // reset to defaults
    err.clear();

    // Empty / whitespace-only => all defaults.
    {
        bool blank = true;
        for (char c : json) {
            if (c != ' ' && c != '\t' && c != '\n' && c != '\r') { blank = false; break; }
        }
        if (blank) return true;
    }

    try {
        JsonReader r(json);
        r.Expect('{');
        if (r.Peek() == '}') { return true; }  // empty object
        for (;;) {
            std::string key = r.ParseString();
            r.Expect(':');
            char vc = r.Peek();

            if (key == "port" || key == "timeoutMs") {
                std::string num = r.ParseNumberText();
                long v = std::strtol(num.c_str(), nullptr, 10);
                if (key == "port") out.port = (int)v;
                else               out.timeoutMs = (int)v;
            } else if (key == "bom") {
                bool isBool, b;
                if (!r.ParseBoolOrNull(isBool, b) || !isBool) {
                    err = "\"bom\" must be true or false";
                    return false;
                }
                out.bom = b;
            } else if (key == "proto") {
                std::string p = Lower(r.ParseString());
                if (p == "tcp")      out.tcp = true;
                else if (p == "udp") out.tcp = false;
                else { err = "\"proto\" must be \"udp\" or \"tcp\""; return false; }
            } else if (key == "appName") {
                out.appName = r.ParseString();
            } else if (key == "hostname") {
                out.hostname = r.ParseString();
            } else if (key == "procId") {
                out.procId = r.ParseString();
            } else if (key == "msgId") {
                out.msgId = r.ParseString();
            } else if (key == "structuredData") {
                out.structuredData = r.ParseString();
            } else {
                // Unknown key: skip its value without failing.
                (void)vc;
                r.SkipValue();
            }

            char c = r.Peek();
            if (c == ',') { r.Expect(','); continue; }
            if (c == '}') { r.Expect('}'); break; }
            err = "expected ',' or '}'";
            return false;
        }
    } catch (const std::string& e) {
        err = "invalid options JSON: " + e;
        return false;
    } catch (...) {
        err = "invalid options JSON";
        return false;
    }
    return true;
}

} // namespace zsys
