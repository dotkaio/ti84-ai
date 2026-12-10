#include <graphx.h>
#include "viewfinder.h"
#include <srldrvce.h>
#include <tice.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

enum { PromptLimit = 240, ResponseWidth = 16, ResponseRows = 5 };
static srl_device_t serial;
static usb_device_t pendingDevice;
static uint8_t serialBuffer[512];
static bool connected, discardingCamera;
static clock_t cleanupStarted;
static void serviceCameraCleanup(void);
static char response[ResponseWidth * ResponseRows + 1];
static const char *status = "Connect XIAO with a USB OTG cable";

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
            srl_Close(&serial);
            status = "USB disconnected";
        }
    }
    return USB_SUCCESS;
}

static void serviceUsb(void) {
    usb_HandleEvents();
    serviceCameraCleanup();
    if (!pendingDevice) return;
    usb_device_t device = pendingDevice;
    pendingDevice = NULL;
    usb_RefDevice(device);
    if (srl_Open(&serial, device, serialBuffer, sizeof serialBuffer, SRL_INTERFACE_ANY, 115200) == SRL_SUCCESS) {
        connected = true;
        // Native Arduino USB CDC requires DTR asserted before sending data.
        const usb_control_setup_t lineState = {0x21, 0x22, 3, 0, 0};
        if (usb_DefaultControlTransfer(device, &lineState, NULL, 3, NULL) != USB_SUCCESS) {
            if (connected) srl_Close(&serial);
            connected = false;
        }
    }
    usb_UnrefDevice(device);
    status = connected ? "XIAO connected over USB" : "Could not open XIAO USB";
}

static bool exchange(const char *command, unsigned seconds) {
    char request[PromptLimit + 16];
    char line[sizeof response + 7];
    static const char prefix[] = "TIAI/1 ";
    const int length = snprintf(request, sizeof request, "\nTIAI %s\n", command);
    size_t sent = 0, used = 0;
    bool overflow = false;
    response[0] = '\0';
    const clock_t start = clock();
    while (connected && (unsigned long)(clock() - start) < seconds * CLOCKS_PER_SEC) {
        serviceUsb();
        if (!connected) break;
        if (sent < (size_t)length) {
            int written = srl_Write(&serial, request + sent, (size_t)length - sent);
            if (written < 0) break;
            sent += written;
        }
        char chunk[64];
        int count = srl_Read(&serial, chunk, sizeof chunk);
        if (count < 0) break;
        for (int i = 0; i < count; ++i) {
            if (chunk[i] == '\n') {
                line[used] = '\0';
                if (!overflow && strncmp(line, prefix, sizeof prefix - 1) == 0) {
                    strcpy(response, line + sizeof prefix - 1);
                    return true;
                }
                used = 0;
                overflow = false;
            } else if (used < sizeof line - 1) {
                line[used++] = chunk[i];
            } else {
                overflow = true;
            }
        }
    }
    strcpy(response, connected ? "USB response timed out" : "USB disconnected");
    return false;
}

static void printLine(const char *value, int y) {
    gfx_PrintStringXY(value, 12, y);
}

static void drawFrame(const char *title, const char *footer) {
    gfx_FillScreen(255);
    gfx_SetTextFGColor(0);
    gfx_SetTextBGColor(255);
    gfx_SetTextScale(2, 2);
    printLine(title, 12);
    gfx_SetTextScale(1, 1);
    printLine(footer, 222);
}

static const char *const menu[] = {
    "Ask a question", "Reply", "Take Picture", "Previous answer",
    "Connect Wi-Fi", "Configure Wi-Fi and Gateway", "Disconnect Wi-Fi"
};
static const uint8_t menuCount = sizeof menu / sizeof menu[0];

