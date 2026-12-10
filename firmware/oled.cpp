#include "ch.h"
#include "hal.h"


#define OLED_ADDR 0x3C   // adres 7-bitowy, tak jak chce ChibiOS

// I2C1 na PA9 (SCL) / PA10 (SDA), AF4
// timing dla I2CCLK = 8 MHz (HSI), 100 kHz; dla 400 kHz użyj 0x00310309
static const I2CConfig i2ccfg = {
  0x10420F13,
  0,
  0
};

// czcionka 5x7: cyfry + kilka znaków (kolumny, LSB u góry)
static const uint8_t FONT[][5] = {
  {0x3E,0x51,0x49,0x45,0x3E}, // 0
  {0x00,0x42,0x7F,0x40,0x00}, // 1
  {0x42,0x61,0x51,0x49,0x46}, // 2
  {0x21,0x41,0x45,0x4B,0x31}, // 3
  {0x18,0x14,0x12,0x7F,0x10}, // 4
  {0x27,0x45,0x45,0x45,0x39}, // 5
  {0x3C,0x4A,0x49,0x49,0x30}, // 6
  {0x01,0x71,0x09,0x05,0x03}, // 7
  {0x36,0x49,0x49,0x49,0x36}, // 8
  {0x06,0x49,0x49,0x29,0x1E}, // 9
  {0x08,0x08,0x08,0x08,0x08}, // -
  {0x00,0x60,0x60,0x00,0x00}, // .
  {0x00,0x36,0x36,0x00,0x00}, // :
  {0x00,0x00,0x00,0x00,0x00}, // spacja
};

static void oledCmd(uint8_t c) {
  uint8_t tx[2] = { 0x00, c };
  i2cMasterTransmitTimeout(&I2CD1, OLED_ADDR, tx, 2, nullptr, 0, TIME_MS2I(10));
}

static void oledData(const uint8_t *d, uint8_t n) {
  uint8_t tx[17];
  if (n > 16) n = 16;
  tx[0] = 0x40;
  for (uint8_t i = 0; i < n; i++) tx[i + 1] = d[i];
  i2cMasterTransmitTimeout(&I2CD1, OLED_ADDR, tx, n + 1, nullptr, 0, TIME_MS2I(10));
}

// SH1106 ma 132 kolumny w RAM, widoczne zaczynają się od kolumny 2
static void oledSetPos(uint8_t col, uint8_t page) {
  col += 2;
  oledCmd(0xB0 | page);
  oledCmd(col & 0x0F);
  oledCmd(0x10 | (col >> 4));
}

void oledClear() {
  uint8_t z[16] = {0};
  for (uint8_t p = 0; p < 8; p++) {
    oledSetPos(0, p);
    for (uint8_t i = 0; i < 8; i++) oledData(z, 16);
  }
}

void InitOLED() {

palSetPadMode(GPIOA, 4, PAL_MODE_OUTPUT_PUSHPULL);

palSetPad(GPIOA, 4);

  palSetPadMode(GPIOA, 9,  PAL_MODE_ALTERNATE(4) | PAL_STM32_OTYPE_OPENDRAIN | PAL_STM32_OSPEED_HIGHEST);
  palSetPadMode(GPIOA, 10, PAL_MODE_ALTERNATE(4) | PAL_STM32_OTYPE_OPENDRAIN | PAL_STM32_OSPEED_HIGHEST);

  i2cStart(&I2CD1, &i2ccfg);
  chThdSleepMilliseconds(100);   // czas na start wyświetlacza

  static const uint8_t init[] = {
    0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40,
    0xAD, 0x8B,             // DC-DC on (SH1106)
    0xA1, 0xC8,             // orientacja (A0/C0 jeśli obraz do góry nogami)
    0xDA, 0x12, 0x81, 0x7F, 0xD9, 0x22, 0xDB, 0x35,
    0xA4, 0xA6, 0xAF
  };
  for (uint8_t i = 0; i < sizeof(init); i++) oledCmd(init[i]);



}

static int8_t glyph(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c == '-') return 10;
  if (c == '.') return 11;
  if (c == ':') return 12;
  return 13;
}

// tekst 2x (zajmuje 2 strony), col w pikselach, page 0..6
void oledPrintBig(uint8_t col, uint8_t page, const char *s) {
  for (; *s; s++) {
    const uint8_t *g = FONT[glyph(*s)];
    uint8_t lo[12], hi[12];
    for (uint8_t i = 0; i < 5; i++) {
      uint16_t w = 0;
      for (uint8_t b = 0; b < 8; b++)
        if (g[i] & (1 << b)) w |= (3u << (2 * b));
      lo[2 * i] = lo[2 * i + 1] = w & 0xFF;
      hi[2 * i] = hi[2 * i + 1] = w >> 8;
    }
    lo[10] = lo[11] = hi[10] = hi[11] = 0;
    oledSetPos(col, page);     oledData(lo, 12);
    oledSetPos(col, page + 1); oledData(hi, 12);
    col += 12;
  }
}
void _show_oled(float value) {
  char buf[8];
  int v = (int)(value * 10.0f + 0.5f);   // np. 14.7 -> 147
  if (v < 0) v = 0;
  if (v > 999) v = 999;

  uint8_t n = 0;
  if (v >= 100) buf[n++] = '0' + (v / 100);
  buf[n++] = '0' + ((v / 10) % 10);
  buf[n++] = '.';
  buf[n++] = '0' + (v % 10);
  buf[n] = 0;

  oledPrintBig(10, 3, buf);
}