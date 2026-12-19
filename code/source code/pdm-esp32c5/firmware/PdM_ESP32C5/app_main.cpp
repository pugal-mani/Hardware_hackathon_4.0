// =============================================================================
//  app_main.cpp  -  Predictive-maintenance node for rotating machinery
//
//  Hardware : GLYPH C5 (ESP32-C5), MPU-6050, DRV5032 + magnet, DS18B20,
//             SSD1306 0.96" OLED, 16 x WS2812B ring, 5 V relay via BC847
//  Framework: Arduino-ESP32 core 3.3+ / 4.x  (ESP32-C5 support)
//  Libraries: OneWire, DallasTemperature, Adafruit NeoPixel, U8g2
//
//  Data flow
//   vibTask (prio 3): drains MPU-6050 FIFO every 20 ms -> 1024-sample window
//                     -> FFT + features -> hands VibResult to loop()
//   loop()          : RPM, temperature, health scoring, history, trend,
//                     relay logic, OLED, LED ring, web server
// =============================================================================
#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <Adafruit_NeoPixel.h>
#include <U8g2lib.h>
#include <atomic>

#include "config.h"
#include "pdm_types.h"
#include "app_state.h"
#include "mpu6050_fifo.h"
#include "vib_dsp.h"
#include "health.h"
#include "history.h"
#include "web_server.h"
#include "ds18b20.h"

AppState g;

// forward declarations
static void updateRpm();
static void vibTask(void*);
static void applyRelay();
static void updateRing();
static void updateOled();
static void startWifi();
static void updateTemperature();

// ---- peripherals -------------------------------------------------------------
static Mpu6050Fifo mpu;
static Ds18b20 ds18;
static Adafruit_NeoPixel ring(LED_COUNT, PIN_LED_RING, NEO_GRB + NEO_KHZ800);
static U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE, PIN_I2C_SCL, PIN_I2C_SDA);

// ---- RTOS objects -------------------------------------------------------------
static SemaphoreHandle_t i2cMutex;      // MPU and OLED share the bus
static SemaphoreHandle_t vibMutex;      // protects vibShared / vibNew
static VibResult vibShared;
static volatile bool vibNew = false;
static volatile float rpmForDsp = 0;
static std::atomic<uint32_t> fifoOvf{0};

// =============================================================================
//  Hall-effect tachometer
// =============================================================================
static portMUX_TYPE hallMux = portMUX_INITIALIZER_UNLOCKED;
static uint32_t hallLastUs = 0, hallPeriodSum = 0, hallPulses = 0, hallLastMs = 0;  // guarded by hallMux

static void IRAM_ATTR hallIsr() {
  uint32_t now = micros();
  uint32_t dt = now - hallLastUs;
  if (dt < HALL_MIN_PERIOD_US) return;          // debounce / noise
  portENTER_CRITICAL_ISR(&hallMux);
  if (hallLastUs != 0 && dt < 2000000UL) {      // ignore first edge after stop
    hallPeriodSum += dt;
    hallPulses++;
  }
  hallLastUs = now;
  hallLastMs = millis();
  portEXIT_CRITICAL_ISR(&hallMux);
}

static void updateRpm() {
  static float rpmEma = 0;
  uint32_t sum, cnt, lastMs;
  portENTER_CRITICAL(&hallMux);
  sum = hallPeriodSum; cnt = hallPulses; lastMs = hallLastMs;
  hallPeriodSum = 0; hallPulses = 0;
  portEXIT_CRITICAL(&hallMux);

  if (cnt > 0 && sum > 0) {
    float rpm = 60.0e6f * cnt / ((float)sum * HALL_PULSES_PER_REV);
    rpmEma = (rpmEma == 0) ? rpm : 0.7f * rpmEma + 0.3f * rpm;
  }
  if (millis() - lastMs > RPM_TIMEOUT_MS) {
    rpmEma = 0;
    portENTER_CRITICAL(&hallMux);
    hallLastUs = 0;
    portEXIT_CRITICAL(&hallMux);
  }
  g.rpm = rpmEma;
  rpmForDsp = rpmEma;
}

// =============================================================================
//  Vibration acquisition task
// =============================================================================
static int16_t acqBuf[VIB_N * 3];     // filling
static int16_t procBuf[VIB_N * 3];    // being analysed
static VibResult vibWork;

