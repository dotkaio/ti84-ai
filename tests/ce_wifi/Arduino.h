#pragma once
#include <cstdint>
#include <cstddef>
#include <string>
using std::size_t;
class String : public std::string {
public:
    using std::string::string;
    using std::string::operator=;
    String(const std::string &s) : std::string(s) {}
    void setCharAt(size_t i, char c) { if (i < size()) (*this)[i] = c; }
};
extern uint32_t fakeMillis;
inline unsigned long millis() { return fakeMillis; }
