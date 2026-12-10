/* Host tests execute production main.c with deterministic USB/key/clock shims.
 * They verify framing and UI state, not physical USB throughput or AI accuracy. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
static clock_t test_clock(void);
#define clock test_clock
#define main calculator_main
#include "../src/main.c"
#undef main
#undef clock

#define CHECK(c) do { if (!(c)) { fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#c); exit(1); } } while (0)

unsigned mock_text_scale=1;
static uint8_t rx_bytes[65536],tx_bytes[4096],key_queue[512];
static size_t rx_length,rx_available,rx_position,tx_length,write_limit,key_count,key_position;
static unsigned read_calls,clear_after_reads,swaps;
static clock_t now_ticks,clock_step,usb_step,first_display;
static bool screen_has_digits,enter_after_swap;
static char drawn_text[32768];
static size_t drawn_used;

static clock_t test_clock(void) { clock_t result=now_ticks;now_ticks+=clock_step;return result; }
void usb_HandleEvents(void) { now_ticks+=usb_step; }
int srl_Read(srl_device_t *s,void *out,size_t size) {
    (void)s;++read_calls;
    size_t available=rx_available-rx_position;
    if (size>available) size=available;
    memcpy(out,rx_bytes+rx_position,size);rx_position+=size;
    return (int)size;
}
int srl_Write(srl_device_t *s,const void *bytes,size_t size) {
    (void)s;
    if (write_limit && size>write_limit) size=write_limit;
    CHECK(tx_length+size<sizeof tx_bytes);
    memcpy(tx_bytes+tx_length,bytes,size);tx_length+=size;
    return (int)size;
}
uint8_t os_GetCSC(void) {
    if (clear_after_reads && read_calls>=clear_after_reads) {
        clear_after_reads=0;return sk_Clear;
    }
    if (enter_after_swap && swaps) { enter_after_swap=false;return sk_Enter; }
    return key_position<key_count ? key_queue[key_position++] : 0;
}
void mock_record_text(const char *text,int x,int y) {
    (void)x;(void)y;
    size_t length=strlen(text);
    if (drawn_used+length+2<sizeof drawn_text) {
        memcpy(drawn_text+drawn_used,text,length);drawn_used+=length;
        drawn_text[drawn_used++]='\n';drawn_text[drawn_used]=0;
    }
    for (;*text;++text) if (*text>='0' && *text<='9') screen_has_digits=true;
}
void gfx_SwapDraw(void) { if (!swaps) first_display=now_ticks;++swaps; }

static void reset(void) {
    connected=true;pendingDevice=NULL;serial.dev=(void *)(uintptr_t)1;
    needsHandshake=discarding=exchangeCancelled=loading=false;nextRequest=0;
    memset(&wire,0,sizeof wire);memset(message,0,sizeof message);
    rx_length=rx_available=rx_position=tx_length=write_limit=key_count=key_position=0;
    read_calls=clear_after_reads=swaps=0;now_ticks=clock_step=usb_step=first_display=0;
    screen_has_digits=enter_after_swap=false;mock_text_scale=1;drawn_used=0;drawn_text[0]=0;
    status="USB connected";notice=NULL;
}
static void receive_bytes(const void *bytes,size_t size) {
    CHECK(size<=sizeof rx_bytes);
    memcpy(rx_bytes,bytes,size);rx_length=rx_available=size;rx_position=0;
}
static void receive(const char *text) { receive_bytes(text,strlen(text)); }
static void append_bytes(const void *bytes,size_t size) {
    CHECK(rx_length+size<=sizeof rx_bytes);
    memcpy(rx_bytes+rx_length,bytes,size);rx_length+=size;rx_available=rx_length;
}
static void receive_frame(unsigned id,bool fakeHeader) {
    char header[48];int n=snprintf(header,sizeof header,"TIAI/2 %u FRAME 19200\n",id);
    receive_bytes(header,(size_t)n);
    memset(rx_bytes+rx_length,0xa5,CGPT_FRAME_BYTES);
    if (fakeHeader) memcpy(rx_bytes+rx_length+300,"TIAI/2 2 OK CGPT2\n",18);
    rx_length+=CGPT_FRAME_BYTES;rx_available=rx_length;
}
static int finish_wire(void) {
    for (unsigned i=0;i<2048;++i) { int result=pollWire();if (result) return result; }
    return 0;
}
static void finish_cleanup(void) {
    for (unsigned i=0;i<2048 && discarding;++i) serviceCleanup();
    CHECK(!discarding);
}
static void key(uint8_t k) { CHECK(key_count<sizeof key_queue);key_queue[key_count++]=k; }

static void decimal_bounds_are_portable(void) {
    uint32_t value;
    CHECK(numberOnly("4294967295",UINT32_MAX,&value) && value==UINT32_MAX);
    CHECK(!numberOnly("4294967296",UINT32_MAX,&value));
    CHECK(!numberOnly("3",2,&value));
    CHECK(!numberOnly("99999999999999999999999",UINT32_MAX,&value));
    CHECK(!numberOnly("-1",UINT32_MAX,&value));
    CHECK(!numberOnly("",100,&value));
    CHECK(!numberOnly("1 trailing",100,&value));
    char out[11];numberText(out,UINT32_MAX);CHECK(!strcmp(out,"4294967295"));
}
static void split_lines_and_stale_ids(void) {
    reset();CHECK(beginRequest("HELLO",NULL,NULL,0));
    receive("diagnostic\nTIAI/2 99 OK stale\nTIAI/2 1 OK CGPT2\r\nTIAI/2 2 COUNT 3\n");
    rx_available=19;CHECK(pollWire()==0);
    rx_available=rx_length;CHECK(finish_wire()==1);
    CHECK(!strcmp(wire.kind,"OK") && !strcmp(wire.value,"CGPT2"));
    CHECK(rx_position==strlen("diagnostic\nTIAI/2 99 OK stale\nTIAI/2 1 OK CGPT2\r\n"));
    CHECK(beginRequest("HCOUNT",NULL,NULL,0));
    CHECK(finish_wire()==1 && !strcmp(wire.kind,"COUNT") && !strcmp(wire.value,"3"));
}
static void stale_binary_is_drained_without_parsing_pixels(void) {
    reset();CHECK(beginRequest("HELLO",NULL,NULL,0));
    receive_frame(99,true);
    const char ready[]="TIAI/2 1 OK CGPT2\n";append_bytes(ready,sizeof ready-1);
    CHECK(finish_wire()==1 && !strcmp(wire.kind,"OK") && !strcmp(wire.value,"CGPT2"));
    CHECK(rx_position==rx_length && wire.received==0);
}
static void binary_cancel_drains_exact_remaining_length(void) {
    reset();static uint8_t pixels[CGPT_FRAME_BYTES];
    CHECK(beginRequest("PREVIEW",NULL,pixels,sizeof pixels));
    receive_frame(1,true);
    size_t full=rx_length;
    const char ready[]="TIAI/2 2 OK CGPT2\n";append_bytes(ready,sizeof ready-1);
    rx_available=300;
    CHECK(pollWire()==0);CHECK(wire.remaining==CGPT_FRAME_BYTES);
    CHECK(pollWire()==0 && wire.remaining<CGPT_FRAME_BYTES);
    abandonRequest();CHECK(discarding);
    rx_available=rx_length;finish_cleanup();CHECK(rx_position==full);
    CHECK(beginRequest("HELLO",NULL,NULL,0));
    CHECK(finish_wire()==1 && !strcmp(wire.value,"CGPT2"));
}
static void partial_request_is_completed_before_cleanup(void) {
    reset();write_limit=2;
    CHECK(beginRequest("HCOUNT",NULL,NULL,0));CHECK(pollWire()==0 && wire.sent==2);
    abandonRequest();CHECK(discarding);
    for (unsigned i=0;i<128 && wire.sent<wire.length;++i) serviceCleanup();
    const char request[]="\nTIAI V2 1 HCOUNT\n";
    CHECK(tx_length==sizeof request-1 && !memcmp(tx_bytes,request,sizeof request-1));
    receive("TIAI/2 1 COUNT 4\n");finish_cleanup();
    for (size_t i=0;i<sizeof wire.request;++i) CHECK(wire.request[i]==0);
}
static void cancel_and_timeout_preserve_quarantine(void) {
    reset();clear_after_reads=1;
    CHECK(!exchange("HCOUNT",NULL,NULL,0,8) && exchangeCancelled && discarding);
    size_t old_length=tx_length;
    CHECK(!beginRequest("HELLO",NULL,NULL,0) && tx_length==old_length);
    receive("TIAI/2 1 COUNT 5\n");finish_cleanup();
    reset();clock_step=CLOCKS_PER_SEC;
    CHECK(!exchange("HCOUNT",NULL,NULL,0,2) && !exchangeCancelled && discarding);
    clock_step=0;receive("TIAI/2 1 COUNT 5\n");finish_cleanup();
}
static void malformed_headers_cannot_desynchronize(void) {
    const char *bad[]={"TIAI/2 1 FRAME 19201\n","TIAI/2 1 FRAME 0\n","TIAI/2 1 DOC 6145\n",
        "TIAI/2 0 OK no\n","TIAI/2 65536 OK no\n","TIAI/2 1 DOC 10 junk\n"};
    for (unsigned i=0;i<sizeof bad/sizeof bad[0];++i) {
        reset();CHECK(beginRequest("HELLO",NULL,NULL,0));receive(bad[i]);CHECK(finish_wire()==-1);
    }
    reset();CHECK(beginRequest("HELLO",NULL,NULL,0));
    char over[300];memcpy(over,"TIAI/2 1 OK ",12);memset(over+12,'x',280);over[292]='\n';over[293]=0;
    receive(over);CHECK(finish_wire()==-1);
}
static void document_bounds_and_fields_are_validated(void) {
    reset();
    char data[]="Linear equation\0Solve 2x+3=7\nfor x.\0x = 2\0" "1. Subtract 3.\n2. Divide by 2.\0";
    CHECK(parseDocument(data,sizeof data-1,documentFields));
    CHECK(!strcmp(documentFields[0],"Linear equation") && !strcmp(documentFields[2],"x = 2"));
    char incomplete[]="title\0problem\0answer\0steps";
    CHECK(!parseDocument(incomplete,sizeof incomplete-1,documentFields));
    char fifth[]="t\0p\0a\0s\0extra\0";
    CHECK(!parseDocument(fifth,sizeof fifth-1,documentFields));
    char control[]="t\0p\1\0a\0s\0";
    CHECK(!parseDocument(control,sizeof control-1,documentFields));
    char longTitle[80];memset(longTitle,'t',65);memcpy(longTitle+65,"\0p\0a\0s\0",7);
    CHECK(!parseDocument(longTitle,72,documentFields));
}
static void hex_bounds_and_password_payload(void) {
    reset();char input[64],hex[129],decoded[65];
    for (size_t i=0;i<63;++i) input[i]=(char)(33+i);input[63]=0;
    encodeHex(input,hex);CHECK(strlen(hex)==126);
    CHECK(decodeHex(hex,decoded,sizeof decoded) && !strcmp(decoded,input));
    CHECK(!decodeHex("1",decoded,sizeof decoded));
    CHECK(!decodeHex("GG",decoded,sizeof decoded));
    CHECK(!decodeHex("4142",decoded,2));
    char args[160];char *p=scanArgument(args,4294967295U,15);*p++=' ';encodeHex(input,p);
    CHECK(beginRequest("WJOIN",args,NULL,0));receive("TIAI/2 1 BUSY\n");
    CHECK(finish_wire()==1 && tx_length<=256);
    CHECK(strstr((char *)tx_bytes,input)==NULL);
    for (size_t i=0;i<sizeof wire.request;++i) CHECK(wire.request[i]==0);
    char over[256];memset(over,'X',sizeof over-1);over[255]=0;
    CHECK(!beginRequest("WJOIN",over,NULL,0));
}
static void password_input_supports_case_numbers_symbols_and_masks(void) {
    reset();
    key(sk_Math);key(sk_Apps);key(sk_Alpha);key(sk_Prgm);key(sk_Alpha);key(sk_1);
    key(sk_Mode);key(sk_Right);key(sk_Right);key(sk_Right);key(sk_Enter);
    key(sk_Alpha);key(sk_Vars);key(sk_Sin);key(sk_Cos);key(sk_Enter);
    char password[64];
    CHECK(readPassword("Test WiFi",password));
    CHECK(!strcmp(password,"abC1#dfg"));
    CHECK(!strstr(drawn_text,password));
    CHECK(strstr(drawn_text,"********")!=NULL);
    reset();for (unsigned i=0;i<70;++i) key(sk_Math);key(sk_Clear);
    memset(password,0xee,sizeof password);
    CHECK(!readPassword("Test",password));
    for (size_t i=0;i<sizeof password;++i) CHECK(password[i]==0);
}
static void menu_order_and_solution_sections(void) {
    reset();drawMenu(0);
    const char *scan=strstr(drawn_text,"Scan question"),*history=strstr(drawn_text,"History"),*wifi=strstr(drawn_text,"WiFi");
    CHECK(scan && history && wifi && scan<history && history<wifi);
    CHECK(!strstr(drawn_text,"Take photo"));
    char data[]="Area of a circle\0Find area when r=3 cm.\0A = 9*pi cm^2\0" "1. A = pi*r^2\n2. Substitute r=3.\0";
    CHECK(parseDocument(data,sizeof data-1,documentFields));drawn_used=0;drawn_text[0]=0;
    drawDocument(0,0,false);
    CHECK(strstr(drawn_text,"A = 9*pi cm^2") && strstr(drawn_text,"Not saved"));
    CHECK(!strstr(drawn_text,"Find area when"));
    drawn_used=0;drawn_text[0]=0;drawDocument(1,0,true);
    CHECK(strstr(drawn_text,"Find area when r=3 cm."));
}
static void wrapping_always_progresses_and_scrolls_back(void) {
    reset();char text[1000];memset(text,'W',999);text[999]=0;
    char row[49];const char *next=wrapRow(text,row);
    CHECK(next>text && strlen(row)<=48);
    uint16_t second=(uint16_t)(next-text),third=(uint16_t)(wrapRow(next,row)-text);
    CHECK(previousRow(text,third)==second && previousRow(text,second)==0);
}
static void preview_timeout_starts_on_first_visible_frame(void) {
    reset();usb_step=CLOCKS_PER_SEC/1000;receive_frame(1,false);
    CHECK(!cameraPreview());CHECK(swaps==1 && first_display>0);
    CHECK(now_ticks-first_display>=10*CLOCKS_PER_SEC);
    CHECK(now_ticks-first_display<10*CLOCKS_PER_SEC+CLOCKS_PER_SEC/100);
    CHECK(!screen_has_digits && discarding);
}
static void preview_enter_requires_a_visible_frame(void) {
    reset();receive_frame(1,false);enter_after_swap=true;usb_step=CLOCKS_PER_SEC/1000;
    CHECK(cameraPreview());CHECK(swaps==1 && !discarding);
    CHECK(tx_length==strlen("\nTIAI V2 1 PREVIEW\n"));
}
int main(void) {
    decimal_bounds_are_portable();
    split_lines_and_stale_ids();
    stale_binary_is_drained_without_parsing_pixels();
    binary_cancel_drains_exact_remaining_length();
    partial_request_is_completed_before_cleanup();
    cancel_and_timeout_preserve_quarantine();
    malformed_headers_cannot_desynchronize();
    document_bounds_and_fields_are_validated();
    hex_bounds_and_password_payload();
    password_input_supports_case_numbers_symbols_and_masks();
    menu_order_and_solution_sections();
    wrapping_always_progresses_and_scrolls_back();
    preview_timeout_starts_on_first_visible_frame();
    preview_enter_requires_a_visible_frame();
    puts("14 native V2 transport/UI regression checks passed (host USB/clock/UI shims).");
    return 0;
}
