/* Pre-optimization renderer used only for pixel-equivalence tests. */
#include "viewfinder.h"
#include <string.h>

bool view_decode_original(uint8_t *pixels, pjpeg_need_bytes_callback_t read, void *context) {
    pjpeg_image_info_t info;
    if (pjpeg_decode_init(&info, read, context, 1) || info.m_width <= 0 ||
        info.m_height <= 0 || info.m_width > 4096 || info.m_height > 4096) return false;
    int width = ViewWidth, height = (long)info.m_height * width / info.m_width;
    if (height < ViewHeight) {
        height = ViewHeight;
        width = (long)info.m_width * height / info.m_height;
    }
    if (!width || !height) return false;
    int left = (ViewWidth-width)/2, top = (ViewHeight-height)/2;
    memset(pixels, 0, ViewWidth * ViewHeight);
    for (int my = 0; my < info.m_MCUSPerCol; ++my) {
        for (int mx = 0; mx < info.m_MCUSPerRow; ++mx) {
            if (pjpeg_decode_mcu()) return false;
            for (int by = 0; by < info.m_MCUHeight; by += 8) {
                int y = my * info.m_MCUHeight + by;
                int y0 = (long)y * height / info.m_height;
                int y1 = (long)(y+8) * height / info.m_height;
                y0 += top; y1 += top;
                if (y0 < 0) y0 = 0;
                if (y1 > ViewHeight) y1 = ViewHeight;
                if (y0 >= y1) continue;
                for (int bx = 0; bx < info.m_MCUWidth; bx += 8) {
                    int x = mx * info.m_MCUWidth + bx;
                    int x0 = (long)x * width / info.m_width;
                    int x1 = (long)(x+8) * width / info.m_width;
                    x0 += left; x1 += left;
                    if (x0 < 0) x0 = 0;
                    if (x1 > ViewWidth) x1 = ViewWidth;
                    if (x0 >= x1) continue;
                    int offset = by * 16 + bx * 8;
                    uint8_t r = info.m_pMCUBufR[offset];
                    uint8_t g = info.m_comps == 1 ? r : info.m_pMCUBufG[offset];
                    uint8_t b = info.m_comps == 1 ? r : info.m_pMCUBufB[offset];
                    uint8_t color = (r & 0xe0) | ((g >> 3) & 0x1c) | (b >> 6);
                    for (int row = y0; row < y1; ++row)
                        memset(pixels + row*ViewWidth + x0, color, x1-x0);
                }
            }
        }
    }
    return true;
}
