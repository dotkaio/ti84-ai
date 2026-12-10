#include <graphx.h>
#include <srldrvce.h>
#include <tice.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include "protocol.h"

enum { ViewWidth = 160, ViewHeight = 120, HistoryPage = 5, NetworkLimit = 16 };
static srl_device_t serial;
static usb_device_t pendingDevice;
static uint8_t serialBuffer[512];
static bool connected, needsHandshake = true, discarding, exchangeCancelled;
static const char *status = "Connect XIAO with USB OTG";
static const char *notice;
static char message[192];
static clock_t cleanupStarted;
static uint16_t nextRequest;
static bool loading;
static clock_t loadingAt;
static uint8_t loadingStep;
static void serviceCleanup(void);
static void animateLoading(void);

static struct {
    char request[256], line[CGPT_LINE_BYTES], kind[12], value[192];
    size_t length, sent, used, remaining, received, capacity;
    uint8_t *data;
    uint16_t id;
    bool overflow, binaryCurrent, done;
} wire;

static bool elapsed(clock_t start, unsigned seconds) {
    return (clock_t)(clock() - start) >= (clock_t)seconds * CLOCKS_PER_SEC;
}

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
            discarding = false;
            needsHandshake = true;
            wipe(wire.request, sizeof wire.request);
            srl_Close(&serial);
            status = "USB disconnected";
        }
    }
    return USB_SUCCESS;
}

static void recoverLink(void) {
    discarding = false;
    needsHandshake = true;
    wipe(wire.request, sizeof wire.request);
    if (!connected) return;
    usb_device_t device = usb_RefDevice(serial.dev);
    connected = false;
    srl_Close(&serial);
    status = usb_ResetDevice(device) == USB_SUCCESS ? "Reconnecting XIAO..." : "Reconnect XIAO USB";
    usb_UnrefDevice(device);
}

static void serviceUsb(void) {
    usb_HandleEvents();
    serviceCleanup();
    if (!pendingDevice) return;
    usb_device_t device = pendingDevice;
    pendingDevice = NULL;
    usb_RefDevice(device);
    if (srl_Open(&serial, device, serialBuffer, sizeof serialBuffer, SRL_INTERFACE_ANY, 115200) == SRL_SUCCESS) {
        connected = true;
        needsHandshake = true;
        const usb_control_setup_t lineState = {0x21, 0x22, 3, 0, 0};
        if (usb_DefaultControlTransfer(device, &lineState, NULL, 3, NULL) != USB_SUCCESS) {
            if (connected) srl_Close(&serial);
            connected = false;
        }
    }
    usb_UnrefDevice(device);
    status = connected ? "USB connected" : "Could not open XIAO USB";
}

static bool beginRequest(const char *verb, const char *args, uint8_t *data, size_t capacity) {
    if (!connected || discarding) return false;
    memset(&wire, 0, sizeof wire);
    if (!++nextRequest) ++nextRequest;
    wire.id = nextRequest;
    strcpy(wire.request, "\nTIAI V2 ");
    char *p = numberText(wire.request + strlen(wire.request), wire.id);
    const size_t verbLength = strlen(verb), argsLength = args ? strlen(args) : 0;
    if ((size_t)(p - wire.request) + verbLength + argsLength + 4 > sizeof wire.request) return false;
    *p++ = ' ';
    memcpy(p, verb, verbLength); p += verbLength;
    if (argsLength) { *p++ = ' '; memcpy(p, args, argsLength); p += argsLength; }
    *p++ = '\n';
    wire.length = (size_t)(p - wire.request);
    wire.data = data;
    wire.capacity = capacity;
    return true;
}

/* Bounded work per call keeps keys responsive during each 19,200-byte frame.
 * Every stale binary response is drained by its declared length, never scanned
 * for newline bytes. IDs keep an old response from satisfying a later request. */
static int pollWire(void) {
    if (wire.done) return 1;
    if (wire.sent < wire.length) {
        int count = srl_Write(&serial, wire.request + wire.sent, wire.length - wire.sent);
        if (count < 0) return -1;
        wire.sent += (size_t)count;
        if (wire.sent < wire.length) return 0;
        wipe(wire.request, sizeof wire.request);
    }
    if (wire.remaining) {
        uint8_t discard[256];
        size_t wanted = wire.remaining < sizeof discard ? wire.remaining : sizeof discard;
        uint8_t *out = !discarding && wire.binaryCurrent && wire.data ?
                       wire.data + wire.received : discard;
        int count = srl_Read(&serial, out, wanted);
        if (count < 0) return -1;
        wire.remaining -= (size_t)count;
        if (wire.binaryCurrent) wire.received += (size_t)count;
        if (wire.remaining) return 0;
        if (wire.binaryCurrent) { wire.done = true; return 1; }
    }
    for (unsigned i = 0; i < 96; ++i) {
        char c;
        int count = srl_Read(&serial, &c, 1);
        if (count < 0) return -1;
        if (!count) break;
        if (c == '\r') continue;
        if (c != '\n') {
            if (wire.used + 1 < sizeof wire.line) wire.line[wire.used++] = c;
            else wire.overflow = true;
            continue;
        }
        wire.line[wire.used] = 0;
        if (wire.overflow && !strncmp(wire.line, "TIAI/2 ", 7)) return -1;
        ReplyHeader header;
        int parsed = wire.overflow ? 0 : parseHeader(wire.line, &header);
        wire.used = 0;
        wire.overflow = false;
        if (parsed < 0) return -1;
        if (!parsed) continue;
        const bool current = header.id == wire.id;
        if (current) {
            if (strlen(header.value) >= sizeof wire.value) return -1;
            strcpy(wire.kind, header.kind);
            strcpy(wire.value, header.value);
        }
        if (header.binary) {
            if (current && !discarding && (!wire.data || header.binary > wire.capacity)) return -1;
            wire.remaining = header.binary;
            wire.binaryCurrent = current;
            if (current) wire.received = 0;
            return 0;
        }
        if (current) { wire.done = true; return 1; }
    }
    return 0;
}

