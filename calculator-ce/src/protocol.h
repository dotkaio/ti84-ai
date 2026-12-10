#ifndef CGPT_PROTOCOL_H
#define CGPT_PROTOCOL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum { CGPT_FRAME_BYTES = 160 * 120, CGPT_DOC_BYTES = 6144, CGPT_LINE_BYTES = 224 };

/* Decimal parsing is bounded before multiplication, including on 24-bit CE. */
static bool parseNumber(const char **cursor, uint32_t limit, uint32_t *number) {
    const char *p = *cursor;
    uint32_t value = 0;
    if (*p < '0' || *p > '9') return false;
    do {
        unsigned digit = (unsigned)(*p++ - '0');
        if (value > limit / 10 || (value == limit / 10 && digit > limit % 10)) return false;
        value = value * 10 + digit;
    } while (*p >= '0' && *p <= '9');
    *cursor = p;
    *number = value;
    return true;
}

static bool numberOnly(const char *text, uint32_t limit, uint32_t *number) {
    return parseNumber(&text, limit, number) && !*text;
}

static char *numberText(char *out, uint32_t number) {
    char reverse[10];
    unsigned used = 0;
    do {
        reverse[used++] = '0' + number % 10;
        number /= 10;
    } while (number);
    while (used) *out++ = reverse[--used];
    *out = 0;
    return out;
}

static int hexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* Text is displayed safely; network selection uses the original scan index. */
static bool decodeHex(const char *text, char *out, size_t capacity) {
    size_t used = 0;
    while (*text) {
        int high = hexValue(*text++);
        if (high < 0 || !*text) return false;
        int low = hexValue(*text++);
        if (low < 0 || used + 1 >= capacity) return false;
        unsigned c = (unsigned)(high * 16 + low);
        out[used++] = c >= 32 && c <= 126 ? (char)c : '?';
    }
    out[used] = 0;
    return true;
}

static void encodeHex(const char *text, char *out) {
    static const char digits[] = "0123456789ABCDEF";
    if (!*text) { out[0] = '-'; out[1] = 0; return; }
    while (*text) {
        unsigned c = (unsigned char)*text++;
        *out++ = digits[c >> 4];
        *out++ = digits[c & 15];
    }
    *out = 0;
}

static void wipe(void *data, size_t length) {
    volatile unsigned char *p = data;
    while (length--) *p++ = 0;
}

typedef struct {
    uint16_t id;
    char kind[12];
    const char *value;
    size_t binary;
} ReplyHeader;

/* Returns 1 for a tagged reply, 0 for diagnostics, -1 for malformed framing. */
static int parseHeader(const char *line, ReplyHeader *header) {
    if (strncmp(line, "TIAI/2 ", 7)) return 0;
    const char *p = line + 7;
    uint32_t id;
    if (!parseNumber(&p, 65535, &id) || !id || *p++ != ' ') return -1;
    unsigned used = 0;
    while (*p && *p != ' ') {
        if (*p < 'A' || *p > 'Z' || used == sizeof header->kind - 1) return -1;
        header->kind[used++] = *p++;
    }
    if (!used) return -1;
    header->kind[used] = 0;
    header->value = *p ? p + 1 : p;
    header->id = (uint16_t)id;
    header->binary = 0;
    if (!strcmp(header->kind, "FRAME") || !strcmp(header->kind, "DOC")) {
        uint32_t length;
        if (!numberOnly(header->value, CGPT_FRAME_BYTES, &length) || !length) return -1;
        if (!strcmp(header->kind, "FRAME") && length != CGPT_FRAME_BYTES) return -1;
        if (!strcmp(header->kind, "DOC") && length > CGPT_DOC_BYTES) return -1;
        header->binary = (size_t)length;
    }
    return 1;
}

/* Exactly four terminated fields; no hidden fifth field or unterminated tail. */
static bool parseDocument(char *data, size_t length, char *fields[4]) {
    size_t offset = 0;
    for (unsigned field = 0; field < 4; ++field) {
        if (offset >= length) return false;
        fields[field] = data + offset;
        size_t start = offset;
        while (offset < length && data[offset]) {
            unsigned char c = (unsigned char)data[offset];
            if (c < 32 && c != '\n' && c != '\t') return false;
            if (c > 126) return false;
            if (field == 0 && (c == '\n' || c == '\t')) return false;
            if (c == '\t') data[offset] = ' ';
            ++offset;
        }
        if (offset == length || (field == 0 && offset - start > 64)) return false;
        ++offset;
    }
    return offset == length;
}
#endif
