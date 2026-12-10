#ifndef TIAI_VIEWFINDER_H
#define TIAI_VIEWFINDER_H
#include <stdbool.h>
#include <stdint.h>
#include "picojpeg/picojpeg.h"

enum { ViewWidth = 160, ViewHeight = 120 };
bool view_decode(uint8_t *pixels, pjpeg_need_bytes_callback_t read, void *context);
#endif