static void abandonRequest(void) {
    if (connected && wire.sent && !wire.done) {
        discarding = true;
        wire.data = NULL;
        cleanupStarted = clock();
        status = "Finishing USB transfer";
    }
}

static void serviceCleanup(void) {
    if (!discarding || !connected) return;
    if (elapsed(cleanupStarted, 12)) { recoverLink(); return; }
    int result = pollWire();
    if (result < 0) recoverLink();
    else if (result == 1) { discarding = false; status = "XIAO ready"; }
}

static bool waitForCleanup(void) {
    while (discarding && connected) {
        serviceUsb();
        animateLoading();
        if (os_GetCSC() == sk_Clear) { exchangeCancelled = true; return false; }
    }
    return connected;
}

static bool exchange(const char *verb, const char *args, uint8_t *data, size_t capacity, unsigned seconds) {
    exchangeCancelled = false;
    message[0] = 0;
    if (!beginRequest(verb, args, data, capacity)) {
        strcpy(message, connected ? "USB transfer is finishing. Try again shortly." : "Connect XIAO with a USB OTG data cable.");
        return false;
    }
    clock_t start = clock();
    while (connected && !elapsed(start, seconds)) {
        serviceUsb();
        if (!connected) break;
        int result = pollWire();
        if (result < 0) { recoverLink(); break; }
        if (result == 1) {
            status = "XIAO ready";
            if (!strcmp(wire.kind, "ERR")) {
                strcpy(message, wire.value);
                return false;
            }
            return true;
        }
        animateLoading();
        if (os_GetCSC() == sk_Clear) { exchangeCancelled = true; break; }
    }
    abandonRequest();
    strcpy(message, !connected ? "USB disconnected. Reconnect XIAO and try again." :
           !strcmp(verb, "HELLO") ? "Update the XIAO CE firmware, then reconnect USB." :
           "No reply from XIAO. Try again after the transfer finishes.");
    return false;
}

enum { UiBackground = 16, UiInk, UiMuted, UiLine, UiAccent, UiWhite, UiSuccess, UiHeader };

static void setUiPalette(void) {
    static const uint16_t colors[] = {
        gfx_RGBTo1555(245,247,250), gfx_RGBTo1555(22,35,49),
        gfx_RGBTo1555(78,94,110), gfx_RGBTo1555(214,223,230),
        gfx_RGBTo1555(0,96,128), gfx_RGBTo1555(255,255,255),
        gfx_RGBTo1555(16,132,84), gfx_RGBTo1555(16,38,56)
    };
    gfx_SetPalette(colors, sizeof colors, UiBackground);
    gfx_SetTextTransparentColor(254);
}

static void printLine(const char *text, int y) { gfx_PrintStringXY(text, 12, y); }

static void drawFrame(const char *title, const char *footer) {
    gfx_FillScreen(UiBackground);
    gfx_SetColor(UiHeader); gfx_FillRectangle(0,0,320,45);
    gfx_SetTextFGColor(UiWhite); gfx_SetTextBGColor(UiHeader);
    gfx_SetTextScale(2,2);
    if (gfx_GetStringWidth(title) > 296) gfx_SetTextScale(1,1);
    printLine(title,12);
    gfx_SetTextScale(1,1);
    gfx_SetColor(UiLine); gfx_FillRectangle(12,215,296,1);
    gfx_SetTextFGColor(UiMuted); gfx_SetTextBGColor(UiBackground);
    printLine(footer,225);
    gfx_SetTextFGColor(UiInk);
}

static const char *wrapRow(const char *text, char row[49]) {
    size_t used = 0, word = 0;
    unsigned width = 0;
    while (text[used] && text[used] != '\n' && used < 48) {
        unsigned next = gfx_GetCharWidth(text[used]);
        if (width + next > 292) break;
        width += next;
        if (text[used++] == ' ') word = used;
    }
    if (text[used] && text[used] != '\n' && word) used = word;
    if (!used && *text && *text != '\n') used = 1;
    memcpy(row, text, used); row[used] = 0;
    text += used;
    if (*text == '\n') ++text;
    else while (*text == ' ') ++text;
    return text;
}

static void printWrapped(const char *text, int y, int bottom) {
    while (*text && y < bottom) {
        char row[49];
        text = wrapRow(text,row);
        printLine(row,y);
        y += 18;
    }
}

