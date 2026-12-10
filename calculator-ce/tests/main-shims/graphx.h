#ifndef MAIN_TEST_GRAPHX_H
#define MAIN_TEST_GRAPHX_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
typedef struct { uint8_t width, height, data[]; } gfx_sprite_t;
#define gfx_8bpp 8
#define gfx_RGBTo1555(r,g,b) ((uint16_t)((((r) >> 3) << 10) | (((g) >> 3) << 5) | ((b) >> 3)))
extern unsigned mock_text_scale;
void mock_record_text(const char *, int, int);
void gfx_SwapDraw(void);
static inline void gfx_Begin(void) {}
static inline void gfx_End(void) {}
static inline void gfx_FillScreen(uint8_t c) { (void)c; }
static inline void gfx_SetColor(uint8_t c) { (void)c; }
static inline void gfx_SetTextFGColor(uint8_t c) { (void)c; }
static inline void gfx_SetTextBGColor(uint8_t c) { (void)c; }
static inline void gfx_SetTextTransparentColor(uint8_t c) { (void)c; }
static inline void gfx_SetTextScale(uint8_t x,uint8_t y) { mock_text_scale=x;(void)y; }
static inline void gfx_SetPalette(const void *p,size_t n,uint8_t off) { (void)p;(void)n;(void)off; }
static inline void gfx_SetDefaultPalette(int b) { (void)b; }
static inline void gfx_FillRectangle(int x,int y,int w,int h) { (void)x;(void)y;(void)w;(void)h; }
static inline void gfx_PrintStringXY(const char *s,int x,int y) { mock_record_text(s,x,y); }
static inline void gfx_PrintChar(char c) { (void)c; }
static inline unsigned gfx_GetCharWidth(char c) { (void)c;return 8*mock_text_scale; }
static inline unsigned gfx_GetStringWidth(const char *s) { return (unsigned)strlen(s)*8*mock_text_scale; }
static inline void gfx_SetDrawBuffer(void) {}
static inline void gfx_SetDrawScreen(void) {}
static inline void gfx_Wait(void) {}
static inline void gfx_ScaledSprite_NoClip(const gfx_sprite_t *s,int x,int y,int sx,int sy) { (void)s;(void)x;(void)y;(void)sx;(void)sy; }
#endif
