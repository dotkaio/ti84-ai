/* Host regression tests for the actual native state machine, not a copy.
 * USB, keyboard, clock and drawing shims do not verify hardware behavior. */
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

unsigned mock_text_scale=1;
static unsigned char rx_bytes[4096],tx_bytes[4096];
static size_t rx_length,rx_available,rx_position,tx_length,write_limit;
static unsigned read_calls,clear_after_reads,swaps;
static clock_t now_ticks,clock_step,first_display;
static bool camera_mode,screen_has_digits;

#define CHECK(condition) do { if (!(condition)) { fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#condition); exit(1); } } while (0)

static clock_t test_clock(void) {
    clock_t value=now_ticks;
    now_ticks+=clock_step;
    return value;
}
void usb_HandleEvents(void) {
    if (camera_mode) now_ticks+=swaps ? CLOCKS_PER_SEC/4 : CLOCKS_PER_SEC/8;
}
int srl_Read(srl_device_t *s,void *out,size_t size) {
    (void)s;
    ++read_calls;
    size_t available=rx_available-rx_position;
    if (size>available) size=available;
    memcpy(out,rx_bytes+rx_position,size);
    rx_position+=size;
    return (int)size;
}
int srl_Write(srl_device_t *s,const void *bytes,size_t size) {
    (void)s;
    if (write_limit && size>write_limit) size=write_limit;
    CHECK(tx_length+size<sizeof tx_bytes);
    memcpy(tx_bytes+tx_length,bytes,size);
    tx_length+=size;
    return (int)size;
}
uint8_t os_GetCSC(void) {
    if (clear_after_reads && read_calls>=clear_after_reads) {
        clear_after_reads=0;
        return sk_Clear;
    }
    return 0;
}
void mock_record_text(const char *text,int x,int y) {
    (void)x;(void)y;
    for (;*text;++text) if (*text>='0' && *text<='9') screen_has_digits=true;
}
void gfx_SwapDraw(void) {
    if (!swaps) first_display=now_ticks;
    ++swaps;
}
bool view_decode(uint8_t *pixels,pjpeg_need_bytes_callback_t read,void *context) {
    uint8_t sample[4],actual=0;
    if (read(sample,sizeof sample,&actual,context) || actual!=sizeof sample) return false;
    CHECK(sample[0]==0xff && sample[1]==0xd8 && sample[2]==0xff && sample[3]==0xd9);
    memset(pixels,0,ViewWidth*ViewHeight);
    return true;
}

static void reset(void) {
    connected=true;pendingDevice=NULL;serial.dev=(void *)(uintptr_t)1;
    discardingCamera=discardingReply=needsHandshake=exchangeCancelled=false;
    memset(&reply,0,sizeof reply);memset(&frame,0,sizeof frame);
    memset(response,0,sizeof response);
    rx_length=rx_available=rx_position=tx_length=write_limit=0;
    read_calls=clear_after_reads=swaps=0;
    now_ticks=clock_step=first_display=0;
    camera_mode=screen_has_digits=false;mock_text_scale=1;
    status="USB connected";
}
static void receive_bytes(const void *bytes,size_t size) {
    CHECK(size<=sizeof rx_bytes);
    memcpy(rx_bytes,bytes,size);
    rx_length=rx_available=size;rx_position=0;
}
static void receive(const char *text) { receive_bytes(text,strlen(text)); }
static int finish_reply(char *out) {
    for (unsigned i=0;i<128;++i) {
        int result=pollReply(out);
        if (result) return result;
    }
    return 0;
}
static void clean_reply(void) {
    for (unsigned i=0;i<128 && discardingReply;++i) serviceReplyCleanup();
}

