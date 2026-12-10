#pragma once

#include <Arduino.h>
#include <Preferences.h>
#include <cstring>

namespace CeWifiProfile {

// One NVS blob commits the authenticated SSID/password pair together.
constexpr char kKey[] = "ce_station";
struct Record {
    char magic[4];
    uint8_t ssidLength;
    uint8_t passwordLength;
    char ssid[32];
    char password[64];
};
static_assert(sizeof(Record) == 102, "Unexpected WiFi profile layout");

bool validPassword(const char *password, size_t length) {
    if (length == 0) return true;
    if (length < 8 || length > 64) return false;
    for (size_t i = 0; i < length; ++i) {
        const unsigned char c = password[i];
        if (c < 32 || c > 126) return false;
        if (length == 64 && !((c >= '0' && c <= '9') ||
            (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
    }
    return true;
}

// Preferences must already be open in the caller's settings namespace.
bool load(Preferences &prefs, String &ssid, String &password) {
    if (prefs.getBytesLength(kKey) != sizeof(Record)) return false;
    Record record{};
    const bool valid = prefs.getBytes(kKey, &record, sizeof(record)) == sizeof(record) &&
        memcmp(record.magic, "CGW1", 4) == 0 && record.ssidLength > 0 &&
        record.ssidLength <= sizeof(record.ssid) && record.passwordLength <= sizeof(record.password) &&
        !memchr(record.ssid, 0, record.ssidLength) &&
        validPassword(record.password, record.passwordLength);
    if (valid) {
        ssid = String(record.ssid, record.ssidLength);
        password = String(record.password, record.passwordLength);
    }
    memset(record.password, 0, sizeof(record.password));
    return valid;
}

bool save(Preferences &prefs, const String &ssid, const String &password) {
    if (ssid.length() == 0 || ssid.length() > 32 || memchr(ssid.c_str(), 0, ssid.length()) ||
        !validPassword(password.c_str(), password.length())) return false;
    Record record{};
    memcpy(record.magic, "CGW1", 4);
    record.ssidLength = ssid.length();
    record.passwordLength = password.length();
    memcpy(record.ssid, ssid.c_str(), ssid.length());
    memcpy(record.password, password.c_str(), password.length());
    const bool saved = prefs.putBytes(kKey, &record, sizeof(record)) == sizeof(record);
    memset(record.password, 0, sizeof(record.password));
    return saved;
}

// Explicit web settings replace the calculator-selected override. Only this
// profile key is removed; Gateway/debug/camera entries remain in the namespace.
bool supersede(Preferences &prefs) {
    return !prefs.isKey(kKey) || prefs.remove(kKey);
}

}  // namespace CeWifiProfile
