#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
using std::size_t;
class String {
    std::string value_;
public:
    String(const char *s="") : value_(s ? s : "") {}
    String(const char *s, size_t n) : value_(s,n) {}
    const char *c_str() const { return value_.c_str(); }
    size_t length() const { return value_.size(); }
    bool isEmpty() const { return value_.empty(); }
    bool endsWith(const char *s) const {
        size_t n=strlen(s);return value_.size()>=n && value_.compare(value_.size()-n,n,s)==0;
    }
    String &operator=(const char *s) { value_ = s ? s : ""; return *this; }
};
