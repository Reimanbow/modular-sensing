# WTIM board v2.0 — known issues

These files are WTIM board revision 2.0. The issues below were found on
fabricated boards. A corrected revision (v3) is being designed and will
replace these files.

## 1. Cannot enter UART download mode (GPIO8 not connected)

ESP32-H2 enters UART download mode only when GPIO9 is low **and GPIO8 is
high** at reset ([esptool: Boot Mode Selection](https://docs.espressif.com/projects/esptool/en/latest/esp32h2/advanced-topics/boot-mode-selection.html)).
On v2.0, GPIO8 is not connected, so holding BOOT (SW3) during reset does not
reliably select download mode; the chip was seen stopping at
`boot:0x0 (USB_BOOT)`. The GPIO8 pad is under the ESP32-H2-MINI-1 module and
cannot be reworked.

Workaround: the floating GPIO8 sometimes reads high, so the first UART flash
may succeed by chance after a few attempts. Later updates have to go over
the air (OTA). This branch includes OTA over UART0 for v2.0 boards; see
[docs/ota.md](../../docs/ota.md).

Fixed in v3: GPIO8 pulled up to 3V3 with 10 kΩ.

## 2. Programming header pin order does not match the M5Stack ESP32 Downloader Kit

The programming header J1 ("Burning Port") is ordered
`GND / G9 / EN / RX / TX / 3V3`, where the pin labelled RX is GPIO24 (U0TXD)
and the pin labelled TX is GPIO23 (U0RXD). Compared with the Downloader Kit,
U0TXD and U0RXD are swapped, so the kit cannot be plugged in directly.

Workaround: connect with jumper wires — adapter TXD to GPIO23 (U0RXD) and
adapter RXD to GPIO24 (U0TXD).

Fixed in v3: `3V3 / GPIO24 (U0TXD) / GPIO23 (U0RXD) / EN / GPIO9 / GND`, so the
kit plugs in directly.

## 3. TCA9548A cannot be reset by the firmware

The TCA9548A (U2) RESET pin is tied to 3V3 through R5 (10 kΩ). If a faulty
sensor module holds SDA or SCL low (for example a part soldered in the wrong
orientation), the command that deselects the channel cannot get through
either, and the bus recovers only after a power cycle.

Fixed in v3: RESET goes to a free ESP32-H2 GPIO (pull-up kept).

## 4. Unused GPIOs are not accessible

GPIO0, 1, 3, 4, 5, 8, 12, 13, 14, 22, 25 and the USB pins GPIO26 (D−) and
GPIO27 (D+) are not connected, so USB-Serial-JTAG cannot be used for
programming or logs.

Fixed in v3: all GPIOs, EN, 3V3 and GND are on pin headers, including USB D−/D+.

## 5. Does not start after power-on (enters download mode)

When power is applied, the board reports `rst:0x1 (POWERON),boot:0x0 (USB_BOOT)`
and waits for a USB download instead of running the firmware. GPIO9 (BOOT)
is read as low at power-on even though R9 pulls it up. EN is released by an
RC (R7 10 kΩ, C7 1 µF) from the same 3V3 rail that the TPS63900 is still
ramping up, so the strapping pins are sampled before the supply is stable.
Pressing RESET (SW2) after power-on starts the firmware normally.

Workaround: press RESET once after every power-on. Replacing C7 with a larger
capacitor (for example 10 µF) to delay EN may help but has not been tested.

Fixed in v3: EN is released only after 3V3 is stable.

## Notes (not defects)

- JP1 (JP_OUT) sits between the regulator output and the 3.3 V rail. Fit a
  jumper on JP1 for the board to be powered. JP2 (JP_LED) is the LED current
  path.
- The TPS63900 buck-boost regulator uses non-E-series resistors R3 (16.2 kΩ)
  and R6 (36.5 kΩ). v3 replaces it with a fixed 3.3 V LDO for a single-cell
  LiPo.
- J11 (LatencyPin) is GPIO2, used by the TIM firmware's latency probe
  (`IEEE1451_TIM_GPIO_LATENCY`).
