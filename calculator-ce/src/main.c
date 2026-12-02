#include <graphx.h>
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
static bool connected;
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
            srl_Close(&serial);
            status = "USB disconnected";
        }
    }
    return USB_SUCCESS;
}

static void serviceUsb(void) {
    usb_HandleEvents();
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
    status = connected ? "USB attached. Select Connect Wi-Fi." : "Could not open XIAO USB";
}

static bool exchange(const char *command, unsigned seconds) {
    char request[PromptLimit + 16];
    char line[sizeof response + 7];
    static const char prefix[] = "TIAI/1 ";
    const int length = snprintf(request, sizeof request, "TIAI %s\n", command);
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
    "Ask a question", "Reply", "Take photo", "Previous answer",
    "Connect Wi-Fi", "Configure Wi-Fi and Gateway", "Disconnect Wi-Fi"
};
static const uint8_t menuCount = sizeof menu / sizeof menu[0];

static void drawMenu(uint8_t selected) {
    drawFrame("TI-84 AI", "UP/DOWN  ENTER select  CLEAR exit");
    printLine(status, 42);
    for (uint8_t i = 0; i < menuCount; ++i) {
        if (i == selected) gfx_PrintStringXY(">", 12, 68 + i * 18);
        gfx_PrintStringXY(menu[i], 26, 68 + i * 18);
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

static void runSelection(uint8_t selected) {
    static const char *const commands[] = {"ASK", "REPLY", "5", "9", "1", "3", "2"};
    char command[PromptLimit + 8];
    if (!connected) {
        strcpy(response, "Connect XIAO over USB first.");
        showResponse(false);
        return;
    }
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
