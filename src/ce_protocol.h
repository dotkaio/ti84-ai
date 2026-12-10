#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Portable, bounded parser for the calculator's tagged USB protocol.
// The input starts at "V2", after the shared "TIAI " prefix.
namespace CeProtocol {
constexpr size_t MaxCommand = 250;
constexpr size_t MaxDocument = 6144;
constexpr size_t FrameBytes = 160 * 120;
enum class Verb : uint8_t {
    Hello, Preview, Scan, JobStatus, HistoryCount, HistoryList, HistoryOpen,
    WifiScan, WifiScanStatus, WifiNetwork, WifiJoin, WifiStatus
};
struct Request {
    uint16_t id = 0;
    Verb verb = Verb::Hello;
    uint32_t first = 0;
    uint32_t second = 0;
    char password[65] = {};
    uint8_t passwordLength = 0;
};
struct Token {
    const char *data = nullptr;
    size_t length = 0;
    bool is(const char *value) const {
        return length == strlen(value) && memcmp(data, value, length) == 0;
    }
};
class Reader {
    const char *data_;
    size_t length_;
    size_t position_ = 0;
public:
    Reader(const char *data, size_t length) : data_(data), length_(length) {}
    bool next(Token &token) {
        while (position_ < length_ && data_[position_] == ' ') ++position_;
        const size_t start = position_;
        while (position_ < length_ && data_[position_] != ' ') ++position_;
        token = {data_ + start, position_ - start};
        return token.length != 0;
    }
    bool ended() {
        Token token;
        return !next(token);
    }
};
inline bool number(const Token &token, uint32_t &out) {
    if (!token.length) return false;
    uint32_t value = 0;
    for (size_t i = 0; i < token.length; ++i) {
        const unsigned char c = token.data[i];
        if (c < '0' || c > '9') return false;
        const uint32_t digit = c - '0';
        if (value > (UINT32_MAX - digit) / 10) return false;
        value = value * 10 + digit;
    }
    out = value;
    return true;
}
inline int nibble(unsigned char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}
inline bool password(const Token &token, Request &request) {
    if (token.is("-")) return true;
    if (!token.length || token.length > 128 || (token.length & 1)) return false;
    for (size_t i = 0; i < token.length; i += 2) {
        const int high = nibble(token.data[i]), low = nibble(token.data[i + 1]);
        if (high < 0 || low < 0) return false;
        const int c = high * 16 + low;
        if (c < 32 || c > 126) return false;
        request.password[request.passwordLength++] = static_cast<char>(c);
    }
    request.password[request.passwordLength] = '\0';
    return true;
}
inline void erasePassword(Request &request) {
    volatile char *p = request.password;
    for (size_t i = 0; i < sizeof(request.password); ++i) p[i] = 0;
    request.passwordLength = 0;
}
inline bool parse(const char *data, size_t length, Request &request) {
    request = Request{};
    if (!data || !length || length > MaxCommand) return false;
    Reader reader(data, length);
    Token token;
    uint32_t id = 0;
    if (!reader.next(token) || !token.is("V2") ||
        !reader.next(token) || !number(token, id) || !id || id > 65535) return false;
    request.id = static_cast<uint16_t>(id);
    for (size_t i = 0; i < length; ++i) {
        if (static_cast<unsigned char>(data[i]) < 32 ||
            static_cast<unsigned char>(data[i]) > 126) return false;
    }
    if (!reader.next(token)) return false;
    unsigned count = 0;
    bool hasPassword = false;
    if      (token.is("HELLO"))        request.verb = Verb::Hello;
    else if (token.is("PREVIEW"))      request.verb = Verb::Preview;
    else if (token.is("SCAN"))         request.verb = Verb::Scan;
    else if (token.is("JOB_STATUS")) { request.verb = Verb::JobStatus; count = 1; }
    else if (token.is("HCOUNT"))       request.verb = Verb::HistoryCount;
    else if (token.is("HLIST"))      { request.verb = Verb::HistoryList; count = 1; }
    else if (token.is("HOPEN"))      { request.verb = Verb::HistoryOpen; count = 1; }
    else if (token.is("WSCAN"))        request.verb = Verb::WifiScan;
    else if (token.is("WSCAN_STATUS")) request.verb = Verb::WifiScanStatus;
    else if (token.is("WNET"))       { request.verb = Verb::WifiNetwork; count = 2; }
    else if (token.is("WJOIN"))      { request.verb = Verb::WifiJoin; count = 2; hasPassword = true; }
    else if (token.is("WSTATUS"))      request.verb = Verb::WifiStatus;
    else return false;
    if (count >= 1 && (!reader.next(token) || !number(token, request.first))) return false;
    if (count == 2 && (!reader.next(token) || !number(token, request.second))) return false;
    if (hasPassword && (!reader.next(token) || !password(token, request))) {
        erasePassword(request);
        return false;
    }
    if (!reader.ended()) { erasePassword(request); return false; }
    return true;
}
} // namespace CeProtocol
