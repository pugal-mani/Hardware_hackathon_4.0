#include "mpu6050_fifo.h"

// Register map (MPU-6000/6050 RM-MPU-6000A rev 4.2)
static const uint8_t R_SMPLRT_DIV   = 0x19;
static const uint8_t R_CONFIG       = 0x1A;
static const uint8_t R_GYRO_CONFIG  = 0x1B;
static const uint8_t R_ACCEL_CONFIG = 0x1C;
static const uint8_t R_FIFO_EN      = 0x23;
static const uint8_t R_INT_ENABLE   = 0x38;
static const uint8_t R_TEMP_OUT_H   = 0x41;
static const uint8_t R_USER_CTRL    = 0x6A;
static const uint8_t R_PWR_MGMT_1   = 0x6B;
static const uint8_t R_FIFO_COUNTH  = 0x72;
static const uint8_t R_FIFO_R_W     = 0x74;
static const uint8_t R_WHO_AM_I     = 0x75;

bool Mpu6050Fifo::write8(uint8_t reg, uint8_t val) {
  _w->beginTransmission(_addr);
  _w->write(reg);
  _w->write(val);
  return _w->endTransmission() == 0;
}

bool Mpu6050Fifo::read(uint8_t reg, uint8_t* buf, uint8_t n) {
  _w->beginTransmission(_addr);
  _w->write(reg);
  if (_w->endTransmission(false) != 0) return false;
  if (_w->requestFrom((uint16_t)_addr, (uint8_t)n) != n) return false;
  for (uint8_t i = 0; i < n; i++) buf[i] = _w->read();
  return true;
}

bool Mpu6050Fifo::begin(TwoWire& w, uint8_t addr, int rangeG, uint8_t dlpfCfg, uint16_t fsHz) {
  _w = &w;
  _addr = addr;
  if (!read(R_WHO_AM_I, &_who, 1)) return false;

  write8(R_PWR_MGMT_1, 0x80);            // device reset
  delay(100);
  write8(R_PWR_MGMT_1, 0x01);            // wake, clock = PLL gyro X
  delay(10);

  // With DLPF enabled the internal rate is 1 kHz: Fs = 1000 / (1 + div)
  uint8_t div = (fsHz >= 1000) ? 0 : (uint8_t)(1000 / fsHz - 1);
  write8(R_CONFIG, dlpfCfg & 0x07);
  write8(R_SMPLRT_DIV, div);
  write8(R_GYRO_CONFIG, 0x00);

  uint8_t afs;
  switch (rangeG) {
    case 2:  afs = 0; _lsbPerG = 16384.0f; break;
    case 8:  afs = 2; _lsbPerG = 4096.0f;  break;
    case 16: afs = 3; _lsbPerG = 2048.0f;  break;
    default: afs = 1; _lsbPerG = 8192.0f;  break;   // 4 g
  }
  write8(R_ACCEL_CONFIG, afs << 3);
  write8(R_INT_ENABLE, 0x10);            // FIFO overflow flag
  resetFifo();
  return true;
}

void Mpu6050Fifo::resetFifo() {
  write8(R_USER_CTRL, 0x00);             // FIFO off
  write8(R_FIFO_EN, 0x00);
  write8(R_USER_CTRL, 0x04);             // FIFO reset
  delay(1);
  write8(R_FIFO_EN, 0x08);               // accel X/Y/Z into FIFO (6 bytes/sample)
  write8(R_USER_CTRL, 0x40);             // FIFO enable
}

uint16_t Mpu6050Fifo::fifoCount() {
  uint8_t b[2];
  if (!read(R_FIFO_COUNTH, b, 2)) return 0;
  return ((uint16_t)b[0] << 8) | b[1];
}

uint16_t Mpu6050Fifo::readSamples(int16_t* xyz, uint16_t maxSamples) {
  uint16_t avail = fifoCount() / 6;
  if (avail > maxSamples) avail = maxSamples;
  uint16_t done = 0;
  const uint16_t CHUNK = 20;             // 120 bytes < 128-byte Wire buffer
  uint8_t buf[CHUNK * 6];
  while (done < avail) {
    uint16_t n = avail - done;
    if (n > CHUNK) n = CHUNK;
    if (!read(R_FIFO_R_W, buf, n * 6)) break;
    for (uint16_t i = 0; i < n; i++) {
      const uint8_t* p = &buf[i * 6];
      int16_t* o = &xyz[(done + i) * 3];
      o[0] = (int16_t)((p[0] << 8) | p[1]);
      o[1] = (int16_t)((p[2] << 8) | p[3]);
      o[2] = (int16_t)((p[4] << 8) | p[5]);
    }
    done += n;
  }
  return done;
}

float Mpu6050Fifo::dieTempC() {
  uint8_t b[2];
  if (!read(R_TEMP_OUT_H, b, 2)) return NAN;
  int16_t raw = (int16_t)((b[0] << 8) | b[1]);
  return raw / 340.0f + 36.53f;
}
