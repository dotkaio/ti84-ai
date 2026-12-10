#include "../src/ce_protocol.h"
#include <assert.h>
#include <stdio.h>
#include <string>
using namespace CeProtocol;
static unsigned checks = 0;
static Request valid(const std::string &command, Verb verb) {
    Request r;
    assert(parse(command.data(), command.size(), r));
    assert(r.verb == verb);
    ++checks;
    return r;
}
static void invalid(const std::string &command, uint16_t expectedId = 7) {
    Request r;
    assert(!parse(command.data(), command.size(), r));
    assert(r.id == expectedId);
    ++checks;
}
int main() {
    valid("V2 7 HELLO", Verb::Hello);
    valid("V2 7 PREVIEW", Verb::Preview);
    valid("V2 7 SCAN", Verb::Scan);
    assert(valid("V2 7 JOB_STATUS 4294967295", Verb::JobStatus).first == UINT32_MAX);
    valid("V2 7 HCOUNT", Verb::HistoryCount);
    assert(valid("V2 7 HLIST 49", Verb::HistoryList).first == 49);
    assert(valid("V2 7 HOPEN 0", Verb::HistoryOpen).first == 0);
    valid("V2 7 WSCAN", Verb::WifiScan);
    valid("V2 7 WSCAN_STATUS", Verb::WifiScanStatus);
    Request r = valid("V2 7 WNET 12 15", Verb::WifiNetwork);
    assert(r.first == 12 && r.second == 15);
    valid("V2 7 WSTATUS", Verb::WifiStatus);
    r = valid("V2 7 WJOIN 12 0 416220235C227E", Verb::WifiJoin);
    assert(std::string(r.password) == "Ab #\\\"~");
    assert(r.passwordLength == 7);
    erasePassword(r);
    for (char c : r.password) assert(c == 0);
    assert(r.passwordLength == 0);
    r = valid("V2 65535 WJOIN 12 1 -", Verb::WifiJoin);
    assert(r.id == 65535 && !r.passwordLength);
    std::string maximumPassword;
    for (unsigned i = 0; i < 64; ++i) maximumPassword += "61";
    r = valid("V2 7 WJOIN 12 1 " + maximumPassword, Verb::WifiJoin);
    assert(r.passwordLength == 64 && r.password[64] == 0);
    invalid("V2 7 WJOIN 12 1 " + maximumPassword + "61");
    invalid("V2 7 WJOIN 12 1 00");
    invalid("V2 7 WJOIN 12 1 0A");
    invalid("V2 7 WJOIN 12 1 7F");
    invalid("V2 7 WJOIN 12 1 FF");
    invalid("V2 7 WJOIN 12 1 4");
    invalid("V2 7 WJOIN 12 1 4Z");
    invalid("V2 7 WJOIN 12 1 4142 extra");
    invalid("V2 7 WJOIN 12 1");
    invalid("V2 7 WNET 4294967296 1");
    invalid("V2 7 HOPEN -1");
    invalid("V2 7 HOPEN +1");
    invalid("V2 7 HOPEN 1.0");
    invalid("V2 7 HOPEN 1x");
    invalid("V2 7 HELLO 0");
    invalid("V2 7 UNKNOWN");
    invalid("V2 7");
    invalid(std::string("V2 7 HELLO\0SCAN", 15));
    invalid("V2 7 HELLO\n");
    invalid("V2 0 HELLO", 0);
    invalid("V2 65536 HELLO", 0);
    invalid("V2 4294967296 HELLO", 0);
    invalid("V1 7 HELLO", 0);
    invalid(std::string(251, 'x'), 0);
    invalid("", 0);
    // Arbitrary bytes exercise all bounded tokenizer paths under ASan/UBSan.
    uint32_t seed = 0x32475043;
    for (unsigned trial = 0; trial < 30000; ++trial) {
        seed = seed * 1664525u + 1013904223u;
        const size_t size = seed % 270;
        std::string data(size, 0);
        for (char &c : data) {
            seed = seed * 1664525u + 1013904223u;
            c = static_cast<char>(seed >> 24);
        }
        if (size > 5 && (trial & 1)) data.replace(0, 5, "V2 7 ");
        Request fuzz;
        if (parse(data.data(), data.size(), fuzz)) {
            assert(fuzz.id != 0 && fuzz.passwordLength <= 64);
            assert(fuzz.password[fuzz.passwordLength] == 0);
        }
        erasePassword(fuzz);
    }
    printf("PASS: %u protocol boundary cases and 30000 malformed-input trials\n", checks);
}
