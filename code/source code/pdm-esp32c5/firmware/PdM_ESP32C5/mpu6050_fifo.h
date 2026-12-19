// =============================================================================
//  mpu6050_fifo.h  -  Minimal MPU-6050 driver using the on-chip FIFO so the
//  sample clock comes from the sensor (jitter-free 1 kHz), not from software.
// =============================================================================
#pragma once
#include <Arduino.h>
#include <Wire.h>

class Mpu6050Fifo {
 public:
  // Returns false if the device does not answer. whoAmI is reported for
  // diagnostics (genuine = 0x68; many clones return 0x70, 0x72 or 0x98).
  bool begin(TwoWire& w, uint8_t addr, int rangeG, uint8_t dlpfCfg, uint16_t fsHz);
  uint8_t whoAmI() const { return _who; }
  float   lsbPerG() const { return _lsbPerG; }

  void     resetFifo();
  uint16_t fifoCount();              // bytes waiting
  // Reads up to maxSamples accel triplets from FIFO. Returns samples read.
  uint16_t readSamples(int16_t* xyz, uint16_t maxSamples);
  float    dieTempC();

 private:
  bool    write8(uint8_t reg, uint8_t val);
  bool    read(uint8_t reg, uint8_t* buf, uint8_t n);
  TwoWire* _w = nullptr;
  uint8_t  _addr = 0x68;
  uint8_t  _who = 0;
  float    _lsbPerG = 8192.0f;
};
