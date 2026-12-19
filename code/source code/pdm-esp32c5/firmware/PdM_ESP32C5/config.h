// =============================================================================
//  config.h  -  All user-tunable settings for the ESP32-C5 Predictive
//               Maintenance node. Edit this file only; the rest of the code
//               reads everything from here.
// =============================================================================
#pragma once

// ----------------------------------------------------------------------------
// Wi-Fi
//   Leave WIFI_SSID empty ("") to run as a stand-alone access point.
//   If the station connection fails within WIFI_CONNECT_TIMEOUT_MS the node
//   falls back to its own access point so the dashboard is always reachable.
// ----------------------------------------------------------------------------
#define WIFI_SSID               ""
#define WIFI_PASS               ""
#define WIFI_CONNECT_TIMEOUT_MS 15000
#define AP_SSID                 "PdM-C5"
#define AP_PASS                 "pdm12345"      // min 8 chars
#define MDNS_HOSTNAME           "pdm-c5"        // -> http://pdm-c5.local

// ----------------------------------------------------------------------------
// Pin map for the PCBCupid GLYPH C5. I2C uses the board's default SDA/SCL
//   (GPIO4/5, as in the Arduino core's GLYPH C5 variant). The rest are
//   ESP32-C5 general-purpose pins that avoid strapping pins (2,3,7,25-28),
//   USB (13/14), UART0 (11/12), GPIO0 (on-board LED) and flash/PSRAM pins.
//   Check them against the silkscreen of your board.
// ----------------------------------------------------------------------------
#define PIN_I2C_SDA     4       // MPU-6050 + SSD1306 OLED (shared bus)
#define PIN_I2C_SCL     5
#define PIN_ONEWIRE     10      // DS18B20 data, 2.2k pull-up to 3V3
#define PIN_HALL        8       // DRV5032 output, 10k pull-up to 3V3
#define PIN_LED_RING    9       // WS2812B ring DIN
#define PIN_RELAY       6       // -> 2.2k -> BC847 base (10k base-emitter pull-down)
#define PIN_VBAT_ADC    -1      // ADC-capable GPIO (1-6) with a battery divider;
                                // -1 disables battery reading
#define VBAT_DIVIDER    2.0f    // Vbat = Vadc * VBAT_DIVIDER

// ----------------------------------------------------------------------------
// I2C devices
// ----------------------------------------------------------------------------
#define I2C_CLOCK_HZ    400000
#define MPU_ADDR        0x68    // AD0 low. Use 0x69 if AD0 is tied high
#define OLED_ADDR       0x3C
#define OLED_ENABLED    1

// ----------------------------------------------------------------------------
// Vibration acquisition (MPU-6050 hardware FIFO, sensor-clocked sampling)
//   Fs = 1 kHz, DLPF = 184 Hz  -> usable band ~2 .. 180 Hz
//   N  = 1024  -> ~1.02 s window, 0.98 Hz FFT resolution
// ----------------------------------------------------------------------------
#define VIB_FS_HZ       1000
#define VIB_N           1024            // must be a power of two
#define VIB_RANGE_G     4               // 2, 4, 8 or 16
#define VIB_DLPF_CFG    1               // 1 = 184 Hz accel bandwidth
#define VEL_BAND_LO_HZ  10.0f           // ISO 10816 velocity band
#define VEL_BAND_HI_HZ  500.0f
#define SPECTRUM_BINS   256             // bins sent to dashboard (decimated by max)

// ----------------------------------------------------------------------------
// Speed (DRV5032 + magnet on the shaft)
// ----------------------------------------------------------------------------
#define HALL_PULSES_PER_REV   1
#define HALL_ACTIVE_EDGE      FALLING   // DRV5032 pulls low when magnet present
#define HALL_MIN_PERIOD_US    1000      // debounce, limits to 60,000 RPM
#define RPM_TIMEOUT_MS        3000      // no pulse for this long -> 0 RPM

// ----------------------------------------------------------------------------
// Machine state detection: below this the machine is considered stopped and
// the baseline learner / anomaly scoring are paused.
// ----------------------------------------------------------------------------
#define RUNNING_VEL_MMS       0.5f      // MPU-6050 noise floor is ~0.2 mm/s
#define RUNNING_RPM           30.0f

// ----------------------------------------------------------------------------
// Baseline learning. The first BASELINE_WINDOWS windows captured while the
// machine is running are treated as "healthy". Statistics are stored in NVS
// and survive a reboot. Reset from the dashboard after maintenance.
// ----------------------------------------------------------------------------
#define BASELINE_WINDOWS      300       // ~5 minutes of running time

// ----------------------------------------------------------------------------
// ISO 10816-3 velocity zones, mm/s RMS. Defaults = Group 2 (15-300 kW),
// rigid foundation. Change to suit your machine class.
//   A/B: new machine   B/C: long-term OK limit   C/D: damage likely
// ----------------------------------------------------------------------------
#define ISO_AB                1.4f
#define ISO_BC                2.8f
#define ISO_CD                4.5f

// Temperature limits for the DS18B20 probe (bearing housing / motor body)
#define TEMP_WARN_C           60.0f
#define TEMP_ALARM_C          75.0f

// Health index thresholds (0-100)
#define HEALTH_WARN           75
#define HEALTH_CRIT           50

// ----------------------------------------------------------------------------
// Relay (alarm output / machine interlock)
// ----------------------------------------------------------------------------
#define RELAY_ACTIVE_HIGH     1         // BC847 low-side driver -> active high
#define RELAY_AUTOTRIP_DEFAULT 0        // 1 = energise relay automatically on CRITICAL

// ----------------------------------------------------------------------------
// LED ring
// ----------------------------------------------------------------------------
#define LED_COUNT             16
#define LED_BRIGHTNESS        40        // 0-255. 16 LEDs at full white ~ 1 A!

// ----------------------------------------------------------------------------
// History kept in RAM for the dashboard trend charts
// ----------------------------------------------------------------------------
#define HISTORY_PERIOD_S      10        // one point every 10 s
#define HISTORY_LEN           1080      // 1080 x 10 s = 3 hours

// Serial CSV log (one line per analysis window) for offline analysis
#define SERIAL_CSV_LOG        1
