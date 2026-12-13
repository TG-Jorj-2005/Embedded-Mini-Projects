/*
 * mock/U8x8lib.h - imitatie pentru simularea pe PC (test_simulare.cpp).
 * Tine minte textul de pe ecran (textul mic rand cu rand, textul mare separat) si
 * avanseaza ceasul simulat cat ar dura fiecare transfer I2C la 400 kHz.
 */
#ifndef MOCK_U8X8LIB_H
#define MOCK_U8X8LIB_H

#include "Arduino.h"

extern const uint8_t u8x8_font_chroma48medium8_r[];

class U8X8 {
 public:
  void setI2CAddress(uint8_t adresaDeplasata);
  bool begin();
  void setFont(const uint8_t* font);
  void clearLine(uint8_t y);
  void drawString(uint8_t x, uint8_t y, const char* s);
  void draw2x2String(uint8_t x, uint8_t y, const char* s);
};

class U8X8_SSD1306_128X64_NONAME_HW_I2C : public U8X8 {};
class U8X8_SH1106_128X64_NONAME_HW_I2C : public U8X8 {};

#endif  // MOCK_U8X8LIB_H
