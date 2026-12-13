/*
 * mock/SoftwareSerial.h - imitatie pentru simularea pe PC (test_simulare.cpp).
 * Ca biblioteca reala (ArduinoCore-avr 1.8.8): constructorul activeaza pull-up-ul pe RX,
 * iar transmisia blocheaza programul ~1,04 ms pe octet (9600 baud).
 */
#ifndef MOCK_SOFTWARESERIAL_H
#define MOCK_SOFTWARESERIAL_H

#include "Arduino.h"

class SoftwareSerial : public Stream {
 public:
  SoftwareSerial(uint8_t receivePin, uint8_t transmitPin);
  void begin(long speed);
  int available() override;
  int read() override;
  size_t write(uint8_t c) override;
  size_t write(const uint8_t* buf, size_t n) override;
  using Print::write;
};

#endif  // MOCK_SOFTWARESERIAL_H
