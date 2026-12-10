#pragma once

#include <cstdint>

void InitOLED();
void oledClear();
void oledPrintBig(uint8_t col, uint8_t page, const char *s);
void _show_oled(float value);