#pragma once
extern int scanStops, enterpriseDisables;
inline void esp_wifi_scan_stop() { ++scanStops; }
inline void esp_wifi_sta_enterprise_disable() { ++enterpriseDisables; }
