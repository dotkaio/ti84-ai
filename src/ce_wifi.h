#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <cstring>

// Kept independent of the camera/web portal implementation for host tests.
namespace WifiManager {
bool isConnectPending();
void prepareSelectedNetwork();
bool saveConnectedPersonalCredentials(const String &ssid, const String &password);
void onStationConnected();
}

namespace CeWifi {

constexpr uint8_t kMaxNetworks = 16;
constexpr uint32_t kScanTimeoutMs = 12000;
constexpr uint32_t kJoinTimeoutMs = 25000;
constexpr uint32_t kDisconnectTimeoutMs = 2000;

struct NetworkInfo {
    String ssid;
    int32_t rssi = 0;
    uint8_t auth = 2;  // 0=open, 1=personal, 2=advanced/unsupported
};
struct AccessPoint {
    NetworkInfo info;
    wifi_auth_mode_t security = WIFI_AUTH_OPEN;
    int32_t channel = 0;
    uint8_t bssid[6] = {};
};

static AccessPoint networks[kMaxNetworks];
static uint8_t networkCount = 0;
static uint32_t scanGeneration = 0;
static uint32_t scanStarted = 0;
static int scanState = -1;  // -2=pending, -1=failed, >=0=count
static String scanError = "Scan for networks first";
static int joinState = 0;  // 0=idle, -2=pending, -1=failed, 1=connected
static uint32_t joinStarted = 0;
static bool waitingForDisconnect = false;
static AccessPoint candidate;
static String candidatePassword;
static String joinError = "Select a network first";

bool scanning() { return scanState == -2; }
bool joining() { return joinState == -2; }
bool busy() { return scanning() || joining(); }
uint32_t generation() { return scanGeneration; }

uint8_t classifySecurity(wifi_auth_mode_t security) {
    switch (security) {
        case WIFI_AUTH_OPEN: return 0;
        case WIFI_AUTH_WPA_PSK:
        case WIFI_AUTH_WPA2_PSK:
        case WIFI_AUTH_WPA_WPA2_PSK:
        case WIFI_AUTH_WPA3_PSK:
        case WIFI_AUTH_WPA2_WPA3_PSK: return 1;
        default: return 2;
    }
}

bool validPassword(wifi_auth_mode_t security, const String &password, String &error) {
    const uint8_t auth = classifySecurity(security);
    if (auth == 2) {
        error = "This network needs advanced setup";
        return false;
    }
    if (auth == 0) {
        if (password.length() == 0) return true;
        error = "Open networks do not use a password";
        return false;
    }
    const size_t length = password.length();
    if (length == 64) {
        if (security == WIFI_AUTH_WPA3_PSK || security == WIFI_AUTH_WPA2_WPA3_PSK) {
            error = "WPA3 needs an 8-63 character password";
            return false;
        }
        for (size_t i = 0; i < length; ++i) {
            const char c = password[i];
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
                  (c >= 'A' && c <= 'F'))) {
                error = "A 64-character key must be hexadecimal";
                return false;
            }
        }
        return true;
    }
    if (length < 8 || length > 63) {
        error = "Password must have 8-63 characters";
        return false;
    }
    for (size_t i = 0; i < length; ++i) {
        const unsigned char c = password[i];
        if (c < 32 || c > 126) {
            error = "Use printable password characters";
            return false;
        }
    }
    return true;
}

void clearCandidatePassword() {
    // Erase the live buffer before releasing it; never include it in a reply/log.
    for (size_t i = 0; i < candidatePassword.length(); ++i) candidatePassword.setCharAt(i, '\0');
    candidatePassword = "";
}

void failScan(const char *message) {
    esp_wifi_scan_stop();
    WiFi.scanDelete();
    scanState = -1;
    scanError = message;
}

void collectNetworks(int count) {
    // Keep the strongest AP for each exact SSID. Retain its BSSID/security so a
    // second AP with the same name cannot silently change the selected target.
    networkCount = 0;
    for (int i = 0; i < count; ++i) {
        const wifi_ap_record_t *record =
            static_cast<const wifi_ap_record_t *>(WiFi.getScanInfoByIndex(i));
        if (!record) continue;
        size_t length = 0;
        while (length < 32 && record->ssid[length]) ++length;
        if (length == 0) continue;  // Hidden SSIDs require advanced setup.
        AccessPoint ap;
        ap.info.ssid = String(reinterpret_cast<const char *>(record->ssid), length);
        ap.info.rssi = record->rssi;
        ap.security = record->authmode;
        ap.info.auth = classifySecurity(ap.security);
        ap.channel = record->primary;
        memcpy(ap.bssid, record->bssid, sizeof(ap.bssid));
        int existing = -1;
        for (uint8_t j = 0; j < networkCount; ++j) {
            if (networks[j].info.ssid == ap.info.ssid) { existing = j; break; }
        }
        if (existing >= 0) {
            if (networks[existing].info.rssi >= ap.info.rssi) continue;
            for (uint8_t j = existing; j + 1 < networkCount; ++j) networks[j] = networks[j + 1];
            --networkCount;
        }
        uint8_t position = 0;
        while (position < networkCount && networks[position].info.rssi >= ap.info.rssi) ++position;
        if (position >= kMaxNetworks) continue;
        if (networkCount < kMaxNetworks) ++networkCount;
        for (uint8_t j = networkCount - 1; j > position; --j) networks[j] = networks[j - 1];
        networks[position] = ap;
    }
    WiFi.scanDelete();
    scanState = networkCount;
    scanError = "";
}

