#include <graphx.h>
#include "viewfinder.h"
#include <srldrvce.h>
#include <tice.h>
#include <stdbool.h>
#include <string.h>
#include <time.h>

enum { PromptLimit = 240, ResponseWidth = 16, ResponseRows = 5 };
static srl_device_t serial;
static usb_device_t pendingDevice;
static uint8_t serialBuffer[512];
static bool connected, discardingCamera, discardingReply, needsHandshake = true;
static bool exchangeCancelled;
static clock_t cleanupStarted;
static void serviceCameraCleanup(void);
static void serviceReplyCleanup(void);
static char response[ResponseWidth * ResponseRows + 1];
static const char *status = "Connect XIAO with USB OTG";

static usb_error_t usbEvent(usb_event_t event, void *data, usb_callback_data_t *context) {
    usb_error_t error = srl_UsbEventCallback(event, data, context);
    if (error != USB_SUCCESS) return error;
    if (event == USB_DEVICE_CONNECTED_EVENT && !(usb_GetRole() & USB_ROLE_DEVICE)) {
        usb_ResetDevice(data);
    } else if (event == USB_DEVICE_ENABLED_EVENT && !(usb_GetRole() & USB_ROLE_DEVICE)) {
        if (!connected) pendingDevice = data;
    } else if (event == USB_DEVICE_DISCONNECTED_EVENT) {
        if (data == pendingDevice) pendingDevice = NULL;
        if (connected && data == serial.dev) {
            connected = false;
            discardingCamera = false;
            discardingReply = false;
            needsHandshake = true;
            srl_Close(&serial);
            status = "USB disconnected";
        }
    }
    return USB_SUCCESS;
}

static void serviceUsb(void) {
    usb_HandleEvents();
    serviceCameraCleanup();
    serviceReplyCleanup();
    if (!pendingDevice) return;
    usb_device_t device = pendingDevice;
    pendingDevice = NULL;
    usb_RefDevice(device);
    if (srl_Open(&serial, device, serialBuffer, sizeof serialBuffer, SRL_INTERFACE_ANY, 115200) == SRL_SUCCESS) {
        connected = true;
        needsHandshake = true;
        // Native Arduino USB CDC requires DTR asserted before sending data.
        const usb_control_setup_t lineState = {0x21, 0x22, 3, 0, 0};
        if (usb_DefaultControlTransfer(device, &lineState, NULL, 3, NULL) != USB_SUCCESS) {
            if (connected) srl_Close(&serial);
            connected = false;
        }
    }
    usb_UnrefDevice(device);
    status = connected ? "USB connected" : "Could not open XIAO USB";
}

// One request at a time. A cancelled/timed-out reply is drained in the menu;
// it must never become the answer to a later request. A PING on every new USB
// connection is a barrier after any request still running on the accessory.
static struct {
    char request[PromptLimit + 16];
    char line[sizeof response + 7];
    size_t length, sent, used;
    bool overflow, sync;
} reply;

static int pollReply(char *result) {
    static const char prefix[] = "TIAI/1 ";
    if (reply.sent < reply.length) {
        int n = srl_Write(&serial, reply.request + reply.sent, reply.length - reply.sent);
        if (n < 0) return -1;
        reply.sent += n;
    }
    // Read one byte at a time so a completed line never swallows the beginning
    // of a following frame. Bound work per poll to keep key input responsive.
    for (unsigned i = 0; i < 64; ++i) {
        char c;
        int n = srl_Read(&serial, &c, 1);
        if (n < 0) return -1;
        if (!n) break;
        if (c == '\r') continue;
        if (c != '\n') {
            if (reply.used < sizeof reply.line - 1) reply.line[reply.used++] = c;
            else reply.overflow = true;
            continue;
        }
        reply.line[reply.used] = '\0';
        const bool valid = !reply.overflow &&
            !strncmp(reply.line, prefix, sizeof prefix - 1);
        const char *value = reply.line + sizeof prefix - 1;
        reply.used = 0;
        reply.overflow = false;
        const bool ready = valid && !strcmp(value, "CE READY");
        if (valid && (reply.sync ? ready : !ready)) {
            if (result) strcpy(result, value);
            if (reply.sync) needsHandshake = false;
            return 1;
        }
    }
    return 0;
}

