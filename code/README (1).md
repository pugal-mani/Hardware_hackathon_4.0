# Firmware: CMC Motor Monitor (ESP32-C5 PdM node)

Firmware for the ElectroZen CMC Motor Monitor on a PCBCupid **GLYPH C5** board. Part of the Hardware Hackathon 4.0 repository: see the [main README](../README.md) for the project overview, PCB and CAD. Run the build and flash commands below from the repository root.


Vibration, speed and temperature monitoring for rotating machinery (motors, pumps, fans, gearboxes) on a PCBCupid **GLYPH C5** board. The node computes ISO 10816 velocity severity, learns a healthy baseline, scores anomalies, estimates time to alarm from the trend, and serves a live dashboard over Wi-Fi.

```
firmware/PdM_ESP32C5/     Arduino sketch folder (open PdM_ESP32C5.ino)
  config.h                every tunable setting: Wi-Fi, pins, limits
  app_main.cpp            setup()/loop(), tasks, relay, OLED, LED ring
  mpu6050_fifo.*          MPU-6050 driver, 1 kHz sampling through the hardware FIFO
  vib_dsp.*               FFT, RMS/peak/crest/kurtosis, velocity RMS, 1x/2x/3x
  health.*                baseline learning (NVS), z-scores, health index, diagnosis rules
  history.*               3 h trend buffer, linear regression, time-to-zone-D
  ds18b20.*               1-Wire driver (the OneWire library does not build for ESP32-C5 yet)
  web_server.*            JSON API + dashboard page
  dashboard_html.h        dashboard (plain JS + canvas, works offline)
firmware/prebuilt/        ready-to-flash binaries (AP mode, default settings)
```

## 1. What it measures

| Signal | Sensor | Processing |
|---|---|---|
| Vibration X/Y/Z | MPU-6050, ±4 g, 1 kHz from the sensor FIFO, DLPF 184 Hz | 1024-point Hann FFT every ~1 s. Accel RMS, peak, crest factor, kurtosis, velocity RMS 10–500 Hz (spectral integration, mm/s), dominant frequency, amplitudes at 1x/2x/3x shaft speed |
| Shaft speed | DRV5032 + N35 magnet | Pulse period averaging, interrupt-driven, debounced |
| Temperature | DS18B20 probe | 12-bit, every 2 s, CRC-checked |

**Health index (0–100)** is the lowest of three scores, smoothed:
1. **ISO 10816-3 severity** of the worst axis (zone A/B/C/D limits in `config.h`; defaults are Group 2, rigid: 1.4 / 2.8 / 4.5 mm/s).
2. **Anomaly vs. baseline.** For the first 300 running windows (~5 min) the node learns the mean and standard deviation of velocity, accel RMS, kurtosis and crest. After that, the largest one-sided z-score sets the score. The baseline is stored in flash and survives reboots.
3. **Temperature** against warning/alarm limits (60 / 75 °C).

**Status:** NORMAL, WARNING (health < 75, zone C, over-temperature warning, or rising trend), CRITICAL (health < 50, zone D, or temperature alarm), STOPPED (no speed signal and velocity below 0.5 mm/s).

**Prediction:** every 10 s a trend point is stored (3 h kept). A least-squares fit over the last 30 min of running data gives the slope in mm/s per hour and the **estimated hours until zone D**. A rise that would reach zone D within 72 h raises a WARNING.

**Diagnosis hints** (rule-based, need the speed signal): 1x dominant → unbalance; 2x > 0.75 × 1x → misalignment; strong 1x/2x/3x harmonics → looseness; kurtosis > 4.5 or crest > 5 → impacts, bearing defect or rubbing.

Checked on PC with a synthetic signal (0.1 g at 24.6 Hz + 0.03 g at 49.2 Hz): velocity 4.540 mm/s vs. 4.537 mm/s analytical, dominant frequency 24.56 Hz.

## 2. Wiring

