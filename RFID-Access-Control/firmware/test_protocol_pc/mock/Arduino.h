/*
 * mock/Arduino.h - imitatie MINIMALA a API-ului Arduino, folosita DOAR de simularea
 * pe PC (test_simulare.cpp). Nu este folosita la compilarea pentru placi.
 * Contine doar ce folosesc arduino_uno.ino si esp32/legatura.cpp.
 */
#ifndef MOCK_ARDUINO_H
#define MOCK_ARDUINO_H

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

typedef uint8_t byte;
#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define F(s) (s)
#define DEC 10
#define HEX 16
#define SERIAL_8N1 0x800001cUL

unsigned long millis();
void delay(unsigned long ms);
void pinMode(uint8_t pin, uint8_t mode);
void digitalWrite(uint8_t pin, uint8_t val);
long random(long minim, long maxim);
void tone(uint8_t pin, unsigned int frecventa);
int analogRead(uint8_t pin);
void delayMicroseconds(unsigned int us);
static const uint8_t SDA = 18;  // A4 pe Uno
static const uint8_t SCL = 19;  // A5 pe Uno
void noTone(uint8_t pin);

class Print {
 public:
  virtual ~Print() {}
  virtual size_t write(uint8_t c) = 0;
  virtual size_t write(const uint8_t* buf, size_t n) {
    for (size_t i = 0; i < n; i++) write(buf[i]);
    return n;
  }
  size_t print(const char* s) { return write((const uint8_t*)s, strlen(s)); }
  size_t print(char c) { return write((uint8_t)c); }
  size_t print(int v) { return printf("%d", v); }
  size_t print(unsigned int v) { return printf("%u", v); }
  size_t print(long v) { return printf("%ld", v); }
  size_t print(unsigned long v) { return printf("%lu", v); }
  size_t println() { return print("\n"); }
  size_t print(unsigned char v, int baza) { return printf(baza == HEX ? "%X" : "%u", v); }
  size_t println(unsigned char v, int baza) { return print(v, baza) + println(); }
  size_t println(const char* s) { return print(s) + println(); }
  size_t println(int v) { return print(v) + println(); }
  size_t println(unsigned int v) { return print(v) + println(); }
  size_t println(long v) { return print(v) + println(); }
  size_t println(unsigned long v) { return print(v) + println(); }
  size_t printf(const char* fmt, ...) __attribute__((format(printf, 2, 3))) {
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n < 0) return 0;
    return print(buf);
  }
};

class Stream : public Print {
 public:
  virtual int available() = 0;
  virtual int read() = 0;
};

// Folosit atat pentru consola (Serial), cat si pentru portul ESP32 spre Arduino (Serial2).
class HardwareSerial : public Stream {
 public:
  explicit HardwareSerial(int nr) : _nr(nr) {}
  void begin(unsigned long baud, uint32_t config = SERIAL_8N1, int8_t rxPin = -1,
             int8_t txPin = -1);
  int available() override;
  int read() override;
  size_t write(uint8_t c) override;
  size_t write(const uint8_t* buf, size_t n) override;
  using Print::write;

 private:
  int _nr;
};

extern HardwareSerial Serial;   // consola de depanare (comuna in simulare)
extern HardwareSerial Serial2;  // ESP32: UART2 spre Arduino

#endif  // MOCK_ARDUINO_H