static void serviceReplyCleanup(void) {
    if (!discardingReply || !connected) return;
    if (pollReply(NULL) == 1) {
        discardingReply = false;
        status = "XIAO ready";
    }
}

static bool exchange(const char *command, unsigned seconds) {
    exchangeCancelled = false;
    if (discardingReply) {
        strcpy(response, "Earlier request is still finishing. Please try again shortly.");
        return false;
    }
    const size_t commandLength = strlen(command);
    if (commandLength > PromptLimit + 6) {
        strcpy(response, "Question is too long.");
        return false;
    }
    memset(&reply, 0, sizeof reply);
    memcpy(reply.request, "\nTIAI ", 6);
    memcpy(reply.request + 6, command, commandLength);
    reply.length = commandLength + 7;
    reply.request[reply.length - 1] = '\n';
    reply.sync = !strcmp(command, "PING");
    response[0] = '\0';
    const clock_t start = clock();
    while (connected && (unsigned long)(clock() - start) < seconds * CLOCKS_PER_SEC) {
        serviceUsb();
        if (!connected) break;
        const int result = pollReply(response);
        if (result == 1) { status = "XIAO ready"; return true; }
        if (result < 0) break;
        if (os_GetCSC() == sk_Clear) { exchangeCancelled = true; break; }
    }
    // A PING has no user operation to protect. A retry can safely delimit a
    // partial PING, and duplicate CE READY replies are filtered by pollReply.
    discardingReply = connected && reply.sent != 0 && !reply.sync;
    if (discardingReply) status = "Finishing earlier request";
    else if (connected && reply.sync) status = "Check XIAO CE firmware";
    strcpy(response, !connected ? "USB disconnected. Reconnect XIAO and try again." :
           reply.sync ? "XIAO did not answer. Use CE firmware, then reconnect USB." :
           "No reply yet. CLEAR returns to the menu. The request is still pending.");
    return false;
}

enum {
    UiBackground = 16, UiInk, UiMuted, UiLine, UiAccent, UiWhite, UiSuccess, UiHeader
};

static void setUiPalette(void) {
    static const uint16_t colors[] = {
        gfx_RGBTo1555(245, 247, 250), gfx_RGBTo1555(22, 35, 49),
        gfx_RGBTo1555(78, 94, 110), gfx_RGBTo1555(214, 223, 230),
        gfx_RGBTo1555(0, 96, 128), gfx_RGBTo1555(255, 255, 255),
        gfx_RGBTo1555(16, 132, 84), gfx_RGBTo1555(16, 38, 56)
    };
    gfx_SetPalette(colors, sizeof colors, UiBackground);
    // GraphX defaults this to 255, which would hide white camera labels.
    gfx_SetTextTransparentColor(254);
}

static void printLine(const char *value, int y) {
    gfx_PrintStringXY(value, 12, y);
}

static void drawFrame(const char *title, const char *footer) {
    gfx_FillScreen(UiBackground);
    gfx_SetColor(UiHeader);
    gfx_FillRectangle(0, 0, 320, 45);
    gfx_SetTextFGColor(UiWhite);
    gfx_SetTextBGColor(UiHeader);
    gfx_SetTextScale(2, 2);
    if (gfx_GetStringWidth(title) > 296) gfx_SetTextScale(1, 1);
    printLine(title, 12);
    gfx_SetTextScale(1, 1);
    gfx_SetColor(UiLine);
    gfx_FillRectangle(12, 215, 296, 1);
    gfx_SetTextFGColor(UiMuted);
    gfx_SetTextBGColor(UiBackground);
    printLine(footer, 225);
    gfx_SetTextFGColor(UiInk);
}