```
                         GLYPH C5
 MPU-6050  VCC ───────── 3V3          SSD1306 OLED  VCC ─── 3V3
           GND ───────── GND                        GND ─── GND
           SDA ───────── GPIO4 ───────────────────  SDA
           SCL ───────── GPIO5 ───────────────────  SCL
           AD0 ───────── GND  (address 0x68)

 DS18B20   red    ────── 3V3
           black  ────── GND
           yellow ────── GPIO10 ──[2.2 kΩ]── 3V3

 DRV5032   VCC ───────── 3V3
           GND ───────── GND
           OUT ───────── GPIO8  ──[10 kΩ]── 3V3

 WS2812B   5V  ───────── +5 V rail
 ring      GND ───────── GND
           DIN ───────── GPIO9

 Relay driver (low side):
   GPIO6 ──[2.2 kΩ]──┬── B  BC847  (SOT-23: pin1 B, pin2 E, pin3 C)
                     └─[10 kΩ]── GND           E ── GND
   +5 V ──┬── relay coil ──┬── C
          └──|◄── diode ───┘   (1N4148 / 1N4007, cathode to +5 V)
   Relay COM/NO ─── screw terminals ─── alarm lamp / contactor coil / PLC input

 Power:
   DC jack (9–12 V) ── buck converter IN
   buck OUT (set to 5.0 V first!) ── +5 V rail ── GLYPH C5 5V/VBUS pin, LED ring, relay coil
   600 mAh LiPo ── GLYPH C5 battery connector (on-board charger/BMS)
   All grounds common.
```

Pin choices come from the GLYPH C5 definition in the Arduino-ESP32 core (default I2C on GPIO4/5) and avoid the ESP32-C5 strapping pins (2, 3, 7, 25–28), USB (13/14), UART0 (11/12) and GPIO0 (on-board LED). Check them against your board's silkscreen; all pins can be changed in `config.h`.

### Parts to add (not in your list)

- **Flyback diode across the relay coil** (1N4148 or 1N4007). **This is required.** Without it the coil's turn-off spike will destroy the BC847 and can reset the ESP32.
- **470–1000 µF capacitor** across the LED ring's 5 V/GND at the ring, plus a **330 Ω series resistor** in the DIN line (recommended).
- Optional: if the ring flickers, its data input needs about 3.5 V at a 5 V supply. Run the ring from ~4.3 V (a 1N4007 in series with its 5 V feed) or add a 74AHCT125 level shifter.

### Notes on the parts

- **BC847** is rated 100 mA. A typical 5 V sugar-cube relay coil takes 70–90 mA, which is within rating. 2.2 kΩ from 3.3 V gives ~1.2 mA base current, enough for saturation (hFE ≥ 200 for the B grade).
- **Relay contacts on mains:** keep 230 V wiring in an enclosure with proper creepage, and use the relay to drive an alarm or a contactor's control circuit, not the motor directly.
- **2.2 kΩ on the DS18B20** is a stiffer pull-up than the usual 4.7 kΩ. It works well, especially with the long probe cable.
- **LED ring current:** brightness is limited to 40/255 in `config.h`. At full white, 16 LEDs draw close to 1 A.
- **On battery only** the 5 V rail is off (unless your board boosts to 5 V), so the ring and relay will not work. Sensing, OLED and Wi-Fi keep running.

### Mounting (this decides data quality)

- Fix the MPU-6050 **rigidly** to the bearing housing: a screw through the module's hole into a small aluminium block, or cyanoacrylate/epoxy. Jumper wires and a loose breadboard act as a spring and will give wrong readings.
- Mount it in the same orientation every time (for example X = horizontal radial, Y = vertical radial, Z = axial) so the per-axis trends stay comparable.
- Glue the magnet on the shaft or coupling and put the DRV5032 2–5 mm away. One magnet = one pulse per revolution (`HALL_PULSES_PER_REV`).
- Put the DS18B20 probe on the bearing housing or motor frame with thermal paste and a clamp.

## 3. Build and flash

**Arduino IDE 2.x**