static void vibTask(void*) {
  uint16_t idx = 0;
  uint32_t seq = 0;
  static int16_t tmp[64 * 3];
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(20));
    bool windowReady = false;

    xSemaphoreTake(i2cMutex, portMAX_DELAY);
    uint16_t cnt = mpu.fifoCount();
    if (cnt >= 1020) {                       // 1024-byte FIFO full -> data lost
      mpu.resetFifo();
      idx = 0;
      fifoOvf++;
    } else {
      uint16_t want = cnt / 6;
      while (want > 0) {
        uint16_t n = mpu.readSamples(tmp, min<uint16_t>(want, 64));
        if (n == 0) break;
        for (uint16_t i = 0; i < n; i++) {
          memcpy(&acqBuf[idx * 3], &tmp[i * 3], 6);
          if (++idx == VIB_N) {
            memcpy(procBuf, acqBuf, sizeof procBuf);
            idx = 0;
            windowReady = true;
          }
        }
        want -= n;
      }
    }
    xSemaphoreGive(i2cMutex);

    if (windowReady) {
      dspAnalyze(procBuf, mpu.lsbPerG(), rpmForDsp, vibWork);
      vibWork.seq = ++seq;
      vibWork.t_ms = millis();
      xSemaphoreTake(vibMutex, portMAX_DELAY);
      vibShared = vibWork;
      vibNew = true;
      xSemaphoreGive(vibMutex);
    }
  }
}

// =============================================================================
//  Relay
// =============================================================================
static void applyRelay() {
  g.relayOut = g.relayManual || g.tripLatched;
  digitalWrite(PIN_RELAY, (g.relayOut == (bool)RELAY_ACTIVE_HIGH) ? HIGH : LOW);
}
void appSetRelay(bool on)    { g.relayManual = on; applyRelay(); }
void appAckTrip()            { if (g.health.status != ST_CRITICAL) g.tripLatched = false; applyRelay(); }
void appSetAutoTrip(bool on) { g.autoTrip = on; if (!on) g.tripLatched = false; applyRelay(); }
void appResetBaseline()      { healthResetBaseline(); }

// =============================================================================
//  LED ring  (gauge = health, colour = status; blue spinner while learning)
// =============================================================================
static void updateRing() {
  uint32_t t = millis();
  ring.clear();
  const HealthOut& h = g.health;
  if (!g.mpuOk) {                                   // sensor fault: red/off blink
    if ((t / 250) % 2) for (int i = 0; i < LED_COUNT; i += 2) ring.setPixelColor(i, 255, 0, 0);
  } else if (h.status == ST_STOPPED) {
    uint8_t b = 20 + 20 * sinf(t / 600.0f);         // breathing white dot
    ring.setPixelColor(0, b, b, b);
  } else if (h.learning && h.status != ST_CRITICAL) {
    int head = (t / 60) % LED_COUNT;                // blue comet
    for (int k = 0; k < 4; k++)
      ring.setPixelColor((head - k + LED_COUNT) % LED_COUNT, 0, 0, 255 >> (k * 2));
    int lit = (int)(h.learnPct * LED_COUNT / 100.0f);   // progress underlay
    for (int i = 0; i < lit; i++) if (!ring.getPixelColor(i)) ring.setPixelColor(i, 0, 0, 20);
  } else {
    uint32_t c = h.status == ST_NORMAL  ? ring.Color(0, 200, 0)
               : h.status == ST_WARNING ? ring.Color(255, 140, 0)
                                        : ring.Color(255, 0, 0);
    int lit = (int)ceilf(h.health * LED_COUNT / 100.0f);
    lit = constrain(lit, 1, LED_COUNT);
    bool blinkOff = (h.status == ST_CRITICAL) && ((t / 250) % 2);
    if (!blinkOff) for (int i = 0; i < lit; i++) ring.setPixelColor(i, c);
  }
  ring.show();
}

