#pragma once
#include "FreeRTOS.h"
inline bool mockLockFails = false;
inline SemaphoreHandle_t xSemaphoreCreateMutex() { return new int(1); }
inline int xSemaphoreTake(SemaphoreHandle_t, uint32_t) { return mockLockFails ? 0 : pdTRUE; }
inline void xSemaphoreGive(SemaphoreHandle_t) {}