static void drawMenu(uint8_t selected) {
    drawFrame("TI-84 AI", "UP/DOWN  ENTER select  CLEAR exit");
    printLine(status, 42);
    for (uint8_t i = 0; i < menuCount; ++i) {
        const int y = 62 + i * 21;
        const bool active = i == selected;
        if (active) {
            gfx_SetColor(0);
            gfx_FillRectangle(8, y, 304, 19);
        }
        gfx_SetTextFGColor(active ? 255 : 0);
        gfx_SetTextBGColor(active ? 0 : 255);
        gfx_PrintStringXY(menu[i], 16, y + 5);
    }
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
        drawFrame(reply ? "Reply" : "Ask a question", "ALPHA mode  DEL erase  ENTER send  CLEAR back");
        printLine(alpha ? "ABC (use the green key labels)" : "123 and math operators", 42);
        for (size_t i = 0; i < length; i += 40) {
            char row[41];
            snprintf(row, sizeof row, "%.40s", prompt + i);
            printLine(row, 68 + (i / 40) * 18);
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
        drawFrame("Result", page ? "UP/DOWN scroll   CLEAR or ENTER back" : "CLEAR or ENTER back");
        if (page) {
            gfx_SetTextScale(2, 2);
            for (int i = 0; i < ResponseRows; ++i) {
                char row[ResponseWidth + 1];
                snprintf(row, sizeof row, "%.16s", response + i * ResponseWidth);
                printLine(row, 50 + i * 29);
            }
        } else {
            printLine(response, 56);
            if (strcmp(response, "AP STARTING...") == 0) {
                printLine("Join TI84AI from your phone or Mac.", 78);
                printLine("Open 192.168.4.1 to configure Wi-Fi and Gateway.", 96);
            }
        }
        uint8_t key = 0;
        while (!(key = os_GetCSC())) serviceUsb();
        if (key == sk_Clear || key == sk_Enter) return;
        if (page && (key == sk_Up || key == sk_Down)) exchange(key == sk_Up ? "7" : "6", 5);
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
    if (session.key == sk_Clear || (session.visible && session.expired)) return false;
    if (session.key == sk_Enter && connected) return true;
    strcpy(response, connected ? "Camera frame unavailable. Try again." : "XIAO disconnected.");
    showResponse(false);
    return false;
}

static bool openMenu(void) {
    static const uint8_t keys[] = {sk_5, sk_2, sk_4, sk_6, sk_Enter};
    uint8_t matched = 0;
    drawFrame("TI-84 AI", "CLEAR exit");
    printLine("Press 5246 then ENTER to open the AI menu.", 70);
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
        strcpy(response, "Connect XIAO over USB first.");
        showResponse(false);
        return;
    }
    if (!waitForCameraCleanup()) return;
    if (selected == 2 && (!cameraPreview() || !waitForCameraCleanup())) return;
    if (selected < 2) {
        char prompt[PromptLimit + 1];
        if (!readPrompt(prompt, selected == 1)) return;
        snprintf(command, sizeof command, "%s %s", commands[selected], prompt);
    } else {
        strcpy(command, commands[selected]);
    }
    drawFrame(menu[selected], "Waiting for XIAO...");
    if (exchange(command, selected < 3 ? 210 : 8) && selected == 4) {
        const clock_t start = clock();
        while (strcmp(response, "READY") == 0 &&
               (unsigned long)(clock() - start) < 52 * CLOCKS_PER_SEC) {
            const clock_t pollAt = clock();
            while (connected && (unsigned long)(clock() - pollAt) < CLOCKS_PER_SEC / 2) serviceUsb();
            if (!exchange("POLL", 5)) break;
        }
        if (strcmp(response, "READY") == 0) strcpy(response, "Wi-Fi connection timed out");
    }
    showResponse(selected < 4);
}

int main(void) {
    gfx_Begin();
    if (!openMenu()) { gfx_End(); return 0; }
    if (usb_Init(usbEvent, NULL, NULL, USB_DEFAULT_INIT_FLAGS) != USB_SUCCESS) {
        strcpy(response, "Could not initialize calculator USB.");
        showResponse(false);
        usb_Cleanup();
        gfx_End();
        return 1;
    }
    uint8_t selected = 0;
    const char *lastStatus = NULL;
    for (;;) {
        serviceUsb();
        const uint8_t key = os_GetCSC();
        if (key == sk_Clear) break;
        if (key == sk_Up) selected = (selected + menuCount - 1) % menuCount;
        if (key == sk_Down) selected = (selected + 1) % menuCount;
        if (key == sk_Enter) runSelection(selected);
        if (key || status != lastStatus) drawMenu(selected);
        lastStatus = status;
    }
    if (connected) srl_Close(&serial);
    usb_Cleanup();
    gfx_End();
    return 0;
}
