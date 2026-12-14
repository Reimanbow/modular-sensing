# modular-sensing

English | [日本語](README.ja.md)

An IoT sensor network based on IEEE 1451.0-2024, built from swappable sensor modules.

The TIM (the device the sensors connect to) has no sensor-specific drivers. The sensor description (TEDS) and the I2C steps for reading the sensor (the sensor script) are stored in an EEPROM on the sensor module. At boot the TIM reads them and simply performs the I2C operations they describe, so new kinds of sensors can be used without changing the firmware.

## Overview

```
NCAP (M5Stack CoreS3 + ESP32-H2 RCP)
  │ Thread (IEEE 802.15.4)
  ├── TIM (ESP32-H2, Sleepy End Device)
  │     └── TCA9548A (I2C multiplexer, 8 ports)
  │           ├── sensor module (sensor + EEPROM AT24C32E @0x50)
  │           ├── sensor module
  │           └── ...
  └── TIM ...
```

- **NCAP**: forms the Thread network, finds TIMs, reads their TEDS and polls them for measurements. It converts raw data to physical values with the unit and calibration coefficients in the TEDS.
- **TIM**: at boot it scans every TCA9548A port and assigns channel numbers to the sensor modules it finds. When the NCAP asks for a reading, it runs the sensor script from the EEPROM and returns the raw data.
- **Sensor module**: a small board carrying a supported I2C sensor and an EEPROM (address 0x50) that holds the TEDS and the sensor script.

See [docs/architecture.md](docs/architecture.md) for details.

![TIM v1.0 (DevKitM + TCA9548A on a perfboard, recommended)](docs/img/tim_v1.jpg)

![TIM v2.0 (WTIM board, ESP32-H2 + TCA9548A, 8 ports; not recommended for new builds)](docs/img/wtim.jpg)

![Sensor modules (AS5600, DS18B20, LSM6DSV16X, MCP9808, SHT30, ADS1115 + TMP36)](docs/img/sensor_modules.jpg)

## Supported sensors

A sensor is supported if both of the following hold:

- the I2C operations needed to read it can be written with the sensor script instructions ([docs/sensor_script.md](docs/sensor_script.md))
- the value read can be converted to a physical value with a linear conversion (value = a0 + a1 × raw)

The definitions in `teds/sensors/` and their status on real hardware are listed below. `python3 teds/build.py --list` lists the definitions only; it does not tell whether a sensor has been tested on hardware.

- Physical values confirmed on hardware (dedicated boards): SHT30, MCP9808, LSM6DSV16X, AS5600, ADS1115 + TMP36, DS2484 + DS18B20
- Physical values confirmed on hardware (prototype wiring): VEML7700, SCD41, MAX30102, MLX90614, LPS33HW, BH1750, MLX90393, VEML6075, INA260. The VEML6075 UVCOMP1/UVCOMP2 channels return raw counts, since no conversion to a physical unit is given
- Raw data confirmed only: BMP388 (it needs a non-linear conversion with per-device compensation coefficients, so conversion to physical values is not supported)

## Directories

- `components/core/` — IEEE 1451.0 core (messages, TEDS, command handling, sensor script runtime). Independent of ESP-IDF
- `components/thread_comm/` — communication module over Thread (OpenThread)
- `ncap/` — NCAP firmware (ESP32-S3)
- `tim/` — TIM firmware (ESP32-H2)
- `writer/` — firmware that writes the EEPROM of a sensor module (for ESP32-series chips)
- `teds/` — per-sensor TEDS and sensor script definitions, and the EEPROM image tools
- `hardware/` — KiCad data of the boards (sensor modules, WTIM)
- `tools/dev.py` — build and flash helper

## Requirements

Hardware:

- NCAP: M5Stack CoreS3 and M5Stack Module Gateway H2 (ESP32-H2, used as the Thread RCP)
- TIM: ESP32-H2 and TCA9548A. Either the WTIM board in `hardware/wtim/`, or an ESP32-H2-DevKitM-1 with an off-the-shelf TCA9548A board
  - The WTIM board (v2.0) has design problems and is not recommended for new builds. See [hardware/README.md](hardware/README.md)
- Sensor module: an I2C sensor and an AT24C32E (address 0x50). Board data is in `hardware/sensor_module/`
- For writing the EEPROM: one ESP32-series board. Any microcontroller with I2C can write the EEPROM, but the provided software (`writer/`) is for ESP32-series chips only

Software:

- Docker (builds run in an ESP-IDF v5.5 container, so ESP-IDF need not be installed)
- Python 3

Flashing and monitoring run on the host. On first use `.venv/` is created with esptool, esp-idf-monitor and PyYAML.

Tested with: ESP-IDF v5.5. With v5.4, ESP32-H2 v1.x chips (such as the DevKitM) were unstable.

## Usage

### 1. Thread network settings

The network key and related values in `sdkconfig.defaults` are public sample values. If you use them as they are, anyone can join the same network.

1. Copy `sdkconfig.defaults.local.example` to `sdkconfig.defaults.local` and put your own values in it. This file is not tracked by git.
2. The NCAP and the TIM read the same file, so both get the same settings.

These settings are read only when `sdkconfig` is created. After changing them, delete `ncap/sdkconfig` and `tim/sdkconfig` and rebuild.

### 2. Prepare the RCP (first time only)

Build ESP-IDF's `examples/openthread/ot_rcp` and flash it to the Module Gateway H2 with the M5Stack ESP32 Downloader. See the [Module Gateway H2 page (Learn)](https://docs.m5stack.com/en/module/Module_Gateway_H2#learn) on the M5Stack site.

The NCAP and the RCP are connected by UART (460800 bps, CoreS3 RX GPIO10 / TX GPIO17, RCP reset GPIO7).

