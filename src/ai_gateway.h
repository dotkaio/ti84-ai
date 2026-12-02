#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <algorithm>
#include <array>

#include "config.h"
#include "wifi_manager.h"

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
    Serial.printf("%s dns1=%s dns2=%s\n",
                  prefix,
                  WiFi.dnsIP(0).toString().c_str(),
                  WiFi.dnsIP(1).toString().c_str());
}

bool ensureGatewayHostResolves() {
    IPAddress resolved;
    if (WiFi.hostByName(GATEWAY_HOST, resolved)) {
        Serial.printf("DNS OK: %s -> %s\n", GATEWAY_HOST, resolved.toString().c_str());
        return true;
    }

    logDnsState("DNS fail:");
    Serial.println("Reconnecting WiFi to recover DNS...");
    WifiManager::disconnect();
    delay(kWifiReconnectDelayMs);
    if (!WifiManager::connect(kWifiReconnectTimeoutMs)) {
        return false;
    }

    if (WiFi.hostByName(GATEWAY_HOST, resolved)) {
        Serial.printf("DNS OK after reconnect: %s -> %s\n",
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
    doc["max_output_tokens"] = kMaxOutputTokens;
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
    body += String(kMaxOutputTokens);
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

    Serial.printf("API result code: %d\n", result.httpCode);
    return result;
}

RequestResult runRequestWithRetry(const String &body, const String &apiKey) {
    RequestResult result = runRequest(body, apiKey);
    if (result.httpCode > 0) {
        return result;
    }

    Serial.printf("Transport error %d. Retrying once...\n", result.httpCode);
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
        Serial.println(response);
    } else {
        if (result.rawBody == "connection refused") {
            response = "DNS/NET ERROR";
        } else {
            response = "HTTP error " + String(result.httpCode) + ": " + result.rawBody;
        }
        Serial.println(response);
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
    Serial.println("Conversation cleared");
    return chat(prompt, "");
}

String reply(const String &prompt) {
    return chat(prompt, "");
}

String solveImage(const String &imageBase64) {
    return chat("", imageBase64);
}

}  // namespace AIGateway