static void printClipped(const char *text, int x, int y, unsigned width) {
    char row[65];
    unsigned used = 0, pixels = 0;
    while (text[used] && used < sizeof row - 1) {
        unsigned next = gfx_GetCharWidth(text[used]);
        if (pixels + next > width) break;
        row[used] = text[used]; pixels += next; ++used;
    }
    if (text[used] && used >= 3) { row[used-3]='.'; row[used-2]='.'; row[used-1]='.'; }
    row[used] = 0;
    gfx_PrintStringXY(row,x,y);
}

static void showMessage(const char *title, const char *text) {
    loading = false;
    drawFrame(title,"ENTER or CLEAR back");
    printWrapped(text,70,202);
    for (;;) {
        serviceUsb();
        uint8_t key = os_GetCSC();
        if (key == sk_Clear || key == sk_Enter) return;
    }
}

static void showFailure(void) {
    loading = false;
    if (!exchangeCancelled) showMessage("Could not finish", message[0] ? message : "Unexpected XIAO response. Reconnect and try again.");
}

static void loadingPhase(const char *phase) {
    gfx_SetColor(UiBackground); gfx_FillRectangle(12,82,296,76);
    gfx_SetTextFGColor(UiInk); gfx_SetTextBGColor(UiBackground);
    printWrapped(phase,88,150);
}

static void drawLoading(const char *title, const char *phase) {
    drawFrame(title,"CLEAR back");
    loading = true;
    loadingAt = clock();
    loadingStep = 0;
    loadingPhase(phase);
}

static void animateLoading(void) {
    if (!loading || (clock_t)(clock() - loadingAt) < CLOCKS_PER_SEC / 8) return;
    loadingAt = clock();
    gfx_SetColor(UiLine); gfx_FillRectangle(12,178,296,4);
    gfx_SetColor(UiAccent); gfx_FillRectangle(12 + loadingStep * 17,178,24,4);
    loadingStep = (loadingStep + 1) % 17;
}

static bool pauseResponsive(unsigned milliseconds) {
    clock_t start = clock();
    while (connected && (clock_t)(clock() - start) < (clock_t)milliseconds * CLOCKS_PER_SEC / 1000) {
        serviceUsb(); animateLoading();
        if (os_GetCSC() == sk_Clear) { exchangeCancelled = true; return false; }
    }
    return connected;
}

static void drawStatus(void) {
    gfx_SetColor(UiBackground); gfx_FillRectangle(0,45,320,22);
    gfx_SetColor(connected && !discarding ? UiSuccess : UiMuted);
    gfx_FillRectangle(12,54,5,5);
    gfx_SetTextScale(1,1); gfx_SetTextFGColor(UiMuted); gfx_SetTextBGColor(UiBackground);
    printClipped(notice ? notice : status,24,52,284);
}

static const char *const actionTitles[] = {"Scan question","History","WiFi"};
static const char *const actionHints[] = {"Frame, capture and solve","Reopen your saved chats","Choose a network and connect"};

static void drawMenuRow(uint8_t row, bool active) {
    int y = 74 + row * 43;
    uint8_t bg = active ? UiAccent : UiBackground;
    gfx_SetColor(bg); gfx_FillRectangle(8,y,304,38);
    gfx_SetTextFGColor(active ? UiWhite : UiInk); gfx_SetTextBGColor(bg);
    gfx_PrintStringXY("",18,y+8); gfx_PrintChar('1'+row);
    gfx_PrintStringXY(actionTitles[row],40,y+7);
    gfx_SetTextFGColor(active ? UiWhite : UiMuted);
    gfx_PrintStringXY(actionHints[row],40,y+23);
    if (active) gfx_PrintStringXY(">",297,y+8);
}

static void drawMenu(uint8_t selected) {
    loading = false;
    drawFrame("CalculatorGPT","1-3 open  UP/DOWN move  CLEAR exit");
    drawStatus();
    for (uint8_t i=0;i<3;++i) drawMenuRow(i,i==selected);
}

static bool ready(void) {
    notice = NULL;
    exchangeCancelled = false;
    if (!connected) {
        showMessage("Connect XIAO","Connect XIAO with a USB OTG data cable, then try again.");
        return false;
    }
    if (discarding) {
        drawLoading("Connecting","Finishing the previous USB transfer...");
        if (!waitForCleanup()) { loading=false; return false; }
    }
    if (needsHandshake) {
        drawLoading("Connecting","Checking XIAO...");
        if (!exchange("HELLO",NULL,NULL,0,8)) { showFailure(); return false; }
        if (strcmp(wire.kind,"OK") || strcmp(wire.value,"CGPT2")) {
            showMessage("Update XIAO","Use the matching CalculatorGPT CE firmware, then reconnect USB.");
            return false;
        }
        needsHandshake = false;
    }
    loading = false;
    return true;
}

/* Preview pixels are prepared on XIAO. The CE receives one fixed RGB332 frame
 * at a time, so no JPEG decoder or full-resolution image is needed here. */
