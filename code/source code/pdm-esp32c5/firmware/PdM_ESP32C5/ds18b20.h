// =============================================================================
//  ds18b20.h  -  Small 1-Wire driver for a single DS18B20 on the bus.
//  Written for the ESP32-C5 because the OneWire Arduino library (2.3.8) does
//  not build for it yet. Uses ESP-IDF GPIO calls in open-drain mode with an
//  external 2.2k-4.7k pull-up to 3V3.
// =============================================================================
#pragma once
#include <Arduino.h>

class Ds18b20 {
 public:
  bool begin(int pin);          // true if a device answered the reset pulse
  bool present() const { return _present; }
  bool startConversion();       // Skip ROM + Convert T (12-bit: 750 ms)
  bool readTempC(float& t);     // Skip ROM + Read Scratchpad, CRC checked
 private:
  bool    reset();
  void    writeBit(uint8_t b);
  uint8_t readBit();
  void    writeByte(uint8_t v);
  uint8_t readByte();
  static uint8_t crc8(const uint8_t* d, uint8_t n);
  int  _pin = -1;
  bool _present = false;
};