// Pixel-based wrapping also handles long status messages and unbroken tokens.
static void printWrapped(const char *value, int y, int bottom, int step) {
    while (*value && y < bottom) {
        char row[49];
        size_t used = 0, word = 0;
        unsigned width = 0;
        while (value[used] && value[used] != '\n' && used < sizeof row - 1) {
            const unsigned next = gfx_GetCharWidth(value[used]);
            if (width + next > 292) break;
            width += next;
            row[used] = value[used];
            if (value[used++] == ' ') word = used;
        }
        if (value[used] && value[used] != '\n' && word) used = word;
        if (!used && *value != '\n') used = 1;
        memcpy(row, value, used);
        row[used] = '\0';
        printLine(row, y);
        value += used;
        if (*value == '\n') ++value;
        while (*value == ' ') ++value;
        y += step;
    }
}

static const char *const actionTitles[] = {
    "Ask a question", "Reply", "Take photo", "Last answer",
    "Connect Wi-Fi", "Wi-Fi & gateway", "Disconnect Wi-Fi"
};

static void drawStatus(void) {
    gfx_SetColor(UiBackground);
    gfx_FillRectangle(0, 45, 320, 22);
    gfx_SetColor(connected && !discardingReply ? UiSuccess : UiMuted);
    gfx_FillRectangle(12, 54, 5, 5);
    gfx_SetTextScale(1, 1);
    gfx_SetTextFGColor(UiMuted);
    gfx_SetTextBGColor(UiBackground);
    gfx_PrintStringXY(status, 24, 52);
}

static void drawMenuRow(uint8_t row, bool active, bool settings) {
    const int y = 72 + row * 28;
    const uint8_t bg = active ? UiAccent : UiBackground;
    gfx_SetColor(bg);
    gfx_FillRectangle(8, y, 304, 24);
    gfx_SetTextFGColor(active ? UiWhite : UiInk);
    gfx_SetTextBGColor(bg);
    gfx_PrintStringXY("", 18, y + 8);
    gfx_PrintChar('1' + row);
    gfx_PrintStringXY(!settings && row == 4 ? "Settings" :
                      actionTitles[settings ? row + 4 : row], 40, y + 8);
    if (active) gfx_PrintStringXY(">", 297, y + 8);
}

static void drawMenu(uint8_t selected, bool settings) {
    drawFrame(settings ? "Settings" : "CalculatorGPT",
              settings ? "1-3 select  ENTER open  CLEAR back" :
                         "1-5 select  ENTER open  CLEAR exit");
    drawStatus();
    for (uint8_t i = 0; i < (settings ? 3 : 5); ++i)
        drawMenuRow(i, i == selected, settings);
}

static char promptCharacter(uint8_t key, bool alpha) {
    static const char letters[] = {
        [sk_Math]='A', [sk_Apps]='B', [sk_Prgm]='C', [sk_Vars]='D',
        [sk_Recip]='E', [sk_Sin]='F', [sk_Cos]='G', [sk_Tan]='H', [sk_Power]='I',
        [sk_Square]='J', [sk_Comma]='K', [sk_LParen]='L', [sk_RParen]='M', [sk_Div]='N',
        [sk_Log]='O', [sk_7]='P', [sk_8]='Q', [sk_9]='R', [sk_Mul]='S',
        [sk_Ln]='T', [sk_4]='U', [sk_5]='V', [sk_6]='W', [sk_Sub]='X',
        [sk_Store]='Y', [sk_1]='Z', [sk_0]=' ', [sk_Chs]='?'
    };
    static const char numbers[] = {
        [sk_0]='0', [sk_1]='1', [sk_2]='2', [sk_3]='3', [sk_4]='4',
        [sk_5]='5', [sk_6]='6', [sk_7]='7', [sk_8]='8', [sk_9]='9',
        [sk_Add]='+', [sk_Sub]='-', [sk_Mul]='*', [sk_Div]='/', [sk_DecPnt]='.',
        [sk_Comma]=',', [sk_LParen]='(', [sk_RParen]=')', [sk_Power]='^',
        [sk_Chs]='-', [sk_GraphVar]='x', [sk_Store]='='
    };
    if (alpha) return key < sizeof letters ? letters[key] : 0;
    return key < sizeof numbers ? numbers[key] : 0;
}

