#include <graphx.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <tice.h>
#include <usbdrvce.h>

/* No serial, camera or Wi-Fi requests are issued. This uses the same
 * usbdrvce initialization and host-side enumeration as TIAICE. */
static bool dirty = true;
static uint8_t stage, attaches, enables, fault;
static usb_error_t last_error;
static usb_device_t tracked;

static usb_error_t observe(usb_event_t evt, void *data, usb_callback_data_t *ctx) {
    (void)ctx;
    if (evt == USB_ROLE_CHANGED_EVENT) dirty = true;
    if (evt == USB_A_VBUS_ERROR_INTERRUPT || evt == USB_DEVICE_OVERCURRENT_ACTIVATED_EVENT) {
        fault = evt == USB_A_VBUS_ERROR_INTERRUPT ? 1 : 2;
        dirty = true;
    }
    if ((evt == USB_DEVICE_CONNECTED_EVENT || evt == USB_DEVICE_ENABLED_EVENT) &&
        !(usb_GetRole() & USB_ROLE_DEVICE) && data != usb_RootHub()) {
        tracked = data;
        dirty = true;
        if (evt == USB_DEVICE_CONNECTED_EVENT) {
            stage = 1;
            if (attaches < 255) ++attaches;
            usb_error_t e = usb_ResetDevice(data);
            if (e != USB_SUCCESS) last_error = e;
        } else {
            stage = 2;
            if (enables < 255) ++enables;
        }
    } else if ((evt == USB_DEVICE_DISCONNECTED_EVENT || evt == USB_DEVICE_DISABLED_EVENT)
               && tracked && data == tracked) {
        stage = evt == USB_DEVICE_DISCONNECTED_EVENT ? 3 : 4;
        if (stage == 3) tracked = NULL;
        dirty = true;
    }
    return USB_SUCCESS;
}

static void row(const char *label, const char *v, int y) {
    gfx_PrintStringXY(label, 10, y);
    gfx_PrintStringXY(v, 137, y);
}
static void display(usb_role_t r) {
    static const char *const states[] = {"None seen", "Attached", "Enabled", "Detached", "Disabled"};
    char nums[18], code[10];
    gfx_FillScreen(255);
    gfx_SetTextFGColor(0); gfx_SetTextBGColor(255);
    gfx_SetTextScale(2,2); gfx_PrintStringXY("XIAO USB TEST", 10, 10);
    gfx_SetTextScale(1,1);
    row("Plug sense", (r & USB_ROLE_B) ? "B / open ID" : "A / grounded ID", 53);
    row("TI USB role", (r & USB_ROLE_DEVICE) ? "DEVICE" : "HOST", 75);
    row("Peripheral", states[stage], 97);
    snprintf(nums, sizeof nums, "%u / %u", (unsigned)attaches, (unsigned)enables);
    row("Attach / enable", nums, 119);
    row("Power event", fault == 1 ? "VBUS error" : fault == 2 ? "Overcurrent" : "None reported", 141);
    snprintf(code, sizeof code, "%u", (unsigned)last_error);
    row("USB error code", code, 163);
    gfx_PrintStringXY("Test black adapter alone first.", 10, 195);
    gfx_PrintStringXY("CLEAR exits", 10, 218);
}
int main(void) {
    gfx_Begin();
    usb_error_t init = usb_Init(observe, NULL, NULL, USB_DEFAULT_INIT_FLAGS);
    if (init != USB_SUCCESS) {
        gfx_FillScreen(255);
        gfx_SetTextFGColor(0); gfx_SetTextBGColor(255);
        gfx_PrintStringXY("USB initialization failed. CLEAR exits.", 8, 40);
        while (os_GetCSC() != sk_Clear) {}
        usb_Cleanup(); gfx_End(); return 1;
    }
    usb_role_t prev = usb_GetRole();
    for (;;) {
        usb_error_t e = usb_HandleEvents();
        if (e != USB_SUCCESS && e != last_error) { last_error = e; dirty = true; }
        usb_role_t role = usb_GetRole();
        if (dirty || role != prev) { dirty = false; prev = role; display(role); }
        if (os_GetCSC() == sk_Clear) break;
    }
    usb_Cleanup(); gfx_End(); return 0;
}