// =============================================================================
//  OLED  (3 pages, 3 s each)
// =============================================================================
static void updateOled() {
  if (!g.oledOk) return;
  static uint8_t page = 0;
  static uint32_t lastFlip = 0;
  if (millis() - lastFlip > 3000) { page = (page + 1) % 3; lastFlip = millis(); }

  const HealthOut& h = g.health;
  const VibResult& v = g.vib;
  char l[32];
  oled.clearBuffer();
  oled.setFont(u8g2_font_6x10_tf);
  snprintf(l, sizeof l, "%s%s", statusName(h.status), h.learning ? " (learn)" : "");
  oled.drawStr(0, 9, l);
  if (g.relayOut) oled.drawStr(104, 9, "RLY");
  oled.drawHLine(0, 12, 128);

  if (page == 0) {
    oled.setFont(u8g2_font_logisoso24_tn);
    snprintf(l, sizeof l, "%d", (int)lroundf(h.health));
    oled.drawStr(0, 44, l);
    oled.setFont(u8g2_font_6x10_tf);
    oled.drawStr(58, 26, "health %");
    snprintf(l, sizeof l, "ISO zone %c", h.isoZone ? h.isoZone : '-');
    oled.drawStr(58, 40, l);
    if (h.learning) snprintf(l, sizeof l, "baseline %d%%", (int)h.learnPct);
    else if (!isnan(g.etaHours)) snprintf(l, sizeof l, "zone D in ~%.0f h", g.etaHours);
    else snprintf(l, sizeof l, "anomaly z %.1f", h.anomaly);
    oled.drawStr(0, 62, l);
  } else if (page == 1) {
    snprintf(l, sizeof l, "Vel  %5.2f mm/s", v.vel_mms);           oled.drawStr(0, 26, l);
    snprintf(l, sizeof l, "Acc  %5.0f mg rms", v.acc_rms_g * 1000); oled.drawStr(0, 38, l);
    snprintf(l, sizeof l, "Kurt %4.1f Crest %4.1f", v.kurt, v.crest); oled.drawStr(0, 50, l);
    snprintf(l, sizeof l, "Peak %5.1f Hz", v.dom_hz);              oled.drawStr(0, 62, l);
  } else {
    snprintf(l, sizeof l, "Speed %5.0f rpm", g.rpm);               oled.drawStr(0, 26, l);
    if (isnan(g.tempC)) snprintf(l, sizeof l, "Temp  -- (no probe)");
    else snprintf(l, sizeof l, "Temp  %5.1f C", g.tempC);
    oled.drawStr(0, 38, l);
    snprintf(l, sizeof l, "%s", g.apMode ? "AP " AP_SSID : "WiFi STA");
    oled.drawStr(0, 50, l);
    oled.drawStr(0, 62, g.ip.c_str());
  }
  xSemaphoreTake(i2cMutex, portMAX_DELAY);
  oled.sendBuffer();
  xSemaphoreGive(i2cMutex);
}

// =============================================================================
//  Wi-Fi
// =============================================================================
static void startWifi() {
  WiFi.persistent(false);
  bool sta = strlen(WIFI_SSID) > 0;
  if (sta) {
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(MDNS_HOSTNAME);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    Serial.printf("[wifi] connecting to %s", WIFI_SSID);
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < WIFI_CONNECT_TIMEOUT_MS) {
      delay(250);
      Serial.print('.');
    }
    Serial.println();
  }
  if (sta && WiFi.status() == WL_CONNECTED) {
    WiFi.setAutoReconnect(true);
    g.apMode = false;
    g.ip = WiFi.localIP().toString();
  } else {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_SSID, AP_PASS);
    g.apMode = true;
    g.ip = WiFi.softAPIP().toString();
  }
  if (MDNS.begin(MDNS_HOSTNAME)) MDNS.addService("http", "tcp", 80);
  Serial.printf("[wifi] %s mode, dashboard: http://%s/  (or http://%s.local/)\n",
                g.apMode ? "AP" : "STA", g.ip.c_str(), MDNS_HOSTNAME);
}

// =============================================================================
//  Temperature (non-blocking DS18B20 conversion)
// =============================================================================
static void updateTemperature() {
  static uint32_t tReq = 0;
  static bool pending = false;
  static uint8_t fails = 0;
  if (!pending) {
    if (millis() - tReq < 2000) return;      // one reading every ~2 s
    pending = ds18.startConversion();
    tReq = millis();
    if (!pending && ++fails >= 3) g.tempC = NAN;
  } else if (millis() - tReq >= 800) {       // 12-bit conversion = 750 ms
    float t;
    if (ds18.readTempC(t) && t > -55 && t < 125) {
      fails = 0;
      g.tempC = t;
    } else if (++fails >= 3) {
      g.tempC = NAN;
    }
    pending = false;
    tReq = millis();
  }
}

// =============================================================================
//  setup / loop
// =============================================================================
void setup() {
  // Relay off first thing (10k base pull-down keeps it off during boot too)
  pinMode(PIN_RELAY, OUTPUT);
  digitalWrite(PIN_RELAY, RELAY_ACTIVE_HIGH ? LOW : HIGH);

  Serial.begin(115200);
  delay(300);
  Serial.println("\n=== ESP32-C5 Predictive Maintenance node ===");

  ring.begin();
  ring.setBrightness(LED_BRIGHTNESS);
  ring.clear();
  ring.show();

  i2cMutex = xSemaphoreCreateMutex();
  vibMutex = xSemaphoreCreateMutex();

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_CLOCK_HZ);
  Wire.setTimeOut(20);

  g.mpuOk = mpu.begin(Wire, MPU_ADDR, VIB_RANGE_G, VIB_DLPF_CFG, VIB_FS_HZ);
  g.mpuWho = mpu.whoAmI();
  Serial.printf("[mpu] %s, WHO_AM_I=0x%02X\n", g.mpuOk ? "OK" : "NOT FOUND", g.mpuWho);