static bool readPrompt(char *prompt, bool reply) {
    size_t length = 0;
    bool alpha = true;
    prompt[0] = '\0';
    while (connected) {
        drawFrame(reply ? "Reply" : "Ask a question", "ALPHA mode  DEL erase  ENTER send");
        gfx_SetTextFGColor(UiMuted);
        printLine(alpha ? "ABC input   CLEAR back" : "123 + math   CLEAR back", 54);
        gfx_SetColor(UiWhite);
        gfx_FillRectangle(8, 72, 304, 134);
        gfx_SetTextFGColor(UiInk);
        gfx_SetTextBGColor(UiWhite);
        // 36 characters fit even when every glyph is eight pixels wide.
        for (size_t i = 0; i <= length; i += 36) {
            char row[37];
            size_t count = length - i;
            if (count > 36) count = 36;
            memcpy(row, prompt + i, count);
            row[count] = '\0';
            gfx_PrintStringXY(row, 16, 80 + (i / 36) * 18);
            if (count < 36) gfx_PrintChar('_');
        }
        uint8_t key = 0;
        while (connected && !(key = os_GetCSC())) serviceUsb();
        if (key == sk_Clear) return false;
        if (key == sk_Enter && length) return true;
        if (key == sk_Alpha) alpha = !alpha;
        if (key == sk_Del && length) prompt[--length] = '\0';
        const char c = promptCharacter(key, alpha);
        if (c && length < PromptLimit) {
            prompt[length++] = c;
            prompt[length] = '\0';
        }
    }
    return false;
}

static void showResponse(bool canScroll) {
    for (;;) {
        const bool page = canScroll && strlen(response) == ResponseWidth * ResponseRows;
        drawFrame("Answer", page ? "UP/DOWN scroll   ENTER or CLEAR back" : "ENTER or CLEAR back");
        if (page) {
            gfx_SetTextScale(2, 2);
            for (int i = 0; i < ResponseRows; ++i) {
                char row[ResponseWidth + 1];
                memcpy(row, response + i * ResponseWidth, ResponseWidth);
                row[ResponseWidth] = '\0';
                printLine(row, 60 + i * 29);
            }
        } else {
            printWrapped(response, 64, 200, 18);
            if (strcmp(response, "AP STARTING...") == 0) {
                printLine("Join TI84AI on your phone or Mac.", 100);
                printLine("Open 192.168.4.1", 122);
                printLine("Set up Wi-Fi and your AI gateway.", 144);
            }
        }
        uint8_t key = 0;
        while (!(key = os_GetCSC())) serviceUsb();
        if (key == sk_Clear || key == sk_Enter) return;
        if (page && (key == sk_Up || key == sk_Down)) {
            if (exchange(key == sk_Up ? "7" : "6", 5) || !exchangeCancelled) continue;
            return;
        }
    }
}

enum { CameraTimeoutSeconds = 10, CameraStartupSeconds = 12, CameraCleanupSeconds = 12 };

typedef enum { HeaderPending, HeaderReady, HeaderError, HeaderInvalid } HeaderResult;

typedef struct {
    size_t sent, used, remaining;
    char line[48];
    bool overflow, hasLength;
} CameraTransfer;

static CameraTransfer frame;

typedef struct {
    clock_t started;
    unsigned limit;
    bool visible, expired;
    uint8_t key, previous, last;
} CameraSession;

static bool elapsed(clock_t start, unsigned seconds) {
    return clock() - start >= seconds * CLOCKS_PER_SEC;
}

