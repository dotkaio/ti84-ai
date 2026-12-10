#pragma once

// Portable validation and wire encoding shared by firmware and host tests.
#include <ArduinoJson.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <string>

namespace ScanDocument {
constexpr size_t kMaxTitle = 64;
constexpr size_t kMaxProblem = 1024;
constexpr size_t kMaxAnswer = 1024;
constexpr size_t kMaxSteps = 3968;
constexpr size_t kMaxDocument = 6144;
constexpr size_t kMaxJson = 20000;

struct Document {
    std::string title, problem, answer, steps;
    bool needsRetake = false;
};

inline bool asciiMath(const std::string &input, std::string &out, size_t limit,
                      bool singleLine, std::string &error) {
    struct Mapping { const char *utf8; const char *ascii; };
    static const Mapping map[] = {
        {"\xC2\xA0", " "}, {"\xC3\x97", "*"}, {"\xC3\xB7", "/"},
        {"\xE2\x88\x92", "-"}, {"\xE2\x89\xA4", "<="}, {"\xE2\x89\xA5", ">="},
        {"\xE2\x89\xA0", "!="}, {"\xE2\x89\x88", "~="}, {"\xE2\x88\x9A", "sqrt"},
        {"\xCF\x80", "pi"}, {"\xCE\xB8", "theta"}, {"\xC2\xB0", " deg"},
        {"\xC2\xB1", "+/-"}, {"\xC2\xB2", "^2"}, {"\xC2\xB3", "^3"},
        {"\xE2\x80\x98", "'"}, {"\xE2\x80\x99", "'"},
        {"\xE2\x80\x9C", "\""}, {"\xE2\x80\x9D", "\""},
        {"\xE2\x80\x93", "-"}, {"\xE2\x80\x94", "-"}, {"\xE2\x86\x92", "->"}
    };
    out.clear();
    out.reserve(input.size() < limit ? input.size() : limit);
    for (size_t i = 0; i < input.size();) {
        const unsigned char c = static_cast<unsigned char>(input[i]);
        if (c >= 32 && c <= 126) { out += static_cast<char>(c); ++i; }
        else if (c == '\n' || c == '\t') {
            out += singleLine ? ' ' : static_cast<char>(c); ++i;
        } else if (c == '\r') { ++i; }
        else {
            bool matched = false;
            for (const auto &item : map) {
                const size_t n = strlen(item.utf8);
                if (input.compare(i, n, item.utf8) == 0) {
                    out += item.ascii;
                    i += n;
                    matched = true;
                    break;
                }
            }
            if (!matched) { error = "Unsupported symbol in solution. Please scan again."; return false; }
        }
        if (out.size() > limit) {
            error = "Solution too long. Scan one question at a time.";
            return false;
        }
    }
    const size_t first = out.find_first_not_of(" \r\n\t");
    if (first == std::string::npos) { out.clear(); return true; }
    out = out.substr(first, out.find_last_not_of(" \r\n\t") - first + 1);
    return true;
}

inline bool parse(const std::string &input, Document &out, std::string &error) {
    out = {};
    error.clear();
    if (input.empty() || input.size() > kMaxJson) {
        error = "Invalid solution size. Please scan again.";
        return false;
    }
    std::string json = input;
    const size_t first = json.find_first_not_of(" \r\n\t");
    if (first != std::string::npos && json.compare(first, 3, "\x60\x60\x60") == 0) {
        const size_t newline = json.find('\n', first);
        const size_t close = json.rfind("\x60\x60\x60");
        if (newline == std::string::npos || close <= newline ||
            json.find_first_not_of(" \r\n\t", close + 3) != std::string::npos) {
            error = "Malformed solution. Please scan again.";
            return false;
        }
        const std::string label = json.substr(first + 3, newline - first - 3);
        if (label != "json" && !label.empty()) {
            error = "Malformed solution. Please scan again."; return false;
        }
        json = json.substr(newline + 1, close - newline - 1);
    }
    DynamicJsonDocument parsed(kMaxJson + 2048);
    if (deserializeJson(parsed, json) || !parsed.is<JsonObject>() ||
        !parsed["needs_retake"].is<bool>()) {
        error = "Malformed solution. Please scan again.";
        return false;
    }
    const char *names[] = {"title", "problem", "answer", "steps"};
    const size_t limits[] = {kMaxTitle, kMaxProblem, kMaxAnswer, kMaxSteps};
    std::string *fields[] = {&out.title, &out.problem, &out.answer, &out.steps};
    for (size_t i = 0; i < 4; ++i) {
        if (!parsed[names[i]].is<const char *>()) {
            error = "Incomplete solution. Please scan again."; return false;
        }
        const JsonString value = parsed[names[i]].as<JsonString>();
        if (!asciiMath(std::string(value.c_str(), value.size()), *fields[i],
                       limits[i], i == 0, error)) return false;
    }
    out.needsRetake = parsed["needs_retake"].as<bool>();
    if (out.needsRetake) {
        if (out.problem.empty()) out.problem = "Question unclear. Move closer and scan again.";
        out.answer.clear();
        out.steps.clear();
        return true;
    }
    if (out.title.empty()) {
        out.title = out.problem.substr(0, kMaxTitle);
        for (char &c : out.title) if (c == '\n' || c == '\t') c = ' ';
    }
    if (out.title.empty() || out.problem.empty() || out.answer.empty() || out.steps.empty()) {
        error = "Incomplete solution. Please scan again."; return false;
    }
    return true;
}

inline bool encode(const Document &doc, std::string &wire) {
    if (doc.needsRetake || doc.title.empty() || doc.problem.empty() ||
        doc.answer.empty() || doc.steps.empty() ||
        doc.title.size() > kMaxTitle || doc.problem.size() > kMaxProblem ||
        doc.answer.size() > kMaxAnswer || doc.steps.size() > kMaxSteps) return false;
    wire.clear();
    wire.reserve(doc.title.size() + doc.problem.size() + doc.answer.size() + doc.steps.size() + 4);
    const std::string *fields[] = {&doc.title, &doc.problem, &doc.answer, &doc.steps};
    for (const auto *field : fields) {
        if (field->find('\0') != std::string::npos) return false;
        wire += *field; wire += '\0';
    }
    return wire.size() <= kMaxDocument;
}

inline bool decode(const std::string &wire, Document &doc) {
    if (wire.empty() || wire.size() > kMaxDocument) return false;
    const size_t limits[] = {kMaxTitle, kMaxProblem, kMaxAnswer, kMaxSteps};
    std::string *fields[] = {&doc.title, &doc.problem, &doc.answer, &doc.steps};
    size_t offset = 0;
    doc = {};
    for (size_t i = 0; i < 4; ++i) {
        const size_t end = wire.find('\0', offset);
        if (end == std::string::npos || end == offset || end - offset > limits[i]) return false;
        *fields[i] = wire.substr(offset, end - offset);
        for (unsigned char c : *fields[i]) {
            if ((c < 32 || c > 126) && !(i != 0 && (c == '\n' || c == '\t'))) return false;
        }
        offset = end + 1;
    }
    return offset == wire.size();
}

inline uint32_t checksum(const uint8_t *data, size_t length) {
    uint32_t crc = 0xffffffffu;
    for (size_t i = 0; i < length; ++i) {
        crc ^= data[i];
        for (uint8_t bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}
}  // namespace ScanDocument