static bool cameraPreview(void) {
    static struct { uint8_t width,height,pixels[CGPT_FRAME_BYTES]; }
        sprite = {ViewWidth,ViewHeight,{0}};
    static uint16_t palette[256];
    for (unsigned c=0;c<256;++c) {
        unsigned red=(c>>5)*255/7, green=((c>>2)&7)*255/7, blue=(c&3)*85;
        palette[c]=gfx_RGBTo1555(red,green,blue);
    }
    loading=false;
    gfx_SetPalette(palette,sizeof palette,0);
    gfx_FillScreen(0);
    gfx_SetTextScale(1,1); gfx_SetTextFGColor(255); gfx_SetTextBGColor(0);
    gfx_PrintStringXY("Opening camera...",102,112);
    gfx_PrintStringXY("CLEAR cancel",8,227);
    clock_t started=clock();
    bool visible=false, stopped=false, capture=false, failed=false;
    unsigned limit=12;
    while (connected && !stopped) {
        if (!beginRequest("PREVIEW",NULL,sprite.pixels,sizeof sprite.pixels)) { failed=true; break; }
        for (;;) {
            serviceUsb();
            if (!connected) { stopped=true; failed=true; break; }
            if (elapsed(started,limit)) { failed=!visible; stopped=true; break; }
            uint8_t key=os_GetCSC();
            if (key==sk_Clear || (visible && key==sk_Enter)) {
                capture=key==sk_Enter; stopped=true; break;
            }
            int result=pollWire();
            if (result<0) { recoverLink(); stopped=true; failed=true; break; }
            if (!result) continue;
            if (strcmp(wire.kind,"FRAME") || wire.received!=CGPT_FRAME_BYTES) {
                if (!strcmp(wire.kind,"ERR")) strcpy(message,wire.value);
                stopped=true; failed=true; break;
            }
            gfx_SetDrawBuffer();
            gfx_ScaledSprite_NoClip((const gfx_sprite_t *)&sprite,0,0,2,2);
            gfx_SetColor(0);
            gfx_FillRectangle(4,222,88,15); gfx_FillRectangle(213,222,103,15);
            gfx_PrintStringXY("CLEAR cancel",8,226);
            gfx_PrintStringXY("ENTER capture",217,226);
            gfx_SwapDraw();
            if (!visible) {
                gfx_Wait();
                visible=true;
                started=clock();
                limit=10;
            }
            break;
        }
    }
    abandonRequest();
    gfx_Wait(); gfx_SetDrawScreen();
    gfx_SetDefaultPalette(gfx_8bpp); setUiPalette();
    if (capture && connected) return true;
    if (failed || (!visible && !stopped)) {
        showMessage("Camera unavailable",message[0] ? message :
                    connected ? "No camera frame arrived. Check the camera and try again." : "XIAO disconnected.");
    }
    return false;
}

static char document[CGPT_DOC_BYTES];
static char *documentFields[4];

static uint16_t previousRow(const char *text, uint16_t offset) {
    const char *p=text;
    uint16_t previous=0;
    while ((size_t)(p-text)<offset && *p) {
        previous=(uint16_t)(p-text);
        char row[49];
        p=wrapRow(p,row);
    }
    return previous;
}

static bool drawDocument(uint8_t section, uint16_t offset, bool saved) {
    static const char *const titles[]={"Answer","Problem","Steps"};
    static const uint8_t fields[]={2,1,3};
    drawFrame("Solution","L/R tabs  UP/DOWN scroll  CLEAR back");
    gfx_SetTextFGColor(UiMuted);
    printClipped(documentFields[0],12,53,saved ? 296 : 218);
    if (!saved) gfx_PrintStringXY("Not saved",243,53);
    for (uint8_t i=0;i<3;++i) {
        uint8_t bg=i==section ? UiAccent : UiLine;
        gfx_SetColor(bg); gfx_FillRectangle(12+i*100,73,96,21);
        gfx_SetTextFGColor(i==section ? UiWhite : UiInk); gfx_SetTextBGColor(bg);
        gfx_PrintStringXY(titles[i],26+i*100,80);
    }
    gfx_SetTextFGColor(UiInk); gfx_SetTextBGColor(UiBackground);
    const char *text=documentFields[fields[section]]+offset;
    if (!*text) printLine("No details provided.",110);
    for (uint8_t rowNumber=0;rowNumber<7 && *text;++rowNumber) {
        char row[49];
        text=wrapRow(text,row);
        printLine(row,106+rowNumber*15);
    }
    if (*text) {
        gfx_SetTextFGColor(UiAccent);
        gfx_PrintStringXY("v",302,202);
    }
    return *text!=0;
}

static void showDocument(bool saved) {
    static const uint8_t fields[]={2,1,3};
    uint8_t section=0;
    uint16_t offsets[3]={0,0,0};
    loading=false;
    bool more=drawDocument(section,offsets[section],saved);
    for (;;) {
        serviceUsb();
        uint8_t key=os_GetCSC();
        if (key==sk_Clear || key==sk_Enter) return;
        bool redraw=false;
        if (key==sk_Left || key==sk_Right) {
            section=(section+(key==sk_Left ? 2 : 1))%3;
            redraw=true;
        } else if (key==sk_Up && offsets[section]) {
            offsets[section]=previousRow(documentFields[fields[section]],offsets[section]);
            redraw=true;
        } else if (key==sk_Down && more) {
            char row[49];
            const char *text=documentFields[fields[section]];
            offsets[section]=(uint16_t)(wrapRow(text+offsets[section],row)-text);
            redraw=true;
        }
        if (redraw) more=drawDocument(section,offsets[section],saved);
    }
}