// Advance the ASCII header without consuming any bytes of the binary payload.
static HeaderResult pollCameraHeader(void) {
    static const char request[] = "\nTI84_CAMERA_CAPTURE\n";
    static const char prefix[] = "TI84_CAMERA_JPEG ";
    if (frame.sent < sizeof request - 1) {
        int written = srl_Write(&serial, request + frame.sent, sizeof request - 1 - frame.sent);
        if (written < 0) return HeaderInvalid;
        frame.sent += written;
        return HeaderPending;
    }
    for (unsigned i = 0; i < sizeof frame.line; ++i) {
        char c;
        int count = srl_Read(&serial, &c, 1);
        if (count < 0) return HeaderInvalid;
        if (!count) break;
        if (c == '\r') continue;
        if (c != '\n') {
            if (frame.used < sizeof frame.line - 1) frame.line[frame.used++] = c;
            else frame.overflow = true;
            continue;
        }
        frame.line[frame.used] = 0;
        if (!frame.overflow && !strcmp(frame.line, "TI84_CAMERA_ERROR")) return HeaderError;
        if (!frame.overflow && !strncmp(frame.line, prefix, sizeof prefix - 1)) {
            unsigned long n = 0;
            for (const char *p = frame.line + sizeof prefix - 1; *p; ++p) {
                if (*p < '0' || *p > '9') return HeaderInvalid;
                n = n * 10 + (*p - '0');
                if (n > 2UL * 1024 * 1024) return HeaderInvalid;
            }
            if (n < 4) return HeaderInvalid;
            frame.hasLength = true;
            frame.remaining = (size_t)n;
            return HeaderReady;
        }
        frame.used = 0;
        frame.overflow = false;
    }
    return HeaderPending;
}

static void recoverCameraLink(void) {
    discardingCamera = false;
    if (!connected) return;
    usb_device_t dev = usb_RefDevice(serial.dev);
    connected = false;
    srl_Close(&serial);
    status = usb_ResetDevice(dev) == USB_SUCCESS ? "Reconnecting XIAO..." : "Reconnect XIAO USB";
    usb_UnrefDevice(dev);
}

// Finish the abandoned response while the menu is already visible. This keeps
// the next command aligned even if the keypress landed halfway through a JPEG.
static void serviceCameraCleanup(void) {
    if (!discardingCamera || !connected) return;
    if (elapsed(cleanupStarted, CameraCleanupSeconds)) { recoverCameraLink(); return; }
    if (!frame.hasLength) {
        HeaderResult header = pollCameraHeader();
        if (header == HeaderError) discardingCamera = false;
        if (header == HeaderInvalid) recoverCameraLink();
        if (header != HeaderReady) return;
    }
    uint8_t discard[128];
    int count = srl_Read(&serial, discard, frame.remaining < sizeof discard ? frame.remaining : sizeof discard);
    if (count < 0) { recoverCameraLink(); return; }
    frame.remaining -= count;
    if (!frame.remaining) discardingCamera = false;
}

static bool waitForCameraCleanup(void) {
    if (discardingCamera) drawFrame("Camera", "Finishing transfer...   CLEAR back");
    while (discardingCamera && connected) {
        serviceUsb();
        if (os_GetCSC() == sk_Clear) return false;
    }
    return connected;
}

static bool stopCamera(CameraSession *session) {
    serviceUsb();
    if (!connected) return true;
    session->expired = elapsed(session->started, session->limit);
    if (session->expired) return true;
    uint8_t key = os_GetCSC();
    if (key == sk_Clear || (session->visible && key == sk_Enter)) session->key = key;
    return session->key != 0;
}

static unsigned char readCamera(uint8_t *out, uint8_t wanted, uint8_t *actual, void *context) {
    CameraSession *session = context;
    size_t target = wanted < frame.remaining ? wanted : frame.remaining;
    *actual = 0;
    while (*actual < target) {
        if (stopCamera(session)) return PJPG_STREAM_READ_ERROR;
        int count = srl_Read(&serial, out + *actual, target - *actual);
        if (count < 0) return PJPG_STREAM_READ_ERROR;
        for (int i = 0; i < count; ++i) {
            session->previous = session->last;
            session->last = out[*actual + i];
        }
        *actual += count;
        frame.remaining -= count;
    }
    return 0;
}