### 3. Build and flash the NCAP and the TIM

```
python3 tools/dev.py ncap run          # build -> flash -> monitor
python3 tools/dev.py tim run
```

The steps can also be run separately:

```
python3 tools/dev.py <ncap|tim|writer> build
python3 tools/dev.py <ncap|tim|writer> flash   [-p PORT]
python3 tools/dev.py <ncap|tim|writer> monitor [-p PORT]
python3 tools/dev.py <ncap|tim|writer> menuconfig
python3 tools/dev.py <ncap|tim|writer> erase   [-p PORT]   # erase the whole flash
```

On this branch the TIM can also be updated over UART while it runs (OTA). See [docs/ota.md](docs/ota.md).

The TIM enters light sleep, so the ESP32-H2's built-in USB (`/dev/ttyACM*`) disconnects. On the DevKitM, use the USB port on the UART side.

### 4. Write a sensor module

1. Build and flash the writer once.
   ```
   python3 tools/dev.py writer build
   python3 tools/dev.py writer flash
   ```
   The default target is ESP32. For another chip, select it first, for example `python3 tools/dev.py writer idf set-target esp32h2`.
   The writer's SDA and SCL pins are set in menuconfig (`python3 tools/dev.py writer menuconfig`). Check the pinout of your ESP32 board.
2. Connect the configured SDA and SCL, 3.3 V and GND to the sensor module, and specify the sensor definition to write (a directory name under `teds/sensors/`).
   ```
   python3 tools/dev.py writer image sht30
   ```
   This builds the EEPROM image from `teds/sensors/sht30/` and sends it to the writer. After a reset the writer writes it to the EEPROM at 0x50, reads it back to verify, and prints `PASS` or `FAIL`.

To change the sensor, run `writer image` again. The writer need not be rebuilt.

`python3 teds/build.py --list` lists the sensors that have a definition (see "Supported sensors" for their status on hardware). To add a new sensor, see [docs/adding_a_sensor.md](docs/adding_a_sensor.md).

### 5. Run

1. Connect the sensor modules to the TIM's TCA9548A.
2. Power on the NCAP, then the TIM. Sensor modules are read only when the TIM boots, so restart the TIM after swapping a module.
3. The NCAP monitor shows the value of each channel every 5 seconds.

## Main settings (menuconfig)

TIM (`python3 tools/dev.py tim menuconfig` → TIM application):

- Dummy mode: test only the communication, with channels that return fixed values and no sensors
- I2C bus: SCL / SDA pins (default 11 / 10 for the WTIM board; 9 / 8 for the DevKitM), clock, TCA9548A address
- Sensor READ implementation: run the module's SCRIPT_READ (default), or a hardcoded driver compiled into the firmware for comparison (MCP9808 / SHT30 / ADS1115 + TMP36 / DS2484 + DS18B20, one chosen at build time). The hardcoded driver issues the same I2C transactions, waits and polling as the script and returns the same raw bytes; only the selected sensor can be read
- SCRIPT_READ cache: load the sensor scripts into RAM at boot (enabled by default)
- RAWDATA log: log the raw data read from the sensor
- Latency probe GPIO: drive a GPIO high while a read is running (for a logic analyzer)

NCAP (`python3 tools/dev.py ncap menuconfig` → NCAP application):

- LCD display: show the status on the CoreS3 screen (enabled by default)
- Auto polling: discover TIMs, read their TEDS and poll them automatically (enabled by default)
- Latency probe GPIO: drive a GPIO high from sending a read command until the reply arrives

### NCAP screen

![NCAP screen (CoreS3)](docs/img/ncap.jpg)

The status of each TIM is shown:

- `SETUP`: the TIM was found and its TEDS are being read
- `OK`: polling
- `LOST`: the TIM stopped responding and polling was stopped. It resumes when the TIM sends a TimAnnouncement or a Heartbeat again
- `FAILED`: the channel list of the TIM could not be read
- `GONE`: the TIM announced its departure (the TIM firmware in this repository does not send TimDeparture, so this is normally not shown)

## Documentation

- [docs/architecture.md](docs/architecture.md) — overall structure and operation
- [docs/eeprom_layout.md](docs/eeprom_layout.md) — contents of the sensor module EEPROM
- [docs/sensor_script.md](docs/sensor_script.md) — sensor script instructions
- [docs/adding_a_sensor.md](docs/adding_a_sensor.md) — how to make a new sensor module
- [docs/ieee1451_scope.md](docs/ieee1451_scope.md) — implemented scope of IEEE 1451.0
- [docs/ota.md](docs/ota.md) — updating the TIM over UART (OTA)
- [hardware/README.md](hardware/README.md) — boards

## Related paper

This repository holds the implementation used in the following paper:

> Reima Yamazaki and Masayuki Iwai, "Sensor Replacement Without Firmware Changes Using Self-Describing Sensor Modules", manuscript in preparation.

- The 16 sensor configurations evaluated in the paper are those listed in "Supported sensors".
- The TIM firmware used in the evaluation was built from the `feat/ota` branch. Its TIM firmware differs from `main` only in the firmware update over UART (the receiver, its settings and the partition table); reading sensors and running sensor scripts are the same. Everything else is from `main`.
- The built-in driver version that the paper compares with the scripts is selected in `tim menuconfig` → Sensor READ implementation.
- After the evaluation, the calibration coefficient of the SHT30 humidity channel was corrected from 100/65535 (percent) to 1/65535 (ratio, 0 to 1) to match the unit in its TEDS. The raw data are not affected.

To cite this repository, see [CITATION.cff](CITATION.cff).

## License

- Software: Apache-2.0 ([LICENSE](LICENSE))
- Hardware (`hardware/`): CERN-OHL-P-2.0 ([hardware/LICENSE](hardware/LICENSE))
