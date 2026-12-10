#pragma once

#include <Arduino.h>
#include <atomic>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include "ai_gateway.h"
#include "camera.h"
#include "chat_store.h"

namespace CeScan {
enum class State : uint8_t { Idle, Capture, Analyze, Save, Done, Retake, Failed };
static std::atomic<State> currentState{State::Idle};
static std::atomic<uint32_t> currentJob{0};
static uint32_t savedResultId = 0;
static String lastError;
static String liveDocument;
static SemaphoreHandle_t mutex = nullptr;

class Guard {
    bool held_;
public:
    Guard() : held_(mutex && xSemaphoreTake(mutex, pdMS_TO_TICKS(1000)) == pdTRUE) {}
    ~Guard() { if (held_) xSemaphoreGive(mutex); }
    explicit operator bool() const { return held_; }
};

inline State state() { return currentState.load(std::memory_order_acquire); }
inline uint32_t jobId() { return currentJob.load(std::memory_order_acquire); }
inline bool busy() {
    const State value = state();
    return value == State::Capture || value == State::Analyze || value == State::Save;
}
inline void init() {
    if (!mutex) mutex = xSemaphoreCreateMutex();
    ChatStore::init();
}
inline String error() {
    Guard guard;
    return guard ? lastError : String("Scan status busy");
}
inline uint32_t resultId() { Guard guard; return guard ? savedResultId : 0; }
inline bool historyAvailable() { return ChatStore::available(); }
inline String historyError() { return ChatStore::error(); }
inline size_t historyCount() { return ChatStore::size(); }
inline bool historySnapshot(uint32_t *ids, String *titles, size_t capacity, size_t &count) {
    return ChatStore::snapshot(ids, titles, capacity, count);
}
inline bool historyEntry(size_t index, uint32_t &id, String &title) {
    return ChatStore::entry(index, id, title);
}
inline bool document(uint32_t id, String &doc, String &error) {
    if (id != 0) return ChatStore::open(id, doc, error);
    Guard guard;
    if (!guard) { error = "Result busy. Try again."; return false; }
    if (state() != State::Done || liveDocument.isEmpty()) {
        error = "No completed scan"; return false;
    }
    doc = liveDocument;
    if (doc.length() != liveDocument.length()) {
        error = "Not enough memory for solution"; return false;
    }
    return true;
}
inline void finish(State value, const String &message) {
    {
        Guard guard;
        if (guard) lastError = message;
    }
    currentState.store(value, std::memory_order_release);
}

inline void runJob() {
    String image = Camera::captureBase64();
    if (image.isEmpty()) {
        finish(State::Failed, "Camera capture failed. Reopen Scan question."); return;
    }
    currentState.store(State::Analyze, std::memory_order_release);
    ScanDocument::Document solution;
    String requestError;
    const bool solved = AIGateway::solveQuestionImage(image, solution, requestError);
    image = ""; // release the image before constructing/storing the text document
    if (!solved) { finish(State::Failed, requestError); return; }
    if (solution.needsRetake) {
        finish(State::Retake, String(solution.problem.c_str()).substring(0, 160)); return;
    }
    std::string encoded;
    if (!ScanDocument::encode(solution, encoded)) {
        finish(State::Failed, "Cannot display this solution. Scan one question."); return;
    }
    const String document(encoded.data(), encoded.size());
    if (document.length() != encoded.size()) {
        finish(State::Failed, "Not enough memory for solution. Please retry."); return;
    }
    currentState.store(State::Save, std::memory_order_release);
    uint32_t id = 0;
    String storageError;
    ChatStore::append(document, id, storageError);
    bool published = false;
    {
        Guard guard;
        if (guard) {
            liveDocument = document;
            published = liveDocument.length() == document.length();
            savedResultId = id;
            lastError = id ? String("") : storageError;
        }
    }
    if (!published) {
        finish(State::Failed, id ? "Result saved. Reopen it in History." :
            "Not enough memory for result. Please retry.");
        return;
    }
    currentState.store(State::Done, std::memory_order_release);
}

inline void worker(void *) {
    // runJob's Strings/documents are destroyed before this task deletes its stack.
    runJob();
    vTaskDelete(nullptr);
}

inline bool begin(String &error) {
    if (busy()) { error = "A scan is already processing"; return false; }
    if (!mutex) { error = "Scan memory unavailable"; return false; }
    if (!WifiManager::isConnected()) { error = "Open WiFi and connect before scanning."; return false; }
    if (WifiManager::getGatewayKey().isEmpty()) {
        error = "Configure the AI Gateway key first."; return false;
    }
    {
        Guard guard;
        if (!guard) { error = "Scan memory busy. Try again."; return false; }
        lastError = "";
        liveDocument = "";
        savedResultId = 0;
    }
    uint32_t next = currentJob.load() + 1;
    if (!next) next = 1;
    currentJob.store(next, std::memory_order_release);
    currentState.store(State::Capture, std::memory_order_release);
    if (xTaskCreate(worker, "cgpt_scan", 16384, nullptr, 1, nullptr) != pdPASS) {
        error = "Not enough memory to start scan";
        finish(State::Failed, error);
        return false;
    }
    return true;
}
}  // namespace CeScan
