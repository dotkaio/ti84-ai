#pragma once

#include <Arduino.h>
#include <LittleFS.h>
#include <esp_partition.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <array>
#include <algorithm>
#include <limits>
#include "scan_document.h"

// Only /cgpt/*.cgt belongs to this store. Existing foreign/corrupt data is never
// reformatted or deleted. A fully erased partition can be initialized once.
namespace ChatStore {
constexpr size_t kCapacity = 50;
struct Entry { uint32_t id = 0; String title; };
static std::array<Entry, kCapacity> entries;
static size_t count = 0;
static uint32_t nextId = 1;
static bool mounted = false;
static String lastError;
static SemaphoreHandle_t mutex = nullptr;
static const uint8_t kMagic[8] = {'C','G','P','T','C','H','2',0};

class Guard {
    bool held_;
public:
    Guard() : held_(mutex && xSemaphoreTake(mutex, pdMS_TO_TICKS(1000)) == pdTRUE) {}
    ~Guard() { if (held_) xSemaphoreGive(mutex); }
    explicit operator bool() const { return held_; }
};

inline uint32_t read32(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}
inline void write32(uint8_t *p, uint32_t n) {
    for (uint8_t i = 0; i < 4; ++i) p[i] = static_cast<uint8_t>(n >> (8 * i));
}
inline String pathFor(uint32_t id, bool temp = false) {
    char path[32];
    snprintf(path, sizeof(path), "/cgpt/%010lu.%s",
             static_cast<unsigned long>(id), temp ? "tmp" : "cgt");
    return String(path);
}

inline bool readRecord(const String &path, uint32_t expectedId, String &doc) {
    File file = LittleFS.open(path, FILE_READ);
    if (!file || file.isDirectory() || file.size() < 20 ||
        file.size() > ScanDocument::kMaxDocument + 20) return false;
    uint8_t header[20];
    if (file.read(header, sizeof(header)) != sizeof(header) ||
        memcmp(header, kMagic, sizeof(kMagic)) ||
        read32(header + 8) != expectedId) return false;
    const uint32_t length = read32(header + 12);
    if (length == 0 || length > ScanDocument::kMaxDocument || file.size() != length + 20) return false;
    std::string payload(length, '\0');
    if (file.read(reinterpret_cast<uint8_t *>(&payload[0]), length) != length ||
        ScanDocument::checksum(reinterpret_cast<const uint8_t *>(payload.data()), length) !=
            read32(header + 16)) return false;
    ScanDocument::Document parsed;
    if (!ScanDocument::decode(payload, parsed)) return false;
    doc = String(payload.data(), payload.size());
    return doc.length() == payload.size();
}

inline void insertEntry(uint32_t id, const String &title) {
    size_t slot = 0;
    while (slot < count && entries[slot].id > id) ++slot;
    if (slot == kCapacity) return;
    if (slot < count && entries[slot].id == id) return;
    if (count < kCapacity) ++count;
    for (size_t i = count - 1; i > slot; --i) entries[i] = entries[i - 1];
    entries[slot].id = id;
    entries[slot].title = title;
}

inline bool partitionErased() {
    const esp_partition_t *partition = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "spiffs");
    if (!partition || partition->size == 0) return false;
    uint8_t buffer[1024];
    for (size_t offset = 0; offset < partition->size; offset += sizeof(buffer)) {
        const size_t length = std::min<size_t>(sizeof(buffer), static_cast<size_t>(partition->size) - offset);
        if (esp_partition_read(partition, offset, buffer, length) != ESP_OK) return false;
        for (size_t i = 0; i < length; ++i) if (buffer[i] != 0xff) return false;
        if ((offset & 0x3fff) == 0) vTaskDelay(1);
    }
    return true;
}

inline bool filenameId(const char *name, uint32_t &id) {
    const char *base = strrchr(name, '/');
    base = base ? base + 1 : name;
    if (strlen(base) != 14 || (strcmp(base + 10, ".cgt") && strcmp(base + 10, ".tmp"))) return false;
    uint64_t value = 0;
    for (size_t i = 0; i < 10; ++i) {
        if (base[i] < '0' || base[i] > '9') return false;
        value = value * 10 + static_cast<unsigned>(base[i] - '0');
    }
    if (value == 0 || value > UINT32_MAX) return false;
    id = static_cast<uint32_t>(value);
    return true;
}