static bool openChat(uint32_t id) {
    char argument[11]; numberText(argument,id);
    drawLoading("Opening chat","Loading the saved solution...");
    if (!exchange("HOPEN",argument,(uint8_t *)document,sizeof document,8)) {
        showFailure(); return false;
    }
    if (strcmp(wire.kind,"DOC") || !parseDocument(document,wire.received,documentFields)) {
        showMessage("Could not open chat","The response format was incomplete. Try opening the chat again.");
        return false;
    }
    showDocument(id!=0);
    return true;
}

static void scanQuestion(void) {
    message[0]=0;
    if (!cameraPreview()) return;
    drawLoading("Scan question","Capturing your question...");
    if (!waitForCleanup()) { loading=false; return; }
    if (!exchange("SCAN",NULL,NULL,0,8)) {
        if (exchangeCancelled) notice="Scan may finish - check History";
        showFailure(); return;
    }
    uint32_t job;
    if (strcmp(wire.kind,"JOB") || !numberOnly(wire.value,UINT32_MAX,&job)) {
        showFailure(); return;
    }
    char argument[11]; numberText(argument,job);
    clock_t started=clock();
    const char *phase=NULL;
    while (connected && !elapsed(started,210)) {
        if (!pauseResponsive(250)) { notice="Scan continues - check History"; loading=false; return; }
        if (!exchange("JOB_STATUS",argument,NULL,0,8)) {
            if (exchangeCancelled) notice="Scan continues - check History";
            showFailure(); return;
        }
        if (!strcmp(wire.kind,"DONE")) {
            uint32_t chat;
            if (!numberOnly(wire.value,UINT32_MAX,&chat)) { showFailure(); return; }
            openChat(chat);
            return;
        }
        if (!strcmp(wire.kind,"RETAKE")) {
            showMessage("Scan again",wire.value[0] ? wire.value :
                        "The question was not clear enough. Move closer and keep the page in focus.");
            return;
        }
        if (strcmp(wire.kind,"BUSY")) { showFailure(); return; }
        const char *next=!strcmp(wire.value,"CAPTURE") ? "Capturing your question..." :
                         !strcmp(wire.value,"SAVE") ? "Saving your solution to History..." :
                         "Analyzing your question...";
        if (phase!=next) { loadingPhase(next); phase=next; }
    }
    showMessage("Still processing","The scan may still finish on XIAO. Check History shortly.");
}

typedef struct { uint32_t id; char title[65]; } HistoryItem;
static HistoryItem historyItems[HistoryPage];

static void drawListRow(uint8_t row, const char *title, const char *detail, bool selected) {
    int y=72+row*28;
    uint8_t bg=selected ? UiAccent : UiBackground;
    gfx_SetColor(bg); gfx_FillRectangle(8,y,304,25);
    gfx_SetTextFGColor(selected ? UiWhite : UiInk); gfx_SetTextBGColor(bg);
    printClipped(title,16,y+8,detail ? 212 : 280);
    if (detail) printClipped(detail,236,y+8,64);
}

static bool loadHistory(uint16_t start, uint8_t count) {
    drawLoading("History","Loading chat titles...");
    for (uint8_t i=0;i<count;++i) {
        char argument[11]; numberText(argument,start+i);
        if (!exchange("HLIST",argument,NULL,0,8)) { showFailure(); return false; }
        const char *p=wire.value;
        if (strcmp(wire.kind,"CHAT") || !parseNumber(&p,UINT32_MAX,&historyItems[i].id) ||
            !historyItems[i].id || *p++!=' ' ||
            !decodeHex(p,historyItems[i].title,sizeof historyItems[i].title)) {
            showFailure(); return false;
        }
    }
    loading=false;
    return true;
}

static void drawHistory(uint16_t start, uint16_t total, uint8_t count, uint8_t selected) {
    drawFrame("History","UP/DOWN move  ENTER open  CLEAR back");
    gfx_SetTextFGColor(UiMuted);
    char label[36], *p=numberText(label,start+selected+1);
    strcpy(p," of "); p+=4; p=numberText(p,total);
    strcpy(p," saved chats");
    printLine(label,53);
    for (uint8_t i=0;i<count;++i) drawListRow(i,historyItems[i].title,NULL,i==selected);
}

