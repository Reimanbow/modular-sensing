# Architecture and operation

English | [日本語](architecture.ja.md)

## Three roles

- **NCAP** (Network Capable Application Processor): M5Stack CoreS3 (ESP32-S3). It forms the Thread network (as Leader) and manages the TIMs. The Thread radio is handled by an ESP32-H2 (RCP) connected over UART.
- **TIM** (Transducer Interface Module): ESP32-H2. It joins the NCAP as a Thread Sleepy End Device. Sensor modules connect to the 8 ports of its TCA9548A.
- **Sensor module**: a board carrying an I2C sensor and an EEPROM (AT24C32E, address 0x50). The EEPROM holds the TEDS and the sensor script of each channel.

The TIM has no sensor-specific code. Which sensor to read and how is written in the sensor script on the EEPROM, and the TIM only runs it. The meaning of the raw data (unit, sign, calibration coefficients) is written in the TEDS, and the NCAP uses it to convert the data to physical values.

## Software layers

```
ncap/ , tim/            application (startup, polling, sensor reads)
components/core/        IEEE 1451.0 (messages, TEDS, command handling, sensor script)
components/thread_comm/ Thread implementation of the IEEE 1451.0 communication module (UDP port 1451)
ESP-IDF / OpenThread
```

`components/core/` does not use the ESP-IDF API. I2C and EEPROM access is passed in from the application as callbacks.

## TIM startup

1. Read the UUID from NVS. On first boot it is made from the MAC address and saved. TIMs are identified by this UUID.
2. Open TCA9548A ports 0–7 in turn and check whether an EEPROM is present at 0x50.
3. When an EEPROM is found, read it from the start, count its channels, and assign TIM-wide channel numbers from the lowest free number (1, 2, ... starting with the module on port 0).
4. Run the sensor script (INIT) of each module once to initialize the sensor.
5. By default, load the READ script of each channel into RAM (cache).
6. Join the Thread network and send a TimAnnouncement to the NCAP.
7. Then wait for commands from the NCAP. A Heartbeat is sent every 30 seconds. Until the first command arrives from the NCAP, the TimAnnouncement is resent instead of the Heartbeat.

Sensor modules are read only at startup (cold plug). Plugging or unplugging a module while running has no effect. If no sensor module is found, the TIM stops there.

## NCAP startup and TIM discovery

1. Reset the RCP and form the Thread network.
2. When a TimAnnouncement arrives, start handling that TIM.
   1. Read the TIM name with TIM Discovery (CommonCmd fn=13)
   2. Read the list of channel numbers with Transducer Discovery (CommonCmd fn=14)
   3. Read the TransducerChannel TEDS and Calibration TEDS of each channel (CommonCmd fn=2)
   4. Put all channels into the Operating state (XdcrEither fn=1)
   5. Start periodic measurement
3. In periodic measurement, the data of each channel is read every 5 seconds (XdcrOperate fn=1).

If reading all channels fails several times in a row, measurement of that TIM is stopped. When a TimAnnouncement or a Heartbeat arrives from the TIM, discovery starts again.

## One measurement

```
NCAP                                  TIM
 │ XdcrOperate fn=1 (channel N)       │
 │ ───────────────────────────────▶ │ look up the TCA9548A port and the
 │                                    │ channel number within the module
 │                                    │ open the port
 │                                    │ run the READ script (I2C reads/writes)
 │            raw data (bytes)        │
 │ ◀─────────────────────────────── │
 │ convert with the TEDS and display  │
```

The NCAP converts the raw data as follows:

1. Arrange the raw bytes into an integer with the first byte as the most significant.
2. Keep only the low bits given by SigBits (number of significant bits) in the TransducerChannel TEDS. If DatModel is 0 the value is treated as signed, otherwise as unsigned.
3. Compute `value = a0 + a1 × raw` with the coefficients in the Calibration TEDS. Without a Calibration TEDS, the raw value is used as is.
4. Build the SI unit string from PhysicalUnits in the TransducerChannel TEDS and display it with the value.

The name of the physical quantity (temperature, humidity, ...) is not in the TEDS, so it is not displayed.

## Communication

- The NCAP and the TIM exchange IEEE 1451.0 messages over UDP (port 1451) on Thread.
- The TIM is a Sleepy End Device. Its radio is normally off, and every 1 second (configurable in menuconfig) it polls the NCAP for pending data. So before the TIM starts receiving a command sent by the NCAP, a wait that depends on this polling interval is added. The response time also includes sensor conversion waits and the time to read channels one after another.
- The TIM enters Light Sleep automatically whenever it has nothing to run.