bool beginScan(String &error) {
    error = "";
    if (busy() || WifiManager::isConnectPending()) {
        error = "Wait for the current WiFi operation";
        return false;
    }
    for (auto &ap : networks) ap = AccessPoint{};
    networkCount = 0;
    if (++scanGeneration == 0) ++scanGeneration;
    scanState = -2;
    scanError = "";
    scanStarted = millis();
    // Enabling STA preserves an existing configuration AP and WiFi connection.
    WiFi.setScanTimeout(kScanTimeoutMs);
    const int found = WiFi.scanNetworks(true, false, false, 200);
    if (found >= 0) collectNetworks(found);
    else if (found != WIFI_SCAN_RUNNING) {
        failScan("WiFi scan failed. Try again");
        error = scanError;
        return false;
    }
    return true;
}

int pollScan(String &error) {
    if (scanning()) {
        const int found = WiFi.scanComplete();
        if (found >= 0) collectNetworks(found);
        else if (found != WIFI_SCAN_RUNNING) failScan("WiFi scan failed. Try again");
        else if (static_cast<uint32_t>(millis() - scanStarted) >= kScanTimeoutMs)
            failScan("WiFi scan timed out. Try again");
    }
    error = scanError;
    return scanState;
}

bool network(uint32_t requestedGeneration, uint8_t index, NetworkInfo &out) {
    if (scanning() || scanState < 0 || requestedGeneration != scanGeneration || index >= networkCount)
        return false;
    out = networks[index].info;
    return true;
}

void failJoin(const char *message) {
    WiFi.setAutoReconnect(false);
    WiFi.disconnectAsync(false, false);
    waitingForDisconnect = false;
    joinState = -1;
    joinError = message;
    clearCandidatePassword();
}

bool beginJoin(uint32_t requestedGeneration, uint8_t index, const String &password, String &error) {
    error = "";
    if (busy() || WifiManager::isConnectPending()) {
        error = "Wait for the current WiFi operation";
        return false;
    }
    NetworkInfo selected;
    if (!network(requestedGeneration, index, selected)) {
        error = "Network list changed. Scan again";
        return false;
    }
    if (!validPassword(networks[index].security, password, error)) return false;
    candidate = networks[index];
    candidatePassword = password;
    joinError = "";
    joinState = -2;
    joinStarted = millis();
    waitingForDisconnect = true;
    WifiManager::prepareSelectedNetwork();
    // SDK credentials stay in RAM. Our NVS profile is committed only after DHCP.
    WiFi.persistent(false);
    WiFi.setAutoReconnect(false);
    WiFi.disconnectAsync(false, false);
    esp_wifi_sta_enterprise_disable();
    if (!WiFi.mode(WIFI_STA)) {
        failJoin("Could not enable WiFi. Try again");
        error = joinError;
        return false;
    }
    WiFi.setSleep(false);
    WiFi.setMinSecurity(candidate.security);
    return true;
}

int pollJoin(String &error) {
    // Before a calculator-selected join, expose the saved-profile boot connect.
    if (joinState == 0) {
        error = "";
        if (WifiManager::isConnectPending()) return -2;
        if (WiFi.status() == WL_CONNECTED && static_cast<uint32_t>(WiFi.localIP()) != 0) return 1;
        error = "Not connected. Select a network";
        return -1;
    }
    if (joining()) {
        const uint32_t elapsed = static_cast<uint32_t>(millis() - joinStarted);
        if (waitingForDisconnect) {
            if (WiFi.status() == WL_CONNECTED) {
                if (elapsed >= kDisconnectTimeoutMs) failJoin("WiFi did not disconnect. Try again");
            } else {
                waitingForDisconnect = false;
                WiFi.begin(candidate.info.ssid.c_str(), candidatePassword.c_str(),
                           candidate.channel, candidate.bssid);
            }
        } else if (WiFi.status() == WL_CONNECTED && static_cast<uint32_t>(WiFi.localIP()) != 0) {
            const uint8_t *bssid = WiFi.BSSID();
            if (WiFi.SSID() != candidate.info.ssid || !bssid || memcmp(bssid, candidate.bssid, 6) != 0) {
                failJoin("Connected to a different network. Scan again");
            } else {
                const bool saved = WifiManager::saveConnectedPersonalCredentials(candidate.info.ssid, candidatePassword);
                clearCandidatePassword();
                WiFi.setAutoReconnect(true);
                WifiManager::onStationConnected();
                joinState = saved ? 1 : -1;
                joinError = saved ? "" : "Connected, but credentials could not be saved";
            }
        } else if (WiFi.status() == WL_CONNECT_FAILED) {
            failJoin("Authentication failed. Check password");
        } else if (WiFi.status() == WL_NO_SSID_AVAIL) {
            failJoin("Network unavailable. Scan again");
        } else if (elapsed >= kJoinTimeoutMs) {
            failJoin("Connection timed out. Check password and signal");
        }
    }
    if (joinState == 1 && (WiFi.status() != WL_CONNECTED ||
        static_cast<uint32_t>(WiFi.localIP()) == 0 || WiFi.SSID() != candidate.info.ssid)) {
        joinState = -1;
        joinError = "WiFi disconnected. Select a network again";
    }
    error = joinError;
    return joinState == 0 ? -1 : joinState;
}

String connectedSsid() {
    return WiFi.status() == WL_CONNECTED ? WiFi.SSID() : String("");
}

void tick() {
    String ignored;
    if (scanning()) pollScan(ignored);
    if (joining()) pollJoin(ignored);
}

}  // namespace CeWifi
