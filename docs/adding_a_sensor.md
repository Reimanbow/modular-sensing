# Making a new sensor module

English | [日本語](adding_a_sensor.ja.md)

Using a new sensor does not require changing the TIM or NCAP firmware. You write a sensor definition, build an EEPROM image, and write it to the EEPROM of the sensor module.

## 1. Hardware

A sensor module carries:

- an I2C sensor
- an EEPROM: AT24C32E (4 KB), with its I2C address fixed at 0x50
- I2C pull-up resistors (4.7 kΩ on both SDA and SCL in `hardware/sensor_module/`)
- a connector to the TIM (Grove, 4 pins)

Connector pinout (the same as each port of the WTIM board):

- 1: SCL
- 2: SDA
- 3: 3.3 V
- 4: GND

Notes:

- The sensor's I2C address must differ from 0x50 and from the TCA9548A address (default 0x70).
- Ports are switched by the TCA9548A, so modules on different ports may use the same address. Within one module, addresses must not overlap.
- The supply is 3.3 V.

## 2. Write the definition files

Create `teds/sensors/<sensor name>/` and put the following files in it for each channel. N is a sequential number starting at 1.

- `tc_teds_chN.yaml` — TransducerChannel TEDS (required)
- `cal_teds_chN.yaml` — Calibration TEDS (optional)
- `euasteds_chN.asm` — sensor script (required)

Existing definitions such as `teds/sensors/mcp9808/` (1 channel) and `teds/sensors/sht30/` (2 channels) are useful as examples.

### TransducerChannel TEDS (`tc_teds_chN.yaml`)

Start from the template `teds/sensors/tc_teds.yaml`. It already contains every field that IEEE 1451.0 requires for a sensor channel, each marked `FILL`. Replace every `FILL` with a value; if the datasheet gives no value for a numeric field, write `.nan`. Do not change a `FILL` to `null`, because `null` omits the field from the TEDS. If `self_test` is 1, also fill `test_time`. The most important items are:

- `cal_key`: 1 if a Calibration TEDS is attached, 0 if not
- `physical_units`: the unit, as exponents of the SI base units. For example, temperature (K) is `kelvins: 1`, and pressure (Pa = m⁻¹·kg·s⁻²) is `meters: -1`, `kilograms: 1`, `seconds: -2`.
- `sample`: the form in which the NCAP reads the raw data
  - `dat_model`: 0 = signed integer, 1 = unsigned integer
  - `mod_lenth`: number of bytes of the raw data. 8 if the script ends with `END rN`.
  - `sig_bits`: number of significant bits. The NCAP uses only the low sig_bits bits of the raw data, and for signed data treats the highest of them as the sign bit.

### Calibration TEDS (`cal_teds_chN.yaml`)

Gives the coefficients of the conversion `value = intercept + slope × raw` from raw data to a physical value (SI units).

```yaml
calibration:
  intercept: 273.15   # a0
  slope: 0.0625       # a1
```

For example, 1 LSB of the MCP9808 is 0.0625 °C, so to get kelvins slope = 0.0625 and intercept = 273.15.

For a channel without this file, the NCAP displays the raw data as the value.

### Sensor script (`euasteds_chN.asm`)

Write the read procedure from the datasheet with the instructions in [sensor_script.md](sensor_script.md).

```
INIT:
    WRITE 0x18, 0x08, 0x03      # set resolution to 0.0625 °C
    END none

READ:
    WRITE_READ r0, 0x18, 0x05, 2    # read 2 bytes of the temperature register (0x05)
    LOAD r1, 0xfff
    AND r0, r1                      # keep only the low 12 bits
    END r0
```

Points to note:

- Only the INIT of channel 1 of the module is run at startup. Put the initialization of the whole sensor in the INIT of channel 1.
- When several channels take values from the same measurement (such as temperature and humidity), READ is run independently for each channel. In the READ of each channel, do everything from measurement to readout and keep only that channel's value.
- READ returns with `END r0` (8 bytes) or `END buffer`. Set `mod_lenth` to that number of bytes.
- If OPERATE and IDLE are not used, make them just `END none` or leave them out.

## 3. Build the EEPROM image

```
python3 teds/build.py <sensor name>
```

This produces `teds/build/<sensor name>/eeprom.bin`. PyYAML is required. When running `build.py` directly, use `.venv/bin/python teds/build.py <sensor name>` (the `.venv/` created by `tools/dev.py`), or install PyYAML into the system Python. `python3 tools/dev.py writer image` builds the image itself, so this step is not needed if you only want to write the EEPROM.

## 4. Write it

Once the writer has been built and flashed (see "Write a sensor module" in the README), one line is enough:

```
python3 tools/dev.py writer image <sensor name>
```

To write with a microcontroller other than an ESP32-series chip, or with an EEPROM programmer, write `teds/build/<sensor name>/eeprom.bin` to the EEPROM starting at address 0.

The writer writes only when exactly one EEPROM at 0x50 is found. Connect the sensor module directly to the writer's I2C, or through a TCA9548A. The result is shown as `PASS` or `FAIL`.

## 5. Check it

1. Connect the module to the TIM and restart the TIM.
2. If `TIM_MODULE ... channels=N` appears in the TIM log, the EEPROM was read.
3. If the value and unit of each channel appear in the NCAP log, it is done.

If a value looks wrong, enable the RAWDATA log in the TIM's menuconfig to see the raw bytes read from the sensor.
