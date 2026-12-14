# Hardware

English | [日本語](README.ja.md)

> ⚠️ **Note:** The TIM board design in `wtim/` is v3.0. It addresses known v2.0 issues but has not yet been tested on fabricated hardware. For a confirmed setup, use v1.0 (ESP32-H2-DevKitM-1 + TCA9548A).

KiCad 10 projects for the boards of this system. The hardware designs are licensed under the CERN Open Hardware Licence Version 2 - Permissive (CERN-OHL-P-2.0, see [LICENSE](LICENSE)). The software in this repository is under Apache-2.0.

- `sensor_module/` — sensor modules (a sensor + an AT24C32E EEPROM at 0x50 + a Grove connector), eight kinds on one 100 × 70 mm panel
- `wtim/` — the WTIM board (ESP32-H2-MINI-1 + TCA9548A + eight Grove ports)

Each directory holds a KiCad project and a schematic PDF. Fabrication files for the v3.0 WTIM board have not yet been generated.

## sensor_module

Modules on the panel (eight kinds):

- Confirmed to work: MCP9808, SHT30, LSM6DSV16X, ADS1115 + TMP36, DS2484 + DS18B20, AS5600
- Boards not confirmed to work: BH1750, MLX90393. On the boards that were assembled, they could not be confirmed to work, so these two sensors were confirmed with prototype wiring instead. The cause has not been identified; it is not known whether it lies in the board design or in assembly (soldering)

Notes:

- The schematic sheet for U9 shows the ISM330DHCX, but the boards were assembled with the LSM6DSV16X in the same LGA-14 footprint. The sensor definition in `teds/sensors/lsm6dsv16x/` is for the LSM6DSV16X.
- Each module has its own SDA/SCL pull-ups (4.7 kΩ).

Write the EEPROM of a finished module with the writer (`writer/`).

## wtim

TIM hardware versions:

- v1.0: a prototype built on a perfboard from an ESP32-H2-DevKitM-1 and a TCA9548A breakout board
- v2.0: the first fabricated board. It has known defects and is retained on the main branch
- v3.0: the revised design in this directory on the `feat/pcb-v3` branch; not yet tested on fabricated hardware

![TIM v1.0 (DevKitM + TCA9548A on a perfboard)](../docs/img/tim_v1.jpg)

![TIM v2.0 (WTIM board)](../docs/img/wtim.jpg)

The photograph above shows v2.0, not the current v3.0 design.

To prepare a new TIM, use one of the following:

- **v1.0: ESP32-H2-DevKitM-1 and a TCA9548A breakout board (recommended)**: a setup confirmed to work. Set the I2C pins in `menuconfig` → TIM application → I2C bus (on the DevKitM, SDA = GPIO8, SCL = GPIO9).
  - Provide the connection from the TCA9548A to the sensor modules (connectors and wiring) yourself. The pinout of the sensor module connector is in [docs/adding_a_sensor.md](../docs/adding_a_sensor.md).
  - The setup confirmed to work was built on a perfboard with only two TCA9548A ports brought out.
- **v3.0: the revised board**: the design in `wtim/` on this branch. It has not yet been tested on fabricated hardware.

## Third-party library parts

The board files embed every footprint and symbol they use, so the projects open without extra libraries except for 3D models.

- ESP32-H2-MINI-1 (`wtim/`): symbol, footprint and 3D model from Espressif's KiCad library. To see the 3D model, install "Espressif KiCad Library" from the KiCad Plugin and Content Manager.
- AS5600 symbol and footprint, BH1750 footprint (`sensor_module/lib/`), and the L1008 inductor footprint (`wtim/easyeda_parts.pretty/`) were converted from the EasyEDA/LCSC library with easyeda2kicad. Their EasyEDA 3D models are not included: AS5600 and L1008 use the matching KiCad standard 3D models, and BH1750 has none.
- Everything else comes from the KiCad standard libraries.