static bool cameraPreview(void) {
    static struct { uint8_t width, height, pixels[ViewWidth * ViewHeight]; }
        sprite = {ViewWidth, ViewHeight, {0}};
    static uint16_t palette[256];
    for (int c = 0; c < 256; ++c) {
        int r = (c >> 5) * 255 / 7, g = ((c >> 2) & 7) * 255 / 7, b = (c & 3) * 85;
        palette[c] = gfx_RGBTo1555(r, g, b);
    }
    gfx_SetPalette(palette, sizeof palette, 0);
    gfx_FillScreen(0);
    gfx_SetTextScale(1, 1);
    gfx_SetTextFGColor(255);
    gfx_SetTextBGColor(0);
    gfx_PrintStringXY("Opening camera...", 102, 112);
    gfx_PrintStringXY("CLEAR cancel", 8, 227);
    CameraSession session = { .started = clock(), .limit = CameraStartupSeconds };
    bool pending = false;
    while (!stopCamera(&session)) {
        memset(&frame, 0, sizeof frame);
        pending = true;
        HeaderResult header;
        do {
            header = pollCameraHeader();
        } while (header == HeaderPending && !stopCamera(&session));
        if (header != HeaderReady) {
            if (header == HeaderError) pending = false;
            if (header == HeaderInvalid) { recoverCameraLink(); pending = false; }
            break;
        }
        session.previous = session.last = 0;
        if (!view_decode(sprite.pixels, readCamera, &session)) break;
        // picojpeg may finish decoding before it consumes the JPEG end marker.
        uint8_t discard[128], count;
        while (frame.remaining && !readCamera(discard, sizeof discard, &count, &session)) {}
        if (frame.remaining) break;
        pending = false;
        if (session.previous != 0xff || session.last != 0xd9 || stopCamera(&session)) break;
        gfx_SetDrawBuffer();
        gfx_ScaledSprite_NoClip((const gfx_sprite_t *)&sprite, 0, 0, 2, 2);
        // Compact key labels leave the center and lower edges of the frame clear.
        gfx_SetColor(0);
        gfx_FillRectangle(4, 222, 88, 15);
        gfx_FillRectangle(213, 222, 103, 15);
        gfx_PrintStringXY("CLEAR cancel", 8, 226);
        gfx_PrintStringXY("ENTER capture", 217, 226);
        gfx_SwapDraw();
        if (!session.visible) {
            gfx_Wait();
            session.visible = true;
            session.started = clock();
            session.limit = CameraTimeoutSeconds;
        }
    }
    if (pending && connected && frame.sent && (!frame.hasLength || frame.remaining)) {
        discardingCamera = true;
        cleanupStarted = clock();
    }
    gfx_Wait();
    gfx_SetDrawScreen();
    gfx_SetDefaultPalette(gfx_8bpp);
    setUiPalette();
    if (session.key == sk_Clear || (session.visible && session.expired)) return false;
    if (session.key == sk_Enter && connected) return true;
    strcpy(response, connected ? "Camera frame unavailable. Try again." : "XIAO disconnected.");
    showResponse(false);
    return false;
}

static bool openMenu(void) {
    static const uint8_t keys[] = {sk_5, sk_2, sk_4, sk_6, sk_Enter};
    uint8_t matched = 0;
    drawFrame("CalculatorGPT", "CLEAR exit");
    printLine("Enter 5246, then press ENTER.", 80);
    printLine("Camera, questions and answers.", 104);
    for (;;) {
        uint8_t key = os_GetCSC();
        if (!key) continue;
        if (key == sk_Clear) return false;
        if (key == keys[matched]) {
            if (++matched == sizeof keys) return true;
        } else {
            matched = key == keys[0] ? 1 : 0;
        }
    }
}

