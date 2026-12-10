#include "viewfinder.h"
#include <string.h>

static uint8_t clipEdge(int edge, int limit) {
    return edge < 0 ? 0 : edge > limit ? limit : edge;
}

bool view_decode(uint8_t *pixels, pjpeg_need_bytes_callback_t read, void *context) {
    // A reduced JPEG contributes one pixel per 8x8 source block. Reuse the
    // horizontal edges across every MCU row instead of dividing per pixel.
    static uint8_t xEdges[4096 / 8 + 1];
    pjpeg_image_info_t info;
    if (pjpeg_decode_init(&info, read, context, 1) || info.m_width <= 0 ||
        info.m_height <= 0 || info.m_width > 4096 || info.m_height > 4096) return false;
    int width = ViewWidth, height = (long)info.m_height * width / info.m_width;
    if (height < ViewHeight) {
        height = ViewHeight;
        width = (long)info.m_width * height / info.m_height;
    }
    if (!width || !height) return false;
    const int left = (ViewWidth - width) / 2, top = (ViewHeight - height) / 2;
    const int blocksX = info.m_MCUWidth / 8, blocksY = info.m_MCUHeight / 8;
    const int columns = info.m_MCUSPerRow * blocksX;
    if (columns > 4096 / 8 || blocksY > 2) return false;
    for (int x = 0; x <= columns; ++x)
        xEdges[x] = clipEdge((long)x * 8 * width / info.m_width + left, ViewWidth);
    memset(pixels, 0, ViewWidth * ViewHeight);
    for (int my = 0; my < info.m_MCUSPerCol; ++my) {
        uint8_t yEdges[3];
        for (int by = 0; by <= blocksY; ++by) {
            int y = my * info.m_MCUHeight + by * 8;
            yEdges[by] = clipEdge((long)y * height / info.m_height + top, ViewHeight);
        }
        for (int mx = 0; mx < info.m_MCUSPerRow; ++mx) {
            if (pjpeg_decode_mcu()) return false;
            for (int by = 0; by < blocksY; ++by) {
                const int y0 = yEdges[by], y1 = yEdges[by + 1];
                if (y0 >= y1) continue;
                for (int bx = 0; bx < blocksX; ++bx) {
                    const int column = mx * blocksX + bx;
                    const int x0 = xEdges[column], x1 = xEdges[column + 1];
                    if (x0 >= x1) continue;
                    const int offset = by * 128 + bx * 64;
                    uint8_t r = info.m_pMCUBufR[offset];
                    uint8_t g = info.m_comps == 1 ? r : info.m_pMCUBufG[offset];
                    uint8_t b = info.m_comps == 1 ? r : info.m_pMCUBufB[offset];
                    uint8_t color = (r & 0xe0) | ((g >> 3) & 0x1c) | (b >> 6);
                    for (int row = y0; row < y1; ++row)
                        memset(pixels + row * ViewWidth + x0, color, x1 - x0);
                }
            }
        }
    }
    return true;
}
