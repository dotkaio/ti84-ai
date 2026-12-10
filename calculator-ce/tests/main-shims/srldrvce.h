#ifndef MAIN_TEST_SRLDRVCE_H
#define MAIN_TEST_SRLDRVCE_H
#include <stdint.h>
#include <stddef.h>
typedef void *usb_device_t;
typedef int usb_error_t;
typedef int usb_event_t;
typedef void usb_callback_data_t;
typedef struct { uint8_t requestType,request; uint16_t value,index,length; } usb_control_setup_t;
typedef struct { usb_device_t dev; } srl_device_t;
enum { USB_SUCCESS=0, SRL_SUCCESS=0, USB_ROLE_DEVICE=1, USB_DEVICE_CONNECTED_EVENT=1, USB_DEVICE_ENABLED_EVENT, USB_DEVICE_DISCONNECTED_EVENT, USB_DEFAULT_INIT_FLAGS=0, SRL_INTERFACE_ANY=255 };
void usb_HandleEvents(void);
int srl_Read(srl_device_t *,void *,size_t);
int srl_Write(srl_device_t *,const void *,size_t);
static inline int srl_UsbEventCallback(usb_event_t e,void *d,usb_callback_data_t *c) { (void)e;(void)d;(void)c;return USB_SUCCESS; }
static inline int usb_GetRole(void) { return 0; }
static inline int usb_ResetDevice(usb_device_t d) { (void)d;return USB_SUCCESS; }
static inline usb_device_t usb_RefDevice(usb_device_t d) { return d; }
static inline void usb_UnrefDevice(usb_device_t d) { (void)d; }
static inline void srl_Close(srl_device_t *s) { (void)s; }
static inline int srl_Open(srl_device_t *s,usb_device_t d,void *b,size_t n,int i,int r) { s->dev=d;(void)b;(void)n;(void)i;(void)r;return SRL_SUCCESS; }
static inline int usb_DefaultControlTransfer(usb_device_t d,const usb_control_setup_t *s,void *b,int n,void *r) { (void)d;(void)s;(void)b;(void)n;(void)r;return USB_SUCCESS; }
static inline int usb_Init(usb_error_t (*f)(usb_event_t,void *,usb_callback_data_t *),void *d,void *c,int flags) { (void)f;(void)d;(void)c;(void)flags;return USB_SUCCESS; }
static inline void usb_Cleanup(void) {}
#endif