static void showHistory(void) {
    drawLoading("History","Reading saved chats...");
    if (!exchange("HCOUNT",NULL,NULL,0,8)) { showFailure(); return; }
    uint32_t total32;
    if (strcmp(wire.kind,"COUNT") || !numberOnly(wire.value,1000,&total32)) { showFailure(); return; }
    if (!total32) { showMessage("History","No saved chats yet. Scan a question to start."); return; }
    uint16_t total=(uint16_t)total32,start=0;
    uint8_t selected=0,count=total<HistoryPage ? (uint8_t)total : HistoryPage;
    if (!loadHistory(start,count)) return;
    drawHistory(start,total,count,selected);
    for (;;) {
        serviceUsb();
        uint8_t key=os_GetCSC();
        if (key==sk_Clear) return;
        if (key==sk_Enter) {
            if (!connected) { showMessage("Connect XIAO","Saved chats are stored on XIAO. Reconnect it to open this chat."); return; }
            if (!openChat(historyItems[selected].id) && exchangeCancelled) return;
            drawHistory(start,total,count,selected);
        } else if (key==sk_Up || key==sk_Down) {
            uint8_t previous=selected;
            bool page=false;
            if (key==sk_Up) {
                if (selected) --selected;
                else if (start) { start-=HistoryPage; selected=HistoryPage-1; page=true; }
            } else if (selected+1<count) ++selected;
            else if (start+count<total) { start+=count; selected=0; page=true; }
            if (page) {
                count=total-start<HistoryPage ? (uint8_t)(total-start) : HistoryPage;
                if (!loadHistory(start,count)) return;
                drawHistory(start,total,count,selected);
            } else if (selected!=previous) {
                drawListRow(previous,historyItems[previous].title,NULL,false);
                drawListRow(selected,historyItems[selected].title,NULL,true);
                gfx_SetColor(UiBackground); gfx_FillRectangle(12,48,296,16);
                gfx_SetTextFGColor(UiMuted); gfx_SetTextBGColor(UiBackground);
                char label[36],*p=numberText(label,start+selected+1);
                strcpy(p," of ");p+=4;p=numberText(p,total);strcpy(p," saved chats");
                printLine(label,53);
            }
        }
    }
}

typedef struct { char ssid[33]; int8_t rssi; uint8_t auth; } Network;
static Network networks[NetworkLimit];

static char passwordCharacter(uint8_t key, uint8_t mode) {
    static const char letters[]={
        [sk_Math]='A',[sk_Apps]='B',[sk_Prgm]='C',[sk_Vars]='D',
        [sk_Recip]='E',[sk_Sin]='F',[sk_Cos]='G',[sk_Tan]='H',[sk_Power]='I',
        [sk_Square]='J',[sk_Comma]='K',[sk_LParen]='L',[sk_RParen]='M',[sk_Div]='N',
        [sk_Log]='O',[sk_7]='P',[sk_8]='Q',[sk_9]='R',[sk_Mul]='S',
        [sk_Ln]='T',[sk_4]='U',[sk_5]='V',[sk_6]='W',[sk_Sub]='X',
        [sk_Store]='Y',[sk_1]='Z',[sk_0]=' ',[sk_Chs]='?'
    };
    static const char numbers[]={
        [sk_0]='0',[sk_1]='1',[sk_2]='2',[sk_3]='3',[sk_4]='4',
        [sk_5]='5',[sk_6]='6',[sk_7]='7',[sk_8]='8',[sk_9]='9',
        [sk_Add]='+',[sk_Sub]='-',[sk_Mul]='*',[sk_Div]='/',[sk_DecPnt]='.',
        [sk_Comma]=',',[sk_LParen]='(',[sk_RParen]=')',[sk_Power]='^',
        [sk_Chs]='-',[sk_Store]='='
    };
    if (mode==2) return key<sizeof numbers ? numbers[key] : 0;
    char c=key<sizeof letters ? letters[key] : 0;
    return mode==0 && c>='A' && c<='Z' ? c+('a'-'A') : c;
}

static char pickSymbol(void) {
    static const char symbols[]=" !\"#$%&'()*+,-./:;<=>?@[\\]^_\x60{|}~";
    const uint8_t count=sizeof symbols-1;
    uint8_t selected=0;
    bool redraw=true;
    while (connected) {
        if (redraw) {
            drawFrame("Symbols","Arrows choose  ENTER use  CLEAR back");
            gfx_SetTextFGColor(UiMuted); printLine("First cell inserts a space.",53);
            for (uint8_t i=0;i<count;++i) {
                int x=16+(i%8)*36,y=78+(i/8)*25;
                uint8_t bg=i==selected ? UiAccent : UiWhite;
                gfx_SetColor(bg);gfx_FillRectangle(x,y,30,21);
                gfx_SetTextFGColor(i==selected ? UiWhite : UiInk);gfx_SetTextBGColor(bg);
                gfx_PrintStringXY("",x+11,y+7);gfx_PrintChar(symbols[i] ? symbols[i] : ' ');
            }
            redraw=false;
        }
        serviceUsb();
        uint8_t key=os_GetCSC(),previous=selected;
        if (key==sk_Clear) return 0;
        if (key==sk_Enter) return symbols[selected];
        if (key==sk_Left) selected=(selected+count-1)%count;
        if (key==sk_Right) selected=(selected+1)%count;
        if (key==sk_Up) selected=selected>=8 ? selected-8 : selected;
        if (key==sk_Down && selected+8<count) selected+=8;
        redraw=selected!=previous;
    }
    return 0;
}

