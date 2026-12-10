#include "WiFi.h"
#include "../../src/ce_wifi.h"
#include <cassert>
#include <iostream>
#include <limits>
uint32_t fakeMillis = 0;
FakeWiFi WiFi;
int scanStops = 0, enterpriseDisables = 0;
static bool legacyPending = false, persistOkay = true;
static int prepares = 0, saves = 0, connectedHooks = 0;
static String savedSsid = "old network", savedPassword = "old secret";
namespace WifiManager {
bool isConnectPending() { return legacyPending; }
void prepareSelectedNetwork() { ++prepares; legacyPending = false; }
bool saveConnectedPersonalCredentials(const String &ssid, const String &password) {
    ++saves;
    if (!persistOkay) return false;
    savedSsid = ssid; savedPassword = password;
    return true;
}
void onStationConnected() { ++connectedHooks; }
}
static wifi_ap_record_t ap(const char *name, int rssi, uint8_t identity,
                           wifi_auth_mode_t auth = WIFI_AUTH_WPA2_PSK) {
    wifi_ap_record_t record{};
    memcpy(record.ssid, name, std::min(size_t(32), strlen(name)));
    record.rssi = rssi; record.bssid[5] = identity;
    record.primary = identity % 11 + 1; record.authmode = auth;
    return record;
}
static void reset() {
    WiFi = FakeWiFi{};
    fakeMillis = 0; legacyPending = false; persistOkay = true;
    prepares = saves = connectedHooks = 0;
    savedSsid = "old network"; savedPassword = "old secret";
    CeWifi::scanState = -1; CeWifi::scanGeneration = 0;
    CeWifi::networkCount = 0; CeWifi::joinState = 0;
    CeWifi::waitingForDisconnect = false;
    CeWifi::clearCandidatePassword();
}
static uint32_t scan(std::vector<wifi_ap_record_t> records) {
    WiFi.records = records;
    String error;
    assert(CeWifi::beginScan(error));
    assert(CeWifi::pollScan(error) == -2);
    WiFi.completed = records.size();
    int count = CeWifi::pollScan(error);
    assert(count >= 0);
    return CeWifi::generation();
}
static void connectCandidate(uint32_t ip = 0x01020304) {
    WiFi.statusValue = WL_CONNECTED; WiFi.ip = ip;
    WiFi.ssid = WiFi.beginSsid; memcpy(WiFi.bssid, WiFi.beginBssid, 6);
}
int main() {
    String error;
    reset();
    assert(CeWifi::pollJoin(error) == -1);
    legacyPending = true;
    assert(CeWifi::pollJoin(error) == -2);
    legacyPending = false;
    WiFi.statusValue = WL_CONNECTED;
    assert(CeWifi::pollJoin(error) == -1); // Association alone is not connected.
    WiFi.ip = 0x01020304; WiFi.ssid = "saved profile";
    assert(CeWifi::pollJoin(error) == 1 && CeWifi::connectedSsid() == "saved profile");
    WiFi.statusValue = WL_DISCONNECTED;
    assert(CeWifi::pollJoin(error) == -1);
    reset();
    std::vector<wifi_ap_record_t> items;
    for (int i = 0; i < 25; ++i) items.push_back(ap(("net" + std::to_string(i)).c_str(), -95+i, i+1));
    items.push_back(ap("net2", -20, 80));
    items.push_back(ap("", -10, 81));
    auto gen = scan(items);
    assert(CeWifi::pollScan(error) == 16);
    CeWifi::NetworkInfo n;
    assert(CeWifi::network(gen, 0, n) && n.ssid == "net2" && n.rssi == -20);
    assert(CeWifi::network(gen, 15, n) && n.ssid == "net10");
    assert(!CeWifi::network(gen, 16, n));
    assert(!CeWifi::network(gen+1, 0, n));
    assert(!CeWifi::beginJoin(gen+1, 0, "abcDEF !", error));
    assert(!CeWifi::beginJoin(gen, 255, "abcDEF !", error));
    assert(WiFi.begins == 0 && saves == 0);

    reset();
    gen = scan({ap("same", -80, 1, WIFI_AUTH_OPEN), ap("same", -20, 2)});
    assert(CeWifi::network(gen, 0, n) && n.auth == 1);
    assert(CeWifi::beginJoin(gen, 0, "aB9! @#$", error));
    assert(CeWifi::busy() && !CeWifi::beginScan(error));
    assert(CeWifi::pollJoin(error) == -2);
    assert(WiFi.beginBssid[5] == 2 && WiFi.minimumSecurity == WIFI_AUTH_WPA2_PSK);
    assert(WiFi.beginPassword == "aB9! @#$" && !WiFi.persistentValue);
    assert(saves == 0 && savedSsid == "old network");
    connectCandidate(0);
    assert(CeWifi::pollJoin(error) == -2 && saves == 0);
    connectCandidate();
    assert(CeWifi::pollJoin(error) == 1 && saves == 1 && savedSsid == "same");
    assert(savedPassword == "aB9! @#$" && CeWifi::candidatePassword.empty());
    assert(CeWifi::pollJoin(error) == 1 && saves == 1 && connectedHooks == 1);
    WiFi.statusValue = WL_DISCONNECTED;
    assert(CeWifi::pollJoin(error) == -1 && saves == 1);
    assert(error == "WiFi disconnected. Select a network again");
    assert(CeWifi::pollJoin(error) == -1);

    assert(CeWifi::validPassword(WIFI_AUTH_OPEN, "", error));
    assert(!CeWifi::validPassword(WIFI_AUTH_OPEN, "password", error));
    assert(!CeWifi::validPassword(WIFI_AUTH_WEP, "password", error));
    assert(!CeWifi::validPassword(WIFI_AUTH_ENTERPRISE, "password", error));
    assert(!CeWifi::validPassword(WIFI_AUTH_WPA2_PSK, "short", error));
    assert(!CeWifi::validPassword(WIFI_AUTH_WPA2_PSK, "abc\ndefg", error));
    assert(CeWifi::validPassword(WIFI_AUTH_WPA2_PSK, String(63, 'Z'), error));
    assert(CeWifi::validPassword(WIFI_AUTH_WPA2_PSK, String(64, 'a'), error));
    assert(!CeWifi::validPassword(WIFI_AUTH_WPA2_PSK, String(64, 'z'), error));
    assert(!CeWifi::validPassword(WIFI_AUTH_WPA3_PSK, String(64, 'a'), error));

    reset();
    gen = scan({ap("exact UTF8 café 12345678901234567", -30, 4)});
    assert(CeWifi::beginJoin(gen, 0, "password", error));
    assert(CeWifi::pollJoin(error) == -2);
    connectCandidate();
    WiFi.bssid[5] = 99;
    assert(CeWifi::pollJoin(error) == -1 && saves == 0);
    assert(savedSsid == "old network" && CeWifi::candidatePassword.empty());

    reset();
    gen = scan({ap("failed", -30, 3)});
    assert(CeWifi::beginJoin(gen, 0, "password", error));
    assert(CeWifi::pollJoin(error) == -2);
    WiFi.statusValue = WL_CONNECT_FAILED;
    fakeMillis = 1000;
    assert(CeWifi::pollJoin(error) == -1 && saves == 0);
    assert(CeWifi::pollJoin(error) == -1 && !CeWifi::busy());
    assert(savedPassword == "old secret");
    assert(CeWifi::beginJoin(gen, 0, "newpassword", error));
    assert(CeWifi::pollJoin(error) == -2);
    fakeMillis += CeWifi::kJoinTimeoutMs;
    assert(CeWifi::pollJoin(error) == -1 && saves == 0);

    reset();
    gen = scan({ap("save fails", -30, 3)});
    persistOkay = false;
    assert(CeWifi::beginJoin(gen, 0, "password", error));
    assert(CeWifi::pollJoin(error) == -2);
    connectCandidate();
    assert(CeWifi::pollJoin(error) == -1 && WiFi.statusValue == WL_CONNECTED);
    assert(error == "Connected, but credentials could not be saved");
    assert(savedSsid == "old network" && CeWifi::candidatePassword.empty());

    reset();
    fakeMillis = std::numeric_limits<uint32_t>::max() - 1000;
    assert(CeWifi::beginScan(error));
    fakeMillis += CeWifi::kScanTimeoutMs;
    assert(CeWifi::pollScan(error) == -1 && scanStops > 0);
    reset();
    gen = scan({ap("timeout", -30, 3)});
    fakeMillis = std::numeric_limits<uint32_t>::max() - 1000;
    assert(CeWifi::beginJoin(gen, 0, "password", error));
    assert(CeWifi::pollJoin(error) == -2);
    fakeMillis += CeWifi::kJoinTimeoutMs;
    assert(CeWifi::pollJoin(error) == -1 && saves == 0);

    reset();
    legacyPending = true;
    assert(!CeWifi::beginScan(error));
    reset();
    WiFi.scanResult = WIFI_SCAN_FAILED;
    assert(!CeWifi::beginScan(error) && !CeWifi::busy());
    std::cout << "CE WiFi tests passed: scan bounds/dedup, target binding, credential validation, "
                 "DHCP/save sequencing, failure preservation, sticky status, timeouts/wrap.\n";
}
