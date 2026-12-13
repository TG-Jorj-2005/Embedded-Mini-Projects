/*
 * mock/Wire.h - imitatie pentru simularea pe PC (test_simulare.cpp).
 * Doar ce foloseste arduino_uno.ino pentru a gasi ecranul; transferurile spre ecran
 * sunt simulate direct in mock/U8x8lib.h.
 */
#ifndef MOCK_WIRE_H
#define MOCK_WIRE_H

#include "Arduino.h"

class TwoWire {
 public:
  void begin();
  void setWireTimeout(uint32_t timeoutUs, bool resetLaTimeout);
  bool getWireTimeoutFlag();
  void clearWireTimeoutFlag();
  void beginTransmission(uint8_t adresa);
  uint8_t endTransmission();  // 0 = dispozitivul a raspuns, 2 = NACK la adresa
};

extern TwoWire Wire;

#endif  // MOCK_WIRE_H