inline void init() {
    if (mutex) return;
    mutex = xSemaphoreCreateMutex();
    Guard guard;
    if (!guard) { lastError = "History memory unavailable"; return; }
    if (!LittleFS.begin(false, "/littlefs", 4, "spiffs")) {
        if (!partitionErased() || !LittleFS.format() ||
            !LittleFS.begin(false, "/littlefs", 4, "spiffs")) {
            lastError = "History storage unavailable; existing flash preserved";
            return;
        }
    }
    if (!LittleFS.exists("/cgpt") && !LittleFS.mkdir("/cgpt")) {
        lastError = "History folder unavailable"; return;
    }
    File dir = LittleFS.open("/cgpt");
    if (!dir || !dir.isDirectory()) { lastError = "History folder unavailable"; return; }
    uint32_t maxId = 0;
    for (File file = dir.openNextFile(); file; file = dir.openNextFile()) {
        uint32_t id;
        const String name = file.name();
        const bool regular = !file.isDirectory();
        file.close();
        if (!regular || !filenameId(name.c_str(), id)) continue;
        // Reserve IDs even for corrupt records. Never replace such a record.
        maxId = std::max(maxId, id);
        if (name.endsWith(".tmp")) continue;
        String doc;
        if (!readRecord(pathFor(id), id, doc)) continue;
        insertEntry(id, String(doc.c_str()));
    }
    nextId = maxId == UINT32_MAX ? 0 : maxId + 1;
    // Recover interrupted retention cleanup, validating each owned file again.
    dir.close();
    if (count == kCapacity) {
        dir = LittleFS.open("/cgpt");
        for (File file = dir.openNextFile(); file; file = dir.openNextFile()) {
            uint32_t id;
            const String name = file.name();
            const bool regular = !file.isDirectory();
            file.close();
            if (!regular || !filenameId(name.c_str(), id) || name.endsWith(".tmp") ||
                id >= entries[count - 1].id) continue;
            String doc;
            if (readRecord(pathFor(id), id, doc)) LittleFS.remove(pathFor(id));
        }
    }
    mounted = true;
    lastError = "";
}

inline bool available() { Guard guard; return guard && mounted; }
inline String error() { Guard guard; return guard ? lastError : String("History busy"); }
inline size_t size() { Guard guard; return guard && mounted ? count : 0; }

inline bool snapshot(uint32_t *ids, String *titles, size_t capacity, size_t &outCount) {
    Guard guard;
    outCount = 0;
    if (!guard || !mounted || !ids || !titles || capacity < count) return false;
    for (size_t i = 0; i < count; ++i) {
        ids[i] = entries[i].id;
        titles[i] = entries[i].title;
        if (titles[i].length() != entries[i].title.length()) return false;
    }
    outCount = count;
    return true;
}

inline bool entry(size_t index, uint32_t &id, String &title) {
    Guard guard;
    if (!guard || !mounted || index >= count) return false;
    id = entries[index].id;
    title = entries[index].title;
    return true;
}

inline bool open(uint32_t id, String &doc, String &error) {
    Guard guard;
    if (!guard) { error = "History busy. Try again."; return false; }
    if (!mounted) { error = lastError; return false; }
    bool found = false;
    for (size_t i = 0; i < count; ++i) if (entries[i].id == id) found = true;
    if (!found || !readRecord(pathFor(id), id, doc)) {
        error = "Chat unavailable or damaged"; return false;
    }
    return true;
}

inline bool append(const String &doc, uint32_t &id, String &error) {
    Guard guard;
    id = 0;
    if (!guard) { error = "History busy; result not saved"; return false; }
    if (!mounted) { error = lastError; return false; }
    if (!nextId) { error = "History ID limit reached; result not saved"; return false; }
    ScanDocument::Document parsed;
    if (!ScanDocument::decode(std::string(doc.c_str(), doc.length()), parsed)) {
        error = "Invalid history document"; return false;
    }
    // Never truncate a file left by an interrupted write.
    while (nextId && (LittleFS.exists(pathFor(nextId)) || LittleFS.exists(pathFor(nextId, true))))
        ++nextId;
    if (!nextId) { error = "History ID limit reached; result not saved"; return false; }
    const uint32_t candidate = nextId++;
    const String path = pathFor(candidate), temporary = pathFor(candidate, true);
    uint8_t header[20];
    memcpy(header, kMagic, sizeof(kMagic));
    write32(header + 8, candidate);
    write32(header + 12, doc.length());
    write32(header + 16, ScanDocument::checksum(
        reinterpret_cast<const uint8_t *>(doc.c_str()), doc.length()));
    File file = LittleFS.open(temporary, FILE_WRITE);
    if (!file) { error = "History storage full; result not saved"; return false; }
    const bool written = file.write(header, sizeof(header)) == sizeof(header) &&
        file.write(reinterpret_cast<const uint8_t *>(doc.c_str()), doc.length()) == doc.length();
    file.flush();
    file.close();
    String verified;
    if (!written || !readRecord(temporary, candidate, verified) ||
        verified.length() != doc.length() ||
        memcmp(verified.c_str(), doc.c_str(), doc.length()) ||
        !LittleFS.rename(temporary, path)) {
        LittleFS.remove(temporary); // only this append created this path
        error = "History write failed; result not saved"; return false;
    }
    const uint32_t oldId = count == kCapacity ? entries[count - 1].id : 0;
    insertEntry(candidate, String(parsed.title.c_str()));
    id = candidate;
    lastError = "";
    // New record is durable before removing the oldest validated record.
    if (oldId && !LittleFS.remove(pathFor(oldId)))
        lastError = "History saved; oldest record cleanup deferred";
    return true;
}
}  // namespace ChatStore
