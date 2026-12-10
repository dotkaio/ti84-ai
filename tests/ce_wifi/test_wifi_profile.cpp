#include "../../src/ce_wifi_profile.h"
#include <cassert>
#include <iostream>
int main() {
    Preferences prefs;
    prefs.entries["gateway_key"] = {1,2,3};
    prefs.entries["cam_prof"] = {2};
    const auto unrelated = prefs.entries;
    String ssid="legacy", pass="oldpassword";
    assert(!CeWifiProfile::load(prefs, ssid, pass));
    assert(ssid == "legacy" && pass == "oldpassword");
    const String fullSsid="01234567890123456789012345678901";
    assert(CeWifiProfile::save(prefs, fullSsid, "Mixed !9 pass"));
    assert(prefs.entries.size() == 3 && prefs.entries["gateway_key"] == unrelated.at("gateway_key"));
    assert(CeWifiProfile::load(prefs, ssid, pass) && ssid == fullSsid && pass == "Mixed !9 pass");
    const auto valid = prefs.entries[CeWifiProfile::kKey];
    prefs.failWrites = true;
    assert(!CeWifiProfile::save(prefs, "replacement", "newpassword"));
    assert(prefs.entries[CeWifiProfile::kKey] == valid);
    prefs.failWrites = false;
    prefs.entries[CeWifiProfile::kKey].pop_back();
    ssid = "legacy"; pass = "oldpassword";
    assert(!CeWifiProfile::load(prefs, ssid, pass) && ssid == "legacy" && pass == "oldpassword");
    prefs.entries[CeWifiProfile::kKey] = valid;
    for (auto field : {0, 4, 5}) {
        prefs.entries[CeWifiProfile::kKey] = valid;
        prefs.entries[CeWifiProfile::kKey][field] = 255;
        assert(!CeWifiProfile::load(prefs, ssid, pass));
        assert(ssid == "legacy" && pass == "oldpassword");
    }
    prefs.entries[CeWifiProfile::kKey] = valid;
    prefs.entries[CeWifiProfile::kKey][4] = 0;
    assert(!CeWifiProfile::load(prefs, ssid, pass));
    prefs.entries[CeWifiProfile::kKey] = valid;
    prefs.entries[CeWifiProfile::kKey][7] = 0;
    assert(!CeWifiProfile::load(prefs, ssid, pass));
    prefs.entries[CeWifiProfile::kKey] = valid;
    prefs.entries[CeWifiProfile::kKey][38] = 1;
    assert(!CeWifiProfile::load(prefs, ssid, pass));
    prefs.entries[CeWifiProfile::kKey] = valid;
    prefs.failRemoval = true;
    assert(!CeWifiProfile::supersede(prefs) && prefs.isKey(CeWifiProfile::kKey));
    prefs.failRemoval = false;
    assert(CeWifiProfile::supersede(prefs));
    assert(!CeWifiProfile::load(prefs, ssid, pass));
    assert(prefs.entries == unrelated);
    assert(CeWifiProfile::supersede(prefs));
    assert(CeWifiProfile::save(prefs, "open network", ""));
    assert(CeWifiProfile::load(prefs, ssid, pass) && ssid == "open network" && pass.empty());
    assert(!CeWifiProfile::save(prefs, "", "password"));
    assert(!CeWifiProfile::save(prefs, String(33, 'x'), "password"));
    assert(!CeWifiProfile::save(prefs, "network", String("pass\0word",9)));
    assert(CeWifiProfile::save(prefs, "network", String(64, 'a')));
    assert(!CeWifiProfile::save(prefs, "network", String(64, 'z')));
    std::cout << "CE WiFi profile tests passed: exact 32-byte SSID, atomic record/read, failed-write "
                 "preservation, malformed lengths/data, open networks, explicit portal supersede.\n";
}
