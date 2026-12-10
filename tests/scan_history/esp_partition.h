#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>
constexpr int ESP_PARTITION_TYPE_DATA=1, ESP_PARTITION_SUBTYPE_ANY=255, ESP_OK=0;
struct esp_partition_t { size_t size; };
inline std::vector<uint8_t> mockPartition(2048, 0xff);
inline const esp_partition_t* esp_partition_find_first(int,int,const char*) {
    static esp_partition_t p{2048}; p.size=mockPartition.size(); return &p;
}
inline int esp_partition_read(const esp_partition_t*,size_t offset,void *out,size_t length) {
    if(offset+length>mockPartition.size()) return -1;
    memcpy(out,mockPartition.data()+offset,length); return ESP_OK;
}