static void runSelection(uint8_t selected) {
    static const char *const commands[] = {"ASK", "REPLY", "5", "9", "1", "3", "2"};
    char command[PromptLimit + 8];
    if (!connected) {
        strcpy(response, "Connect XIAO with a USB OTG data cable, then try again.");
        showResponse(false);
        return;
    }
    if (discardingReply) {
        strcpy(response, "Earlier request is still finishing. Please try again shortly.");
        showResponse(false);
        return;
    }
    if (!waitForCameraCleanup()) return;
    if (needsHandshake) {
        drawFrame("Connecting", "CLEAR back");
        printLine("Checking XIAO...", 84);
        if (!exchange("PING", 8)) {
            if (!exchangeCancelled) showResponse(false);
            return;
        }
    }
    if (selected == 2 && (!cameraPreview() || !waitForCameraCleanup())) return;
    if (selected < 2) {
        char prompt[PromptLimit + 1];
        if (!readPrompt(prompt, selected == 1)) return;
        strcpy(command, commands[selected]);
        strcat(command, " ");
        strcat(command, prompt);
    } else {
        strcpy(command, commands[selected]);
    }
    drawFrame(actionTitles[selected], "CLEAR back");
    printLine(selected == 2 ? "Sending photo to AI..." : "Waiting for XIAO...", 84);
    if (exchange(command, selected < 3 ? 210 : 8) && selected == 4) {
        const clock_t start = clock();
        while (strcmp(response, "READY") == 0 &&
               (unsigned long)(clock() - start) < 52 * CLOCKS_PER_SEC) {
            const clock_t pollAt = clock();
            while (connected && (unsigned long)(clock() - pollAt) < CLOCKS_PER_SEC / 2) {
                serviceUsb();
                if (os_GetCSC() == sk_Clear) return;
            }
            if (!exchange("POLL", 5)) break;
        }
        if (strcmp(response, "READY") == 0) strcpy(response, "Wi-Fi connection timed out");
    }
    if (exchangeCancelled) return;
    showResponse(selected < 4);
}

int main(void) {
    gfx_Begin();
    setUiPalette();
    if (!openMenu()) { gfx_End(); return 0; }
    if (usb_Init(usbEvent, NULL, NULL, USB_DEFAULT_INIT_FLAGS) != USB_SUCCESS) {
        strcpy(response, "Could not initialize calculator USB.");
        showResponse(false);
        usb_Cleanup();
        gfx_End();
        return 1;
    }
    uint8_t selected = 0;
    bool settings = false;
    drawMenu(selected, settings);
    const char *lastStatus = status;
    for (;;) {
        serviceUsb();
        const uint8_t key = os_GetCSC();
        const uint8_t previous = selected, count = settings ? 3 : 5;
        if (key == sk_Clear) {
            if (!settings) break;
            settings = false;
            selected = 4;
            drawMenu(selected, settings);
        }
        if (key == sk_Up) selected = (selected + count - 1) % count;
        if (key == sk_Down) selected = (selected + 1) % count;
        static const uint8_t numberKeys[] = {sk_1, sk_2, sk_3, sk_4, sk_5};
        bool activate = key == sk_Enter;
        for (uint8_t i = 0; i < count; ++i) {
            if (key == numberKeys[i]) { selected = i; activate = true; break; }
        }
        if (activate) {
            if (!settings && selected == 4) { settings = true; selected = 0; }
            else runSelection(settings ? selected + 4 : selected);
            drawMenu(selected, settings);
        } else if (selected != previous && key != sk_Clear) {
            // Navigation touches only two rows, not the full 320x240 display.
            drawMenuRow(previous, false, settings);
            drawMenuRow(selected, true, settings);
        }
        if (status != lastStatus) drawStatus();
        lastStatus = status;
    }
    if (connected) srl_Close(&serial);
    usb_Cleanup();
    gfx_End();
    return 0;
}