1. *File → Preferences → Additional boards manager URLs:* `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
2. *Boards Manager:* install **esp32 by Espressif** version 3.3.0 or later. This build was tested on **4.0.0**.
3. *Library Manager:* install **Adafruit NeoPixel** and **U8g2**. No other libraries are needed.
4. Open `firmware/PdM_ESP32C5/PdM_ESP32C5.ino`. Set your Wi-Fi in `config.h`, or leave it empty for access-point mode.
5. *Tools → Board:* **Pcbcupid GLYPH C5**. *Tools → Partition Scheme:* **Minimal SPIFFS (1.9MB APP with OTA)**. The default 1.2 MB app partition is 95% full, so this leaves room to grow and keeps OTA possible.
6. Upload and open the Serial Monitor at 115200.

**arduino-cli**

```
arduino-cli compile --fqbn espressif:esp32:pcbcupid_glyph_c5:PartitionScheme=min_spiffs firmware/PdM_ESP32C5
arduino-cli upload  --fqbn espressif:esp32:pcbcupid_glyph_c5:PartitionScheme=min_spiffs -p /dev/ttyACM0 firmware/PdM_ESP32C5
```

**Prebuilt binary** (default settings, access-point mode). Flash the merged image at 0x0:

```
esptool --chip esp32c5 -p /dev/ttyACM0 write-flash 0x0 firmware/prebuilt/PdM_ESP32C5_glyphc5_merged.bin
```

## 4. Bring-up checklist

1. **Power the buck converter alone and set it to 5.0 V** before connecting anything.
2. Boot with only the board connected. The serial log should show `[mpu] NOT FOUND`, `[oled] not found` and the Wi-Fi line. This proves the firmware runs.
3. Add the MPU-6050 and OLED. Expect `[mpu] OK, WHO_AM_I=0x68`. Clones may report 0x70, 0x72 or 0x98; that is fine.
4. Add the DS18B20. Expect `[ds18b20] OK`. The dashboard shows the temperature within 3 s.
5. Spin the shaft by hand or run the machine. The RPM tile should follow. If not, check the magnet polarity (try flipping it) and the 10 kΩ pull-up.
6. Add the ring (blue spinner = learning, green/amber/red gauge = health) and the relay (test with the *Relay* button).
7. Connect to Wi-Fi **PdM-C5** (password `pdm12345`) and open **http://192.168.4.1/**. In station mode open **http://pdm-c5.local/** or the IP shown on the OLED's third page.
8. Run the machine in a known-good state for about 5 minutes so the baseline is learned. Use **Re-learn baseline** after any maintenance.

The serial port also prints one CSV line per analysis window (`csv,seq,vel_mms,acc_mg,kurt,crest,dom_hz,rpm,temp_c,health,status`) for logging or model training on a PC. The dashboard's **Download CSV** button exports the 3 h trend.

## 5. HTTP API

| Method | Path | Purpose |
|---|---|---|
| GET | `/api/live` | Latest metrics, z-scores, hints, 256-bin spectrum (mg) |
| GET | `/api/history` | Trend arrays: vel, temp, rpm, health (10 s spacing) |
| GET | `/api/csv` | Trend as CSV |
| POST | `/api/relay?on=1` | Manual relay on/off |
| POST | `/api/autotrip?on=1` | Latch the relay automatically on CRITICAL |
| POST | `/api/ack` | Clear a latched trip (only once no longer CRITICAL) |
| POST | `/api/baseline/reset` | Erase the baseline and learn again |

The API has no authentication. Keep the node on a trusted network, or add a token check in `web_server.cpp` before deploying in a plant.

## 6. Limits to know

- The MPU-6050's 184 Hz filter and 1 kHz rate cover **unbalance, misalignment, looseness and running-speed harmonics** for machines up to about 3600 rpm. Bearing-defect frequencies and gear mesh usually sit at 1–10 kHz, so here they show up only indirectly, through kurtosis and crest factor. For true bearing diagnostics, move to a wider-band accelerometer such as an ADXL355/ADXL1002 or an IEPE sensor with an ADC.
- The MPU-6050 noise floor is about 0.2 mm/s in this band, so readings below ~0.5 mm/s are mostly noise.
- Hann-window amplitudes can read up to 15% low when a tone falls between FFT bins. Overall velocity RMS is not affected.
- The ISO limits are general guidance. Set them for your machine class, and treat the diagnosis hints as pointers for an inspection, not as a verdict.

## 7. Possible next steps

MQTT publishing to a broker (Node-RED, InfluxDB + Grafana), OTA updates over Wi-Fi, NTP time stamps, and on-device anomaly models (for example, TensorFlow Lite Micro autoencoder) trained on the CSV log.
