#pragma once
#include "Arduino.h"
#include <vector>
#include <cstring>
enum wifi_auth_mode_t { WIFI_AUTH_OPEN, WIFI_AUTH_WEP, WIFI_AUTH_WPA_PSK,
    WIFI_AUTH_WPA2_PSK, WIFI_AUTH_WPA_WPA2_PSK, WIFI_AUTH_ENTERPRISE,
    WIFI_AUTH_WPA3_PSK, WIFI_AUTH_WPA2_WPA3_PSK };
struct wifi_ap_record_t {
    uint8_t bssid[6]{};
    uint8_t ssid[33]{};
    uint8_t primary = 1;
    int8_t rssi = -60;
    wifi_auth_mode_t authmode = WIFI_AUTH_WPA2_PSK;
};
enum { WIFI_SCAN_RUNNING=-1, WIFI_SCAN_FAILED=-2, WIFI_STA=1 };
enum wl_status_t { WL_IDLE_STATUS, WL_NO_SSID_AVAIL, WL_SCAN_COMPLETED,
    WL_CONNECTED, WL_CONNECT_FAILED, WL_CONNECTION_LOST, WL_DISCONNECTED };
struct FakeWiFi {
    std::vector<wifi_ap_record_t> records;
    int scanResult = WIFI_SCAN_RUNNING;
    int completed = WIFI_SCAN_RUNNING;
    wl_status_t statusValue = WL_DISCONNECTED;
    String ssid, beginSsid, beginPassword;
    uint8_t bssid[6]{}, beginBssid[6]{};
    uint32_t ip = 0;
    int begins = 0, disconnects = 0, deletes = 0;
    bool persistentValue = true, reconnectValue = true, modeResult = true;
    wifi_auth_mode_t minimumSecurity = WIFI_AUTH_OPEN;
    int32_t beginChannel = 0;
    void setScanTimeout(uint32_t) {}
    int scanNetworks(bool, bool, bool, int) { return scanResult; }
    int scanComplete() { return completed; }
    void scanDelete() { ++deletes; }
    void *getScanInfoByIndex(int i) {
        return i >= 0 && size_t(i) < records.size() ? &records[i] : nullptr;
    }
    void persistent(bool value) { persistentValue = value; }
    void setAutoReconnect(bool value) { reconnectValue = value; }
    void disconnectAsync(bool, bool) { ++disconnects; statusValue = WL_DISCONNECTED; ip = 0; }
    bool mode(int) { return modeResult; }
    void setSleep(bool) {}
    void setMinSecurity(wifi_auth_mode_t value) { minimumSecurity = value; }
    wl_status_t status() { return statusValue; }
    uint32_t localIP() { return ip; }
    String SSID() { return ssid; }
    uint8_t *BSSID() { return bssid; }
    void begin(const char *name, const char *pass, int32_t channel, const uint8_t *address) {
        ++begins;
        beginSsid = name; beginPassword = pass; beginChannel = channel;
        memcpy(beginBssid, address, 6);
        statusValue = WL_IDLE_STATUS;
    }
};
extern FakeWiFi WiFi;
