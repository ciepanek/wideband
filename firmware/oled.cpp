#include "ch.h"
#include "hal.h"
#include "oled_logo.h"
#include <cstring>
#include "status.h"
using namespace wbo;


#define OLED_ADDR 0x3C   // adres 7-bitowy, tak jak chce ChibiOS

#define FW_VER "1.1"

// I2C1 na PA9 (SCL) / PA10 (SDA), AF4
// timing dla I2CCLK = 8 MHz (HSI), 100 kHz; dla 400 kHz użyj 0x00310309
static const I2CConfig i2ccfg = {
  0x10420F13,
  0,
  0
};

// czcionka 5x7: cyfry, znaki, A-Z (kolumny, LSB u góry)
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
  {0x08,0x08,0x08,0x08,0x08}, // - (10)
  {0x00,0x60,0x60,0x00,0x00}, // . (11)
  {0x00,0x36,0x36,0x00,0x00}, // : (12)
  {0x00,0x00,0x00,0x00,0x00}, // spacja (13)
  {0x7C,0x12,0x11,0x12,0x7C}, // A (14)
  {0x7F,0x49,0x49,0x49,0x36}, // B
  {0x3E,0x41,0x41,0x41,0x22}, // C
  {0x7F,0x41,0x41,0x22,0x1C}, // D
  {0x7F,0x49,0x49,0x49,0x41}, // E
  {0x7F,0x09,0x09,0x09,0x01}, // F
  {0x3E,0x41,0x49,0x49,0x7A}, // G
  {0x7F,0x08,0x08,0x08,0x7F}, // H
  {0x00,0x41,0x7F,0x41,0x00}, // I
  {0x20,0x40,0x41,0x3F,0x01}, // J
  {0x7F,0x08,0x14,0x22,0x41}, // K
  {0x7F,0x40,0x40,0x40,0x40}, // L
  {0x7F,0x02,0x0C,0x02,0x7F}, // M
  {0x7F,0x04,0x08,0x10,0x7F}, // N
  {0x3E,0x41,0x41,0x41,0x3E}, // O
  {0x7F,0x09,0x09,0x09,0x06}, // P
  {0x3E,0x41,0x51,0x21,0x5E}, // Q
  {0x7F,0x09,0x19,0x29,0x46}, // R
  {0x46,0x49,0x49,0x49,0x31}, // S
  {0x01,0x01,0x7F,0x01,0x01}, // T
  {0x3F,0x40,0x40,0x40,0x3F}, // U
  {0x1F,0x20,0x40,0x20,0x1F}, // V
  {0x3F,0x40,0x38,0x40,0x3F}, // W
  {0x63,0x14,0x08,0x14,0x63}, // X
  {0x07,0x08,0x70,0x08,0x07}, // Y
  {0x61,0x51,0x49,0x45,0x43}, // Z (39)
};

static int8_t glyph(char c) {
  if (c >= 'a' && c <= 'z') c -= 32;          // małe -> wielkie
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'Z') return 14 + (c - 'A');
  switch (c) {
    case '-': return 10;
    case '.': return 11;
    case ':': return 12;
    default:  return 13;   // spacja
  }
}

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

static void oledDrawBitmap(uint8_t col, const uint8_t *bmp, uint8_t w) {
  for (uint8_t p = 0; p < 8; p++) {
    oledSetPos(col, p);
    const uint8_t *row = bmp + p * w;
    uint8_t left = w;
    while (left) {
      uint8_t n = left > 16 ? 16 : left;
      oledData(row, n);
      row += n;
      left -= n;
    }
  }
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

// tekst 1x (1 strona, 6 px na znak)
static void oledPrintSmall(uint8_t col, uint8_t page, const char *s) {
  oledSetPos(col, page);
  for (; *s; s++) {
    const uint8_t *g = FONT[glyph(*s)];
    uint8_t b[6] = { g[0], g[1], g[2], g[3], g[4], 0 };
    oledData(b, 6);
  }
}

static void oledCenterBig(uint8_t page, const char *s) {
  oledPrintBig((128 - 12 * strlen(s)) / 2, page, s);
}

static void oledCenterSmall(uint8_t page, const char *s) {
  oledPrintSmall((128 - 6 * strlen(s)) / 2, page, s);
}

static void drawInfoScreen() {
  oledCenterBig(1, "WIDEBAND");        // wiersze 8-23
  oledCenterSmall(3, "CONTROLLER");      // wiersze 24-39
  oledCenterSmall(6, "WWW.MADMOD.PL"); // wiersze 48-55
  oledPrintSmall(128 - 6 * strlen("LSU 4.9         V" FW_VER), 7, "LSU 4.9         V" FW_VER); 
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


oledClear();
oledDrawBitmap(LOGO_COL, LOGO, LOGO_W);
chThdSleepMilliseconds(1500);
oledClear();
drawInfoScreen();
chThdSleepMilliseconds(1500);
oledClear();

}

// Wpisuje tekst w pole o stałej szerokości 9 znaków (dopełnia spacjami),
// więc nowy napis całkowicie nadpisuje stary.
static void putLine(uint8_t page, const char *s) {
  char b[10];
  uint8_t i = 0;
  for (; i < 9 && s[i]; i++) b[i] = s[i];
  for (; i < 9; i++) b[i] = ' ';
  b[9] = 0;
  oledPrintBig(10, page, b);
}

static const char *statusText(Status s) {
  switch (s) {
    case Status::Preheat:         return "PREHEAT..";
    case Status::Warmup:          return "WARMUP...";
    case Status::SensorDidntHeat: return "NO HEAT";
    case Status::SensorOverheat:  return "OVERHEAT";
    case Status::SensorUnderheat: return "UNDERHEAT";
    default:                      return "";
  }
}

void _show_oled(float lambda) {
  static int lastKey = -100;   // co jest teraz na ekranie
  Status st = GetCurrentStatus(0);

  // Każdy stan inny niż normalna praca: pokaż status zamiast AFR/LAM
  if (st != Status::RunningClosedLoop) {
    int key = 1000 + (int)st;
    if (key == lastKey) return;
    lastKey = key;

    putLine(2, statusText(st));

    char e[9] = "";
    if (isStatusError(st)) {            // kod błędu = liczba mignięć diody
      e[0] = 'E'; e[1] = 'R'; e[2] = 'R'; e[3] = ' ';
      e[4] = '0' + (int)st;
      e[5] = 0;
    }
    putLine(5, e);
    return;
  }

  // Normalna praca: AFR i LAM
  int v = (!(lambda >= 0.0f) || lambda > 9.99f) ? -1 : (int)(lambda * 100.0f + 0.5f);
  if (v == lastKey) return;
  lastKey = v;

  char l1[10] = "AFR: --.-";
  char l2[10] = "LAM: -.--";

  if (v >= 0) {
    int a = (int)(lambda * 147.0f + 0.5f);   // AFR * 10
    if (a > 999) a = 999;
    l1[5] = (a >= 100) ? ('0' + a / 100) : ' ';
    l1[6] = '0' + (a / 10) % 10;
    l1[7] = '.';
    l1[8] = '0' + a % 10;

    l2[5] = '0' + v / 100;
    l2[6] = '.';
    l2[7] = '0' + (v / 10) % 10;
    l2[8] = '0' + v % 10;
  }

  oledPrintBig(10, 2, l1);
  oledPrintBig(10, 5, l2);
}