#if OLED_ENABLED
  oled.setI2CAddress(OLED_ADDR << 1);
  oled.setBusClock(I2C_CLOCK_HZ);
  Wire.beginTransmission(OLED_ADDR);
  g.oledOk = (Wire.endTransmission() == 0) && oled.begin();
  Serial.printf("[oled] %s\n", g.oledOk ? "OK" : "not found");
  if (g.oledOk) {
    oled.clearBuffer();
    oled.setFont(u8g2_font_6x10_tf);
    oled.drawStr(0, 12, "PdM node ESP32-C5");
    oled.drawStr(0, 30, "starting Wi-Fi...");
    oled.sendBuffer();
  }
#endif

  Serial.printf("[ds18b20] %s\n", ds18.begin(PIN_ONEWIRE) ? "OK" : "not found");

  pinMode(PIN_HALL, INPUT_PULLUP);      // external 10k pull-up as well
  attachInterrupt(digitalPinToInterrupt(PIN_HALL), hallIsr, HALL_ACTIVE_EDGE);

#if PIN_VBAT_ADC >= 0
  analogReadResolution(12);
#endif

  dspInit();
  healthBegin();
  applyRelay();
  startWifi();
  webBegin();

  if (g.mpuOk) xTaskCreate(vibTask, "vib", 6144, nullptr, 3, nullptr);

#if SERIAL_CSV_LOG
  Serial.println("csv,seq,vel_mms,acc_mg,kurt,crest,dom_hz,rpm,temp_c,health,status");
#endif
}

void loop() {
  static uint32_t tRpm = 0, tTemp = 0, tRing = 0, tOled = 0, tHist = 0;
  static double accVel = 0, accHealth = 0;
  static uint32_t accN = 0;
  uint32_t now = millis();

  webLoop();

  if (now - tRpm >= 500)  {
    tRpm = now;
    updateRpm();
    if (!g.apMode && WiFi.status() == WL_CONNECTED) g.ip = WiFi.localIP().toString();
  }
  if (now - tTemp >= 100) { tTemp = now; updateTemperature(); }

#if PIN_VBAT_ADC >= 0
  static uint32_t tVbat = 0;
  if (now - tVbat >= 5000) { tVbat = now; g.vbat = analogReadMilliVolts(PIN_VBAT_ADC) / 1000.0f * VBAT_DIVIDER; }
#endif

  // ---- new vibration window -> health ----------------------------------------
  if (vibNew) {
    xSemaphoreTake(vibMutex, portMAX_DELAY);
    g.vib = vibShared;
    vibNew = false;
    xSemaphoreGive(vibMutex);
    g.vibValid = true;
    g.fifoOverflows = fifoOvf;

    healthUpdate(g.vib, g.rpm, g.tempC, g.health);

    if (g.autoTrip && g.health.status == ST_CRITICAL) g.tripLatched = true;
    applyRelay();

    if (g.health.running) { accVel += g.vib.vel_mms; accHealth += g.health.health; accN++; }

#if SERIAL_CSV_LOG
    Serial.printf("csv,%lu,%.3f,%.1f,%.2f,%.2f,%.1f,%.0f,%.1f,%.1f,%s\n",
                  (unsigned long)g.vib.seq, g.vib.vel_mms, g.vib.acc_rms_g * 1000, g.vib.kurt,
                  g.vib.crest, g.vib.dom_hz, g.rpm, g.tempC, g.health.health,
                  statusName(g.health.status));
#endif
  }

  // ---- history + trend / time-to-alarm ---------------------------------------
  if (now - tHist >= HISTORY_PERIOD_S * 1000UL) {
    tHist = now;
    float vel = accN ? accVel / accN : 0;
    float hl  = accN ? accHealth / accN : g.health.health;
    uint8_t st = accN ? g.health.status : ST_STOPPED;
    historyAdd(vel, g.tempC, g.rpm, hl, st);
    accVel = accHealth = 0;
    accN = 0;

    float slope, eta;
    if (historyTrend(180, slope, eta)) {      // last 30 min of running data
      g.trendSlope = slope;
      g.etaHours = eta;
      healthSetTrend(!isnan(eta) && eta < 72.0f && slope > 0.05f);
    }
  }

  if (now - tRing >= 50)  { tRing = now; updateRing(); }
  if (now - tOled >= 500) { tOled = now; updateOled(); }

  delay(2);
}