static void split_lines_preserve_following_reply(void) {
    reset();
    receive("diagnostic\nTIAI/1 first\r\nTIAI/1 second\n");
    rx_available=17;
    CHECK(pollReply(response)==0);
    rx_available=rx_length;
    CHECK(finish_reply(response)==1 && !strcmp(response,"first"));
    CHECK(rx_position==strlen("diagnostic\nTIAI/1 first\r\n"));
    CHECK(finish_reply(response)==1 && !strcmp(response,"second"));
}
static void oversized_reply_is_discarded(void) {
    reset();
    char input[256];
    memcpy(input,"TIAI/1 ",7);memset(input+7,'X',81);
    strcpy(input+88,"\nTIAI/1 good\n");
    receive(input);
    CHECK(finish_reply(response)==1 && !strcmp(response,"good"));
}
static void maximum_reply_fits(void) {
    reset();
    char input[89];
    memcpy(input,"TIAI/1 ",7);memset(input+7,'W',80);input[87]='\n';input[88]=0;
    receive(input);
    CHECK(finish_reply(response)==1 && strlen(response)==80);
    for (unsigned i=0;i<80;++i) CHECK(response[i]=='W');
}
static void cancelled_reply_cannot_satisfy_next_request(void) {
    reset();clear_after_reads=1;
    CHECK(!exchange("ASK first",10) && exchangeCancelled && discardingReply);
    size_t old_length=tx_length;
    CHECK(!exchange("ASK second",10) && tx_length==old_length);
    receive("TIAI/1 old answer\n");clean_reply();
    CHECK(!discardingReply);
    receive("TIAI/1 new answer\n");
    CHECK(exchange("ASK second",10) && !strcmp(response,"new answer"));
    CHECK(tx_length==strlen("\nTIAI ASK first\n\nTIAI ASK second\n"));
}
static void cancellation_completes_partial_request_before_drain(void) {
    reset();write_limit=2;clear_after_reads=1;
    CHECK(!exchange("ASK partial",10) && exchangeCancelled && discardingReply);
    CHECK(tx_length==2);
    const char *expected="\nTIAI ASK partial\n";
    for (unsigned i=0;i<128 && tx_length<strlen(expected);++i) serviceReplyCleanup();
    CHECK(tx_length==strlen(expected) && !memcmp(tx_bytes,expected,tx_length));
    receive("TIAI/1 completed\n");clean_reply();
    CHECK(!discardingReply);
}
static void timed_out_reply_stays_quarantined(void) {
    reset();clock_step=CLOCKS_PER_SEC;
    CHECK(!exchange("ASK slow",2) && !exchangeCancelled && discardingReply);
    size_t old_length=tx_length;
    CHECK(!exchange("ASK next",2) && tx_length==old_length);
    clock_step=0;receive("TIAI/1 slow answer\n");clean_reply();
    CHECK(!discardingReply);
}
static void failed_ping_permits_retry_without_unlocking_commands(void) {
    reset();needsHandshake=true;clock_step=CLOCKS_PER_SEC;
    CHECK(!exchange("PING",2) && !exchangeCancelled);
    CHECK(!discardingReply && needsHandshake);
    clock_step=0;
    receive("old diagnostic\nTIAI/1 old ordinary reply\nTIAI/1 CE READY\n");
    CHECK(exchange("PING",8) && !needsHandshake);
    const char *expected="\nTIAI PING\n\nTIAI PING\n";
    CHECK(tx_length==strlen(expected) && !memcmp(tx_bytes,expected,tx_length));
}
static void cancelled_partial_ping_permits_safe_retry(void) {
    reset();needsHandshake=true;write_limit=8;clear_after_reads=1;
    CHECK(!exchange("PING",8) && exchangeCancelled);
    CHECK(!discardingReply && needsHandshake && tx_length==8);
    write_limit=0;
    receive("TIAI/1 ERR:UNKNOWN CMD\nTIAI/1 CE READY\nTIAI/1 CE READY\nTIAI/1 actual answer\n");
    CHECK(exchange("PING",8) && !needsHandshake);
    CHECK(exchange("ASK after retry",8) && !strcmp(response,"actual answer"));
    const char *expected="\nTIAI PI\nTIAI PING\n\nTIAI ASK after retry\n";
    CHECK(tx_length==strlen(expected) && !memcmp(tx_bytes,expected,tx_length));
}
static void handshake_waits_for_reserved_ready(void) {
    reset();needsHandshake=true;
    receive("debug\nTIAI/1 old answer\nTIAI/1 CE READY\n");
    CHECK(exchange("PING",8));
    CHECK(!needsHandshake && !strcmp(response,"CE READY"));
}
static void duplicate_ready_cannot_become_user_answer(void) {
    reset();receive("TIAI/1 CE READY\nTIAI/1 actual answer\n");
    CHECK(exchange("ASK current",8) && !strcmp(response,"actual answer"));
}
static void longest_prompt_and_rejection_bounds(void) {
    reset();char command[PromptLimit+8];
    memcpy(command,"REPLY ",6);memset(command+6,'W',PromptLimit);command[PromptLimit+6]=0;
    receive("TIAI/1 accepted\n");
    CHECK(exchange(command,8));
    CHECK(tx_length==253 && !memcmp(tx_bytes,"\nTIAI REPLY ",12));
    CHECK(tx_bytes[tx_length-1]=='\n');
    for (size_t i=12;i<tx_length-1;++i) CHECK(tx_bytes[i]=='W');
    size_t old_length=tx_length;
    memset(command,'W',sizeof command-1);command[sizeof command-1]=0;
    CHECK(!exchange(command,8) && tx_length==old_length && !strcmp(response,"Question is too long."));
}
static void silent_preview_deadline_starts_when_visible(void) {
    reset();camera_mode=true;
    static const unsigned char first[]="TI84_CAMERA_JPEG 4\n\xff\xd8\xff\xd9";
    receive_bytes(first,sizeof first-1);
    CHECK(!cameraPreview());
    CHECK(swaps==1 && first_display>0);
    CHECK(now_ticks-first_display==10*CLOCKS_PER_SEC);
    CHECK(!screen_has_digits);
}

int main(void) {
    split_lines_preserve_following_reply();
    oversized_reply_is_discarded();
    maximum_reply_fits();
    cancelled_reply_cannot_satisfy_next_request();
    cancellation_completes_partial_request_before_drain();
    timed_out_reply_stays_quarantined();
    failed_ping_permits_retry_without_unlocking_commands();
    cancelled_partial_ping_permits_safe_retry();
    handshake_waits_for_reserved_ready();
    duplicate_ready_cannot_become_user_answer();
    longest_prompt_and_rejection_bounds();
    silent_preview_deadline_starts_when_visible();
    puts("12 native state-machine regression checks passed (host USB/clock/UI shims).");
    return 0;
}
