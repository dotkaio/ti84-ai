#pragma once
#include <map>
#include <string>
#include <vector>
#include <cstring>
#include <algorithm>
class Preferences {
public:
    std::map<std::string, std::vector<unsigned char>> entries;
    bool failWrites = false, failRemoval = false;
    size_t putBytes(const char *key, const void *data, size_t length) {
        if (failWrites) return 0;
        const auto *bytes = static_cast<const unsigned char *>(data);
        entries[key] = std::vector<unsigned char>(bytes, bytes+length);
        return length;
    }
    size_t getBytesLength(const char *key) { return entries.count(key) ? entries[key].size() : 0; }
    size_t getBytes(const char *key, void *data, size_t length) {
        if (!entries.count(key)) return 0;
        length = std::min(length, entries[key].size());
        memcpy(data, entries[key].data(), length);
        return length;
    }
    bool isKey(const char *key) { return entries.count(key) != 0; }
    bool remove(const char *key) {
        if (failRemoval) return false;
        return entries.erase(key) != 0;
    }
};
