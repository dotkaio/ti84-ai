#pragma once
#include "ce_protocol.h"
#include "ce_scan.h"
#include "ce_wifi.h"

// Wire output is owned by the Arduino loop. The worker never writes Serial.
namespace CeCommands {
static uint16_t lastRequestId = 0;
static uint16_t lastScanRequest = 0;
static uint32_t lastScanJob = 0;
static uint16_t lastJoinRequest = 0;
static uint32_t historyIds[50] = {};
static String historyTitles[50];
static size_t historySize = 0;
static bool historySnapshotValid = false;

inline String hex(const String &value) {
    static const char digits[] = "0123456789ABCDEF";
    String result;
    result.reserve(value.length() * 2);
    for (size_t i = 0; i < value.length(); ++i) {
        const uint8_t c = static_cast<uint8_t>(value[i]);
        result += digits[c >> 4];
        result += digits[c & 15];
    }
    return result;
}
inline void line(uint16_t id, const char *kind, const String &payload = "") {
    Serial.print("\nTIAI/2 ");
    Serial.print(id);
    Serial.write(' ');
    Serial.print(kind);
    if (payload.length()) {
        Serial.write(' ');
        for (size_t i = 0; i < payload.length() && i < 191; ++i) {
            const uint8_t c = static_cast<uint8_t>(payload[i]);
            Serial.write(c >= 32 && c <= 126 ? c : '?');
        }
    }
    Serial.write('\n');
}
inline void fail(uint16_t id, const String &error) {
    line(id, "ERR", error.length() ? error : String("Request failed"));
}
inline bool bytes(const uint8_t *data, size_t length) {
    size_t sent = 0;
    uint32_t lastProgress = millis();
    while (sent < length) {
        if (!Serial || millis() - lastProgress > 5000) return false;
        const size_t remaining = length - sent;
        const size_t written = Serial.write(data + sent, remaining > 512 ? 512 : remaining);
        if (written) {
            sent += written;
            lastProgress = millis();
        } else {
            delay(1);
        }
    }
    return true;
}
inline bool occupied(uint16_t id) {
    if (CeScan::busy()) {
        fail(id, "A scan is running. Open History when it finishes.");
        return true;
    }
    return false;
}
inline void handle(const String &command) {
    CeProtocol::Request request;
    if (!CeProtocol::parse(command.c_str(), command.length(), request)) {
        fail(request.id, "Malformed request");
        CeProtocol::erasePassword(request);
        return;
    }
    const uint16_t id = request.id;
    // Only an immediate retry replays a mutation. A wrapped future ID can never
    // return an old scan/job or skip a new WiFi connection.
    if (id != lastRequestId) {
        lastScanRequest = 0;
        lastJoinRequest = 0;
        lastRequestId = id;
    }
    String error;
    switch (request.verb) {
    case CeProtocol::Verb::Hello:
        lastScanRequest = 0;
        lastJoinRequest = 0;
        historySnapshotValid = false;
        line(id, "OK", "CGPT2");
        break;
    case CeProtocol::Verb::Preview: {
        if (occupied(id)) break;
        uint8_t *pixels = nullptr;
        size_t length = 0;
        if (!Camera::capturePreviewRgb332(&pixels, &length) ||
            !pixels || length != CeProtocol::FrameBytes) {
            free(pixels);
            fail(id, "Camera unavailable. Check the camera connection.");
            break;
        }
        line(id, "FRAME", String(static_cast<unsigned>(length)));
        bytes(pixels, length);
        free(pixels);
        break;
    }
    case CeProtocol::Verb::Scan:
        // Retrying the same capture request returns its job, never a second photo.
        if (id == lastScanRequest && lastScanJob == CeScan::jobId()) {
            line(id, "JOB", String(lastScanJob));
        } else if (CeWifi::busy() || WifiManager::isConnectPending()) {
            fail(id, "Finish connecting WiFi before scanning.");
        } else if (CeScan::begin(error)) {
            lastScanRequest = id;
            lastScanJob = CeScan::jobId();
            line(id, "JOB", String(lastScanJob));
        } else {
            fail(id, error);
        }
        break;
    case CeProtocol::Verb::JobStatus:
        if (!request.first || request.first != CeScan::jobId()) {
            fail(id, "Scan no longer available. Open History.");
            break;
        }
        switch (CeScan::state()) {
        case CeScan::State::Capture: line(id, "BUSY", "CAPTURE"); break;
        case CeScan::State::Analyze: line(id, "BUSY", "ANALYZE"); break;
        case CeScan::State::Save: line(id, "BUSY", "SAVE"); break;
        case CeScan::State::Done: line(id, "DONE", String(CeScan::resultId())); break;
        case CeScan::State::Retake: line(id, "RETAKE", CeScan::error()); break;
        case CeScan::State::Failed: fail(id, CeScan::error()); break;
        default: fail(id, "No scan is running."); break;
        }
        break;
    case CeProtocol::Verb::HistoryCount:
        historySnapshotValid = CeScan::historySnapshot(historyIds, historyTitles, 50, historySize);
        if (!historySnapshotValid) fail(id, CeScan::historyError());
        else line(id, "COUNT", String(static_cast<unsigned>(historySize)));
        break;
    case CeProtocol::Verb::HistoryList:
        if (!historySnapshotValid || request.first >= historySize)
            fail(id, "Chat list changed. Reopen History.");
        else line(id, "CHAT", String(historyIds[request.first]) + " " + hex(historyTitles[request.first]));
        break;
    case CeProtocol::Verb::HistoryOpen: {
        String document;
        if (!CeScan::document(request.first, document, error)) {
            fail(id, error);
        } else if (!document.length() || document.length() > CeProtocol::MaxDocument) {
            fail(id, "Saved answer exceeds the display limit.");
        } else {
            line(id, "DOC", String(static_cast<unsigned>(document.length())));
            bytes(reinterpret_cast<const uint8_t *>(document.c_str()), document.length());
        }
        break;
    }
    case CeProtocol::Verb::WifiScan:
        if (occupied(id)) break;
        if (CeWifi::beginScan(error)) line(id, "BUSY");
        else fail(id, error);
        break;
    case CeProtocol::Verb::WifiScanStatus: {
        const int result = CeWifi::pollScan(error);
        if (result == -2) line(id, "BUSY");
        else if (result < 0) fail(id, error);
        else line(id, "COUNT", String(CeWifi::generation()) + " " + String(result));
        break;
    }
    case CeProtocol::Verb::WifiNetwork: {
        CeWifi::NetworkInfo network;
        if (request.second >= 16 ||
            !CeWifi::network(request.first, static_cast<uint8_t>(request.second), network)) {
            fail(id, "Network list changed. Scan again.");
        } else {
            line(id, "NET", String(network.auth) + " " + String(network.rssi) +
                 " " + hex(network.ssid));
        }
        break;
    }
    case CeProtocol::Verb::WifiJoin: {
        if (occupied(id)) break;
        if (id == lastJoinRequest) {
            line(id, "BUSY");
        } else if (request.second >= 16) {
            fail(id, "Invalid network. Scan again.");
        } else {
            String password(request.password);
            const bool accepted = CeWifi::beginJoin(request.first,
                static_cast<uint8_t>(request.second), password, error);
            for (size_t i = 0; i < password.length(); ++i) password.setCharAt(i, '\0');
            if (accepted) {
                lastJoinRequest = id;
                line(id, "BUSY");
            } else fail(id, error);
        }
        break;
    }
    case CeProtocol::Verb::WifiStatus: {
        const int result = CeWifi::pollJoin(error);
        if (result == -2) line(id, "BUSY");
        else if (result == 1) line(id, "CONNECTED", hex(CeWifi::connectedSsid()));
        else fail(id, error);
        break;
    }
    }
    CeProtocol::erasePassword(request);
}
} // namespace CeCommands
