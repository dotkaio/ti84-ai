#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <algorithm>
#include <array>

#include "config.h"
#include "wifi_manager.h"
#include "scan_document.h"

#ifdef TIAI_CE_USB
#define CGPT_AI_PRINTF(...) ((void)0)
#define CGPT_AI_PRINTLN(...) ((void)0)
#else
#define CGPT_AI_PRINTF(...) Serial.printf(__VA_ARGS__)
#define CGPT_AI_PRINTLN(...) Serial.println(__VA_ARGS__)
#endif

namespace AIGateway {

struct ConversationTurn {
    String prompt;
    String response;
};

using Conversation = std::array<ConversationTurn, 4>;

namespace {

constexpr uint16_t kMaxOutputTokens = 512;
constexpr float kRequestTemperature = 0.3f;
constexpr unsigned long kWifiReconnectDelayMs = 250;
constexpr unsigned long kTransportRetryDelayMs = 300;
constexpr unsigned long kWifiReconnectTimeoutMs = 10000;
constexpr uint16_t kHttpConnectTimeoutMs = 15000;
constexpr uint32_t kHttpRequestTimeoutMs = 60000;
constexpr size_t kResponseParseSlack = 4096;
constexpr size_t kErrorParseSlack = 2048;
constexpr char kDefaultVisionPrompt[] = "Read the image and answer.";

struct RequestOptions {
    const String &userMessage;
    const String &imageBase64;
    String instructions;
    bool isVision;
    uint16_t maxOutputTokens = kMaxOutputTokens;
};

struct RequestResult {
    int httpCode = HTTPC_ERROR_CONNECTION_REFUSED;
    String rawBody = "";
};

Conversation conversation;

void appendJsonString(String &out, const String &value) {
    out += '"';
    for (unsigned int i = 0; i < value.length(); i++) {
        const char c = value[i];
        switch (c) {
            case '"':
                out += "\\\"";
                break;
            case '\\':
                out += "\\\\";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\r':
                out += "\\r";
                break;
            case '\t':
                out += "\\t";
                break;
            default:
                out += c;
                break;
        }
    }
    out += '"';
}

String buildVisionInstructions() {
    String instructions = CAMERA_PROMPT;
    if (WifiManager::photoRecapEnabled()) {
        instructions += CAMERA_RECAP_SUFFIX;
    }
    return instructions;
}

void logDnsState(const char *prefix) {
    CGPT_AI_PRINTF("%s dns1=%s dns2=%s\n",
                  prefix,
                  WiFi.dnsIP(0).toString().c_str(),
                  WiFi.dnsIP(1).toString().c_str());
}

bool ensureGatewayHostResolves() {
    IPAddress resolved;
    if (WiFi.hostByName(GATEWAY_HOST, resolved)) {
        CGPT_AI_PRINTF("DNS OK: %s -> %s\n", GATEWAY_HOST, resolved.toString().c_str());
        return true;
    }

    logDnsState("DNS fail:");
    CGPT_AI_PRINTLN("Reconnecting WiFi to recover DNS...");
    WifiManager::disconnect();
    delay(kWifiReconnectDelayMs);
    if (!WifiManager::connect(kWifiReconnectTimeoutMs)) {
        return false;
    }

    if (WiFi.hostByName(GATEWAY_HOST, resolved)) {
        CGPT_AI_PRINTF("DNS OK after reconnect: %s -> %s\n",
                      GATEWAY_HOST, resolved.toString().c_str());
        return true;
    }

    logDnsState("DNS still failing:");
    return false;
}

void addTextInputMessage(JsonArray input, const char *role, const String &text) {
    JsonObject message = input.createNestedObject();
    message["role"] = role;
    message["content"] = text.c_str();
}

String buildTextRequestBody(const RequestOptions &options) {
    const size_t messageCount = 2 * conversation.size() + 1;
    DynamicJsonDocument doc(JSON_OBJECT_SIZE(6) + JSON_ARRAY_SIZE(messageCount) +
                            messageCount * JSON_OBJECT_SIZE(2));

    doc["model"] = GATEWAY_MODEL;
    doc["instructions"] = options.instructions.c_str();
    doc["temperature"] = kRequestTemperature;
    doc["max_output_tokens"] = options.maxOutputTokens;
    doc["store"] = false;

    JsonArray input = doc.createNestedArray("input");
    // Gateway HTTP requests carry their earlier messages in the input array.
    for (const ConversationTurn &turn : conversation) {
        if (turn.prompt.length() > 0) {
            addTextInputMessage(input, "user", turn.prompt);
            addTextInputMessage(input, "assistant", turn.response);
        }
    }
    addTextInputMessage(input, "user", options.userMessage);

    String body;
    if (doc.overflowed() || !body.reserve(measureJson(doc))) {
        return "";
    }
    serializeJson(doc, body);
    return body;
}

String buildVisionRequestBody(const RequestOptions &options) {
    // This path is intentionally manual. Fully materializing the image request in
    // ArduinoJson would duplicate a very large base64 string in RAM, which makes
    // TLS uploads noticeably less reliable on the ESP32. The text-only path can
    // use ArduinoJson safely because those payloads stay small.
    const String prompt = options.userMessage.length() > 0
        ? options.userMessage
        : String(kDefaultVisionPrompt);

    String body;
    // Reserve once so we do not keep reallocating while appending a 100KB+ image.
    if (!body.reserve(strlen(GATEWAY_MODEL) + options.instructions.length() + prompt.length() +
                      options.imageBase64.length() + 320)) {
        return "";
    }
    body += "{\"model\":";
    appendJsonString(body, GATEWAY_MODEL);
    body += ",\"instructions\":";
    appendJsonString(body, options.instructions);
    body += ",\"input\":[{\"type\":\"message\",\"role\":\"user\",\"content\":[{\"type\":\"input_text\",\"text\":";
    appendJsonString(body, prompt);
    body += "},{\"type\":\"input_image\",\"detail\":\"auto\",\"image_url\":\"data:image/jpeg;base64,";
    body += options.imageBase64;
    body += "\"}]}],\"max_output_tokens\":";
    body += String(options.maxOutputTokens);
    body += ",\"temperature\":";
    body += String(kRequestTemperature, 1);
    body += ",\"store\":false}";
    return body;
}

String buildRequestBody(const RequestOptions &options) {
    return options.isVision ? buildVisionRequestBody(options)
                            : buildTextRequestBody(options);
}

bool extractOutputText(const String &rawResponse, String &content) {
    DynamicJsonDocument doc(rawResponse.length() + kResponseParseSlack);
    const DeserializationError err = deserializeJson(doc, rawResponse);
    if (err) {
        content = "Error: malformed response";
        return false;
    }

    JsonArray output = doc["output"].as<JsonArray>();
    for (JsonObject item : output) {
        const char *itemType = item["type"] | "";
        if (strcmp(itemType, "message") != 0) {
            continue;
        }

        JsonArray parts = item["content"].as<JsonArray>();
        for (JsonObject part : parts) {
            const char *partType = part["type"] | "";
            const char *text = part["text"] | "";
            if ((strcmp(partType, "output_text") == 0 || strcmp(partType, "text") == 0) &&
                text[0] != '\0') {
                content += text;
            }
        }
    }

    if (content.length() == 0) {
        content = "Error: no content in response";
        return false;
    }
    return true;
}

String extractErrorMessage(const String &rawResponse) {
    DynamicJsonDocument doc(rawResponse.length() + kErrorParseSlack);
    const DeserializationError err = deserializeJson(doc, rawResponse);
    if (err) {
        return rawResponse.substring(0, 200);
    }

    const char *errorMessage = doc["error"]["message"] | nullptr;
    if (errorMessage && errorMessage[0] != '\0') {
        return String(errorMessage);
    }

    const char *message = doc["message"] | nullptr;
    if (message && message[0] != '\0') {
        return String(message);
    }

    return rawResponse.substring(0, 200);
}

RequestResult runRequest(const String &body, const String &apiKey) {
    RequestResult result;

    WiFiClientSecure client;
    client.useBuiltinCACertBundle();
    client.setHandshakeTimeout(30);
    client.setTimeout(30);

    HTTPClient http;
    const String url = "https://" + String(GATEWAY_HOST) + String(GATEWAY_PATH);
    if (!http.begin(client, url)) {
        result.rawBody = "begin failed";
        return result;
    }

    http.setReuse(false);
    http.setConnectTimeout(kHttpConnectTimeoutMs);
    http.setTimeout(kHttpRequestTimeoutMs);
    http.addHeader("Content-Type", "application/json");
    http.addHeader("Authorization", "Bearer " + apiKey);

    result.httpCode = http.POST(body);
    if (result.httpCode > 0) {
        result.rawBody = http.getString();
    } else {
        result.rawBody = http.errorToString(result.httpCode);
    }
    http.end();

    CGPT_AI_PRINTF("API result code: %d\n", result.httpCode);
    return result;
}

RequestResult runRequestWithRetry(const String &body, const String &apiKey) {
    RequestResult result = runRequest(body, apiKey);
    if (result.httpCode > 0) {
        return result;
    }

    CGPT_AI_PRINTF("Transport error %d. Retrying once...\n", result.httpCode);
    delay(kTransportRetryDelayMs);
    WifiManager::disconnect();
    delay(kWifiReconnectDelayMs);
    WifiManager::connect(kWifiReconnectTimeoutMs);
    ensureGatewayHostResolves();
    return runRequest(body, apiKey);
}

String chat(const String &userMessage, const String &imageBase64) {
    if (!WifiManager::isConnected()) {
        return "Error: WiFi not connected";
    }

    const String apiKey = WifiManager::getGatewayKey();
    if (apiKey.length() == 0) {
        return "Error: No Gateway key configured";
    }

    if (!ensureGatewayHostResolves()) {
        return "DNS ERROR";
    }

    const bool isVision = imageBase64.length() > 0;
    const RequestOptions options{userMessage, imageBase64,
                                 isVision ? buildVisionInstructions() : String(SYSTEM_PROMPT),
                                 isVision};
    const String body = buildRequestBody(options);
    if (body.length() == 0) {
        return "Error: Request too large";
    }
    const RequestResult result = runRequestWithRetry(body, apiKey);

    String response;
    if (result.httpCode == 200) {
        if (extractOutputText(result.rawBody, response) && !isVision) {
            std::move(conversation.begin() + 1, conversation.end(), conversation.begin());
            conversation.back() = {userMessage, response};
        }
    } else if (result.httpCode == 401 || result.httpCode == 403) {
        response = "Error: Gateway access denied";
    } else if (result.httpCode > 0) {
        response = "API error " + String(result.httpCode) + ": " +
                   extractErrorMessage(result.rawBody);
        CGPT_AI_PRINTLN(response);
    } else {
        if (result.rawBody == "connection refused") {
            response = "DNS/NET ERROR";
        } else {
            response = "HTTP error " + String(result.httpCode) + ": " + result.rawBody;
        }
        CGPT_AI_PRINTLN(response);
    }

    return response;
}

}  // namespace

const Conversation &currentConversation() {
    return conversation;
}

void swapConversation(Conversation &other) {
    conversation.swap(other);
}

String ask(const String &prompt) {
    conversation = {};
    CGPT_AI_PRINTLN("Conversation cleared");
    return chat(prompt, "");
}

String reply(const String &prompt) {
    return chat(prompt, "");
}

String solveImage(const String &imageBase64) {
    return chat("", imageBase64);
}


// One image request also supplies the history title and all display sections.
// Deliberately avoids changing Wi-Fi configuration/reconnecting from this worker.
bool solveQuestionImage(const String &imageBase64, ScanDocument::Document &solution,
                        String &error) {
    if (!WifiManager::isConnected()) { error = "WiFi disconnected. Open WiFi and connect."; return false; }
    const String apiKey = WifiManager::getGatewayKey();
    if (apiKey.isEmpty()) { error = "Configure the AI Gateway key first."; return false; }
    if (imageBase64.isEmpty()) { error = "Camera capture failed. Please retry."; return false; }
    IPAddress resolved;
    if (!WiFi.hostByName(GATEWAY_HOST, resolved)) {
        error = "Cannot reach AI Gateway. Check WiFi and retry."; return false;
    }
    const String instructions =
        "You are the vision tutor in a TI-84 calculator. Read the photographed question. "
        "Return ONLY one JSON object with exactly these keys: "
        "\"needs_retake\" (boolean), \"title\", \"problem\", \"answer\", \"steps\" (all strings). "
        "If the question is blurry, cropped, missing essential values, or unreadable, set "
        "needs_retake=true; use problem for a brief retake instruction and leave answer and "
        "steps empty. Never guess hidden numbers or invent the problem. "
        "Otherwise set needs_retake=false. title is a descriptive problem name, at most 64 "
        "characters, suitable for a chat list. problem faithfully transcribes the visible "
        "question and given values, max 1024 characters. answer states the final result first, "
        "with variable names, correct units, all roots/cases, and labels matching the image. "
        "Give exact values when possible and clearly label any approximations; max 1024 "
        "characters. steps explains how to solve it in short numbered steps, max 3968 "
        "characters. For multiple visible parts, preserve their labels in answer and steps. "
        "Use plain ASCII only, newlines between steps, x^2, sqrt(x), pi, <=, >= and "
        "parenthesized fractions (a+b)/(c+d). No Markdown, code fences, LaTeX or tables. "
        "Do not include the title in the other fields. Keep explanations concise and complete.";
    const String prompt = "Read and solve the question shown, with the final result and worked steps.";
    const RequestOptions options{prompt, imageBase64, instructions, true, 1600};
    const String body = buildRequestBody(options);
    if (body.isEmpty()) { error = "Image request exceeds available memory."; return false; }
    const RequestResult result = runRequest(body, apiKey);
    if (result.httpCode != 200) {
        if (result.httpCode == 401 || result.httpCode == 403)
            error = "AI Gateway access denied. Check the configured key.";
        else if (result.httpCode == 429)
            error = "AI Gateway is busy. Wait briefly and retry.";
        else if (result.httpCode > 0)
            error = "AI Gateway error " + String(result.httpCode) + ". Please retry.";
        else error = "AI connection timed out or failed. Check WiFi and retry.";
        return false;
    }
    if (result.rawBody.length() > ScanDocument::kMaxJson * 2) {
        error = "AI response too large. Scan one question."; return false;
    }
    String response;
    if (!extractOutputText(result.rawBody, response)) {
        error = "AI returned no usable solution. Please retry."; return false;
    }
    std::string parseError;
    if (!ScanDocument::parse(std::string(response.c_str(), response.length()), solution, parseError)) {
        error = String(parseError.c_str()); return false;
    }
    return true;
}

}  // namespace AIGateway

#undef CGPT_AI_PRINTF
#undef CGPT_AI_PRINTLN