static void drawPassword(const char *ssid,const char *password,uint8_t mode,bool reveal,bool shortPassword) {
    drawFrame("WiFi password","ENTER connect  2nd show/hide");
    gfx_SetTextFGColor(UiMuted);printClipped(ssid,12,53,296);
    static const char *const modes[]={"abc lowercase","ABC uppercase","123 numbers"};
    printLine(modes[mode],79);
    gfx_SetColor(UiWhite);gfx_FillRectangle(8,100,304,48);
    gfx_SetTextFGColor(UiInk);gfx_SetTextBGColor(UiWhite);
    size_t length=strlen(password);
    for (unsigned rowNumber=0;rowNumber<2;++rowNumber) {
        char row[33];
        size_t offset=rowNumber*32,count=length>offset ? length-offset : 0;
        if (count>32) count=32;
        for (size_t i=0;i<count;++i) row[i]=reveal ? password[offset+i] : '*';
        row[count]=0;
        gfx_PrintStringXY(row,16,108+rowNumber*20);
        if (length>=offset && length<offset+32) gfx_PrintChar('_');
    }
    gfx_SetTextBGColor(UiBackground);gfx_SetTextFGColor(UiMuted);
    char label[32],*p=numberText(label,length);strcpy(p," / 63 characters");
    printLine(label,156);
    printLine("ALPHA mode    MODE symbols",178);
    printLine(shortPassword ? "Use at least 8 characters." : "DEL erase     CLEAR back",197);
}

static bool readPassword(const char *ssid,char password[64]) {
    uint8_t mode=0;
    size_t length=0;
    bool reveal=false,shortPassword=false,redraw=true;
    password[0]=0;
    loading=false;
    while (connected) {
        if (redraw) { drawPassword(ssid,password,mode,reveal,shortPassword);redraw=false; }
        serviceUsb();
        uint8_t key=os_GetCSC();
        if (!key) continue;
        if (key==sk_Clear) { wipe(password,64); return false; }
        if (key==sk_Enter) {
            if (length>=8) return true;
            shortPassword=true;redraw=true;continue;
        }
        if (key==sk_Alpha) { mode=(mode+1)%3;redraw=true;continue; }
        if (key==sk_2nd) { reveal=!reveal;redraw=true;continue; }
        if (key==sk_Del) {
            if (length) password[--length]=0;
            shortPassword=false;redraw=true;continue;
        }
        char c=key==sk_Mode ? pickSymbol() : passwordCharacter(key,mode);
        if (key==sk_Mode) redraw=true;
        if (c && length<63) {
            password[length++]=c;password[length]=0;
            shortPassword=false;redraw=true;
        }
    }
    wipe(password,64);
    return false;
}

static char *scanArgument(char *out,uint32_t generation,uint8_t index) {
    char *p=numberText(out,generation);
    *p++=' ';
    return numberText(p,index);
}

static bool readNetworks(uint32_t generation,uint8_t count) {
    for (uint8_t i=0;i<count;++i) {
        char argument[24];scanArgument(argument,generation,i);
        if (!exchange("WNET",argument,NULL,0,8)) { showFailure();return false; }
        const char *p=wire.value;
        uint32_t auth,rssi;
        if (strcmp(wire.kind,"NET") || !parseNumber(&p,2,&auth) || *p++!=' ') {
            showFailure();return false;
        }
        bool negative=*p=='-';
        if (negative) ++p;
        if (!parseNumber(&p,127,&rssi) || *p++!=' ' ||
            !decodeHex(p,networks[i].ssid,sizeof networks[i].ssid)) {
            showFailure();return false;
        }
        networks[i].auth=(uint8_t)auth;
        networks[i].rssi=(int8_t)(negative ? -(int)rssi : (int)rssi);
    }
    loading=false;
    return true;
}

static void networkDetail(const Network *network,char out[14]) {
    const char *strength=network->rssi>=-60 ? "+++" : network->rssi>=-75 ? "++" : "+";
    strcpy(out,network->auth==0 ? "Open " : network->auth==2 ? "EAP " : "Lock ");
    strcat(out,strength);
}

static void drawNetworks(uint8_t start,uint8_t count,uint8_t selected) {
    drawFrame("WiFi","UP/DOWN move  ENTER join  CLEAR back");
    gfx_SetTextFGColor(UiMuted);printLine("2nd rescans nearby networks",53);
    for (uint8_t i=0;i<HistoryPage && start+i<count;++i) {
        char detail[14];networkDetail(&networks[start+i],detail);
        drawListRow(i,networks[start+i].ssid,detail,start+i==selected);
    }
}

static void joinNetwork(uint32_t generation,uint8_t index) {
    const Network *network=&networks[index];
    if (network->auth==2) {
        showMessage("Advanced WiFi","This network needs enterprise or advanced authentication. Use the XIAO configuration portal.");
        return;
    }
    char password[64]={0};
    if (network->auth && !readPassword(network->ssid,password)) return;
    char argument[160];
    char *p=scanArgument(argument,generation,index);
    *p++=' ';encodeHex(password,p);
    wipe(password,sizeof password);
    drawLoading("Connecting WiFi","Authenticating with the selected network...");
    bool joined=exchange("WJOIN",argument,NULL,0,8);
    wipe(argument,sizeof argument);
    if (!joined) { showFailure();return; }
    if (strcmp(wire.kind,"BUSY")) { showFailure();return; }
    clock_t started=clock();
    while (connected && !elapsed(started,60)) {
        if (!pauseResponsive(400)) { status="WiFi connection in progress";loading=false;return; }
        if (!exchange("WSTATUS",NULL,NULL,0,8)) { showFailure();return; }
        if (!strcmp(wire.kind,"CONNECTED")) {
            char ssid[33];
            if (!decodeHex(wire.value,ssid,sizeof ssid)) { showFailure();return; }
            char success[96]="Connected to ";
            strcat(success,ssid);strcat(success,". The network is saved.");
            status="WiFi connected";
            showMessage("WiFi connected",success);
            return;
        }
        if (strcmp(wire.kind,"BUSY")) { showFailure();return; }
    }
    showMessage("WiFi","Connection is taking longer than expected. Check the password and signal, then try again.");
}

