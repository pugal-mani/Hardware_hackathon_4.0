#include "ds18b20.h"
#include <driver/gpio.h>
#include <esp_rom_sys.h>

static portMUX_TYPE owMux = portMUX_INITIALIZER_UNLOCKED;

#define OW_LOW()   gpio_set_level((gpio_num_t)_pin, 0)
#define OW_REL()   gpio_set_level((gpio_num_t)_pin, 1)   // open drain: released
#define OW_READ()  gpio_get_level((gpio_num_t)_pin)

bool Ds18b20::begin(int pin) {
  _pin = pin;
  gpio_config_t c = {};
  c.pin_bit_mask = 1ULL << pin;
  c.mode = GPIO_MODE_INPUT_OUTPUT_OD;
  c.pull_up_en = GPIO_PULLUP_ENABLE;     // weak internal pull-up as a backup
  c.pull_down_en = GPIO_PULLDOWN_DISABLE;
  c.intr_type = GPIO_INTR_DISABLE;
  gpio_config(&c);
  OW_REL();
  delay(2);
  _present = reset();
  return _present;
}

bool Ds18b20::reset() {
  OW_LOW();
  esp_rom_delay_us(480);
  portENTER_CRITICAL(&owMux);
  OW_REL();
  esp_rom_delay_us(70);
  bool presence = OW_READ() == 0;
  portEXIT_CRITICAL(&owMux);
  esp_rom_delay_us(410);
  return presence;
}

void Ds18b20::writeBit(uint8_t b) {
  portENTER_CRITICAL(&owMux);
  OW_LOW();
  if (b) { esp_rom_delay_us(6);  OW_REL(); esp_rom_delay_us(64); }
  else   { esp_rom_delay_us(60); OW_REL(); esp_rom_delay_us(10); }
  portEXIT_CRITICAL(&owMux);
}

uint8_t Ds18b20::readBit() {
  portENTER_CRITICAL(&owMux);
  OW_LOW();
  esp_rom_delay_us(3);
  OW_REL();
  esp_rom_delay_us(10);
  uint8_t b = OW_READ();
  portEXIT_CRITICAL(&owMux);
  esp_rom_delay_us(53);
  return b;
}

void Ds18b20::writeByte(uint8_t v) {
  for (int i = 0; i < 8; i++) { writeBit(v & 1); v >>= 1; }
}

uint8_t Ds18b20::readByte() {
  uint8_t v = 0;
  for (int i = 0; i < 8; i++) v |= readBit() << i;
  return v;
}

uint8_t Ds18b20::crc8(const uint8_t* d, uint8_t n) {   // Dallas/Maxim CRC-8
  uint8_t crc = 0;
  while (n--) {
    uint8_t in = *d++;
    for (int i = 0; i < 8; i++) {
      uint8_t mix = (crc ^ in) & 1;
      crc >>= 1;
      if (mix) crc ^= 0x8C;
      in >>= 1;
    }
  }
  return crc;
}

bool Ds18b20::startConversion() {
  if (_pin < 0 || !reset()) { _present = false; return false; }
  _present = true;
  writeByte(0xCC);   // Skip ROM (single device on the bus)
  writeByte(0x44);   // Convert T
  return true;
}

bool Ds18b20::readTempC(float& t) {
  if (_pin < 0 || !reset()) { _present = false; return false; }
  writeByte(0xCC);
  writeByte(0xBE);   // Read Scratchpad
  uint8_t sp[9];
  for (int i = 0; i < 9; i++) sp[i] = readByte();
  if (crc8(sp, 8) != sp[8]) return false;
  bool allFF = true;
  for (int i = 0; i < 9; i++) if (sp[i] != 0xFF) allFF = false;
  if (allFF) return false;
  int16_t raw = (int16_t)((sp[1] << 8) | sp[0]);
  t = raw / 16.0f;
  if (t == 85.0f) return false;      // power-on reset value, not a real reading
  return true;
}