static void showWiFi(void) {
    for (;;) {
        drawLoading("WiFi","Looking for nearby networks...");
        if (!exchange("WSCAN",NULL,NULL,0,8)) { showFailure();return; }
        if (strcmp(wire.kind,"BUSY")) { showFailure();return; }
        clock_t started=clock();
        uint32_t generation=0,count32=0;
        bool found=false;
        while (connected && !elapsed(started,30)) {
            if (!pauseResponsive(250)) { loading=false;return; }
            if (!exchange("WSCAN_STATUS",NULL,NULL,0,8)) { showFailure();return; }
            if (!strcmp(wire.kind,"COUNT")) {
                const char *p=wire.value;
                if (!parseNumber(&p,UINT32_MAX,&generation) || *p++!=' ' ||
                    !numberOnly(p,NetworkLimit,&count32)) { showFailure();return; }
                found=true;break;
            }
            if (strcmp(wire.kind,"BUSY")) { showFailure();return; }
        }
        if (!found) { showMessage("WiFi","Network scan timed out. Reconnect XIAO and try again.");return; }
        if (!count32) { showMessage("WiFi","No visible networks found. Move closer to your router and try again.");return; }
        uint8_t count=(uint8_t)count32,selected=0,start=0;
        loadingPhase("Reading network names...");
        if (!readNetworks(generation,count)) return;
        drawNetworks(start,count,selected);
        bool rescan=false;
        while (!rescan) {
            serviceUsb();
            uint8_t key=os_GetCSC();
            if (key==sk_Clear) return;
            if (key==sk_2nd) { rescan=true;continue; }
            if (key==sk_Enter) {
                if (!ready()) return;
                joinNetwork(generation,selected);
                drawNetworks(start,count,selected);
            } else if (key==sk_Up || key==sk_Down) {
                uint8_t previous=selected,previousStart=start;
                if (key==sk_Up && selected) --selected;
                if (key==sk_Down && selected+1<count) ++selected;
                start=(selected/HistoryPage)*HistoryPage;
                if (start!=previousStart) drawNetworks(start,count,selected);
                else if (selected!=previous) {
                    char detail[14];
                    networkDetail(&networks[previous],detail);
                    drawListRow(previous-start,networks[previous].ssid,detail,false);
                    networkDetail(&networks[selected],detail);
                    drawListRow(selected-start,networks[selected].ssid,detail,true);
                }
            }
        }
    }
}

static bool openMenu(void) {
    static const uint8_t keys[]={sk_5,sk_2,sk_4,sk_6,sk_Enter};
    uint8_t matched=0;
    drawFrame("CalculatorGPT","CLEAR exit");
    printLine("Enter 5246, then press ENTER.",80);
    printLine("Scan a question. See the solution.",104);
    for (;;) {
        uint8_t key=os_GetCSC();
        if (!key) continue;
        if (key==sk_Clear) return false;
        if (key==keys[matched]) {
            if (++matched==sizeof keys) return true;
        } else matched=key==keys[0] ? 1 : 0;
    }
}

static void runSelection(uint8_t selected) {
    if (!ready()) return;
    if (selected==0) scanQuestion();
    else if (selected==1) showHistory();
    else showWiFi();
}

int main(void) {
    gfx_Begin();setUiPalette();
    if (!openMenu()) { gfx_End();return 0; }
    if (usb_Init(usbEvent,NULL,NULL,USB_DEFAULT_INIT_FLAGS)!=USB_SUCCESS) {
        showMessage("USB unavailable","Could not initialize calculator USB.");
        usb_Cleanup();gfx_End();return 1;
    }
    uint8_t selected=0;
    drawMenu(selected);
    const char *lastStatus=status;
    for (;;) {
        serviceUsb();
        uint8_t key=os_GetCSC(),previous=selected;
        if (key==sk_Clear) break;
        if (key==sk_Up) selected=(selected+2)%3;
        if (key==sk_Down) selected=(selected+1)%3;
        bool activate=key==sk_Enter;
        static const uint8_t numberKeys[]={sk_1,sk_2,sk_3};
        for (uint8_t i=0;i<3;++i) if (key==numberKeys[i]) { selected=i;activate=true;break; }
        if (activate) {
            runSelection(selected);
            drawMenu(selected);
        } else if (selected!=previous) {
            drawMenuRow(previous,false);drawMenuRow(selected,true);
        }
        if (status!=lastStatus) drawStatus();
        lastStatus=status;
    }
    wipe(wire.request,sizeof wire.request);
    if (connected) srl_Close(&serial);
    usb_Cleanup();gfx_End();return 0;
}
